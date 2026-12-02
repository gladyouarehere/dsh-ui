(defpackage #:dsh-ui/sdk
  (:use #:cl)
  (:import-from #:dsh-ui/json #:object #:encode #:decode)
  (:export #:client #:start #:stop #:query #:resume #:answer #:drain))

(in-package #:dsh-ui/sdk)

(defstruct (client (:constructor %make-client))
  on-packet
  worker
  process
  (lock (sb-thread:make-mutex :name "DSH SDK queues"))
  ;; Exactly one writer waits here. No stream I/O or callbacks hold LOCK.
  (wake (sb-thread:make-waitqueue :name "DSH SDK writer"))
  (callback-drained (sb-thread:make-waitqueue :name "DSH SDK wake callbacks"))
  (callback-count 0)
  (state :starting)
  (next-id 0)
  (outstanding (make-hash-table))
  (requests (make-hash-table :test 'equal))
  incoming outgoing
  initialize-deadline stop-deadline
  shutdown-id shutdown-acknowledged
  reader-ended failure
  stderr-tail)

(defun %now ()
  (/ (get-internal-real-time) internal-time-units-per-second))

(defun %get (value key &optional default)
  (dsh-ui/json:get value key default))

(defun %emit-locked (client packet)
  (let ((wake (null (client-incoming client))))
    (push packet (client-incoming client))
    wake))

(defun %notify (client wake)
  (when wake
    (let ((callback nil))
      (unwind-protect
           (progn
             (sb-thread:with-mutex ((client-lock client))
               (when (client-on-packet client)
                 (sb-sys:without-interrupts
                   (incf (client-callback-count client))
                   (setf callback (client-on-packet client)))))
             ;; A consumer may already have drained; this is only a wake hint.
             (when callback (ignore-errors (funcall callback))))
        (when callback
          (sb-thread:with-mutex ((client-lock client))
            (when (zerop (decf (client-callback-count client)))
              (sb-thread:condition-notify (client-callback-drained client)))))))))

(defun %emit (client packet)
  (%notify client (sb-thread:with-mutex ((client-lock client))
                    (%emit-locked client packet))))

(defun drain (client)
  "Take queued packet plists in FIFO order without waiting for the runtime.
:RESPONSE carries :METHOD, :ID and :RESULT; :REQUEST and :NOTIFICATION carry
:METHOD and :PARAMS, with :ID on requests. :ERROR carries :MESSAGE and :FATAL,
with optional :METHOD, :ID and the wire :ERROR object. :CLOSED follows the
terminal diagnostics and carries :MESSAGE and :EXIT-CODE. Session RPC responses
and errors also carry the original :SESSION-ID. JSON values are unmodified."
  (nreverse (sb-thread:with-mutex ((client-lock client))
              (prog1 (client-incoming client) (setf (client-incoming client) nil)))))

(defun %queue-locked (client frame &optional method direction)
  (push (list frame method direction) (client-outgoing client))
  (sb-thread:condition-notify (client-wake client)))

(defun %request-locked (client method params)
  (let* ((id (incf (client-next-id client)))
         (frame (object "jsonrpc" "2.0" "id" id "method" method)))
    (when params (setf (gethash "params" frame) params))
    (setf (gethash id (client-outstanding client)) (cons method (%get params "sessionId")))
    (%queue-locked client frame method :outbound)
    id))

(defun %queue-shutdown-locked (client)
  (unless (or (client-shutdown-id client) (client-reader-ended client))
    (setf (client-shutdown-id client) (%request-locked client "shutdown" nil))))

(defun %accepting-p (client)
  (and (eq (client-state client) :ready) (not (client-reader-ended client))))

(defun %session-request (client method session-id params)
  (check-type session-id (and string (satisfies plus-length-p)))
  (sb-thread:with-mutex ((client-lock client))
    (when (%accepting-p client)
      (%request-locked client method params))))

(defun plus-length-p (string) (plusp (length string)))

(defun query (client session-id content)
  "Queue session/query (ordinary input or native command). Return its RPC id,
or NIL until initialize succeeds or after shutdown starts. CONTENT is UTF-8
text (a Lisp string) or a JSON vector of content blocks. Keep supplied JSON
values and strings immutable: the writer serializes them asynchronously."
  (check-type content vector)
  (%session-request client "session/query" session-id
                    (object "sessionId" session-id "contentBlocks"
                            (if (stringp content) (vector (object "type" "text" "text" content)) content))))

(defun resume (client session-id)
  "Restore exactly SESSION-ID, without submitting input or replaying history.
Return the queued RPC id or NIL if the transport is not ready."
  (%session-request client "session/resume" session-id (object "sessionId" session-id)))

(defun %rpc-error (id code message)
  (object "jsonrpc" "2.0" "id" id "error" (object "code" code "message" message)))

(defun answer (client request-id result)
  "Queue one response to a pending :REQUEST packet, using its wire :ID. Return
NIL for a stale id, runtime cancellation, or shutdown; otherwise return T.
RESULT is a JSON object; do not mutate it after this call. No answers are
synthesized by the transport."
  (check-type result hash-table)
  (sb-thread:with-mutex ((client-lock client))
    (let ((request (gethash request-id (client-requests client))))
      (when (and (%accepting-p client) request)
        (remhash request-id (client-requests client))
        (%queue-locked client (object "jsonrpc" "2.0" "id" request-id "result" result)
                       (first request) :answer)
        t))))

(defun %protocol-error (client message)
  (%emit client (list :kind :error :method nil :id nil :message message :fatal nil)))

(defun %wire-id-p (object)
  (or (stringp object) (integerp object) (eq object :null)))

(defun %initialize-result-p (value)
  (let ((server-info (%get value "serverInfo")))
    (and (equal (%get server-info "name") "deepseek-harness-sdk-runtime")
         (stringp (%get server-info "version")))))

(defun %read-response (client frame id)
  (multiple-value-bind (result has-result) (%get frame "result")
    (multiple-value-bind (wire-error has-error) (%get frame "error")
      (unless (and (not (eq has-result has-error))
                   (or (not has-error)
                       (and (integerp (%get wire-error "code")) (stringp (%get wire-error "message")))))
        (return-from %read-response (%protocol-error client "Invalid DSH SDK JSON-RPC response.")))
      (%notify
       client
       (sb-thread:with-mutex ((client-lock client))
         (let* ((entry (gethash id (client-outstanding client)))
                (method (car entry)) (session-id (cdr entry)))
           (cond
             ;; An unsolicited/stale response is not a request result.
             ((not entry)
              (%emit-locked client (list :kind :error :method nil :id id :fatal nil
                                         :message "Unexpected DSH SDK JSON-RPC response id.")))
             (t
              (remhash id (client-outstanding client))
              (let* ((initialize (string= method "initialize"))
                     (failure (cond (has-error (%get wire-error "message"))
                                    ((and initialize (not (%initialize-result-p result)))
                                     "expected a DeepSeek Harness SDK serverInfo result"))))
                (when initialize
                  (setf (client-initialize-deadline client) nil)
                  (cond (failure
                         (setf (client-state client) :stopping)
                         (unless (client-stop-deadline client)
                           (setf (client-stop-deadline client) (+ (%now) 3)))
                         (%queue-shutdown-locked client))
                        ((eq (client-state client) :starting)
                         (setf (client-state client) :ready)
                         (sb-thread:condition-notify (client-wake client)))
                        (t (%queue-shutdown-locked client))))
                (when (and (string= method "shutdown") (not has-error))
                  (setf (client-shutdown-acknowledged client) t))
                (%emit-locked client
                              (if failure
                                  (list :kind :error :method method :id id :session-id session-id
                                        :error wire-error :fatal initialize
                                        :message (format nil "DSH SDK ~A: ~A" method failure))
                                  (list :kind :response :method method :id id :session-id session-id
                                        :result result))))))))))))

(defun %read-request (client id method params)
  (%notify
   client
   (sb-thread:with-mutex ((client-lock client))
     (cond
       ((not (member method '("approval/request" "user-question/ask") :test #'string=))
        (%queue-locked client (%rpc-error id -32601 "Method not supported by this SDK host.")))
       ((or (eq id :null) (not (hash-table-p params)))
        (%queue-locked client (%rpc-error id -32602 "DSH host request needs an id and params object.")))
       ((eq (client-state client) :stopping)
        ;; Shutdown is fail-closed. Do not send a simulated human choice.
        (%queue-locked client (%rpc-error id -32603 "The SDK host is shutting down.")))
       ((gethash id (client-requests client))
        (%emit-locked client (list :kind :error :method method :id id :fatal nil
                                   :message "Duplicate DSH SDK host request id.")))
       (t
        (setf (gethash id (client-requests client))
              (list method (%get params "requestId") (%get params "sessionId")))
        (%emit-locked client (list :kind :request :method method :id id :params params)))))))

(defun %read-notification (client method params)
  (%notify
   client
   (sb-thread:with-mutex ((client-lock client))
     (when (string= method "user-question.cancelled")
       (let ((request-id (%get params "requestId")) (session-id (%get params "sessionId")))
         (when (and (stringp request-id) (stringp session-id))
           ;; The runtime question id is separate from the JSON-RPC id.
           (maphash (lambda (id entry)
                      (when (and (string= (first entry) "user-question/ask")
                                 (equal (second entry) request-id) (equal (third entry) session-id))
                        (remhash id (client-requests client))))
                    (client-requests client)))))
     (%emit-locked client (list :kind :notification :method method :params params)))))

(defun %read-line-packet (client line)
  (unless (every (lambda (c) (member c '(#\Space #\Tab #\Return))) line)
    (handler-case
        (let ((frame (decode line)))
          (multiple-value-bind (method has-method) (%get frame "method")
            (multiple-value-bind (id has-id) (%get frame "id")
              (let ((params (%get frame "params")))
                (cond
                  ((not (equal (%get frame "jsonrpc") "2.0"))
                   (%protocol-error client "Expected a DSH SDK JSON-RPC 2.0 object on stdout."))
                  ((or (and has-method (not (stringp method))) (and has-id (not (%wire-id-p id))))
                   (%protocol-error client "Invalid method or id in a DSH SDK JSON-RPC frame."))
                  ((and has-method has-id) (%read-request client id method params))
                  (has-method (%read-notification client method params))
                  (has-id (%read-response client frame id))
                  (t (%protocol-error client "Unrecognized DSH SDK JSON-RPC frame.")))))))
      (dsh-ui/json:syntax-error (condition)
        (%protocol-error client (format nil "Malformed DSH SDK stdout line: ~A" condition))))))

(defun %read-stdout (client stream)
  (unwind-protect
       (handler-case
           (loop
             (multiple-value-bind (line partial) (read-line stream nil nil)
               (unless line (return))
               (if partial
                   (%protocol-error client "DSH SDK stdout ended with an unterminated JSON-RPC frame.")
                   (%read-line-packet client line))))
         (error (condition)
           (sb-thread:with-mutex ((client-lock client))
             (unless (client-failure client)
               (setf (client-failure client) (format nil "Cannot read DSH SDK stdout: ~A" condition))))))
    (sb-thread:with-mutex ((client-lock client))
      (setf (client-reader-ended client) t)
      (sb-thread:condition-notify (client-wake client)))))

(defun %read-stderr (client stream)
  ;; Drain independently (including long lines) so logs cannot block protocol.
  ;; Keep only a fixed-size diagnostic suffix, never send stderr as JSON.
  (let* ((ring (make-string 2048)) (size (length ring)) (count 0))
    (unwind-protect
         (ignore-errors
           (loop for ch = (read-char stream nil nil) while ch
                 do (setf (char ring (mod count size)) ch) (incf count)))
      (setf (client-stderr-tail client)
            (let* ((length (min count size)) (start (- count length)) (tail (make-string length)))
              (dotimes (i length tail)
                (setf (char tail i) (char ring (mod (+ start i) size)))))))))

(defun %next-output (client)
  ;; If CONDITION-WAIT times out it no longer holds the mutex. Re-enter the
  ;; mutex at the outer loop before reading/changing any other queue state.
  (loop
    (sb-thread:with-mutex ((client-lock client))
      (let* ((deadline (or (client-stop-deadline client) (client-initialize-deadline client)))
             (remaining (and deadline (- deadline (%now)))))
        (cond
          ((client-reader-ended client) (return nil))
          ((and remaining (not (plusp remaining)))
           (unless (client-failure client)
             (setf (client-failure client)
                   (if (client-stop-deadline client)
                       "DSH SDK did not exit after shutdown in time."
                       "DSH SDK did not answer initialize in time.")))
           (return nil))
          ((client-outgoing client)
           (return (prog1 (nreverse (client-outgoing client)) (setf (client-outgoing client) nil))))
          (t (sb-thread:condition-wait (client-wake client) (client-lock client)
                                       :timeout remaining)))))))

(defun %encode-outgoing (client frame method direction)
  (handler-case (encode frame)
    (error (condition)
      (let* ((id (%get frame "id"))
             (fatal (member method '("initialize" "shutdown") :test #'equal))
             (message (format nil "Cannot encode DSH SDK ~A: ~A" (or method "message") condition)))
        (%notify
         client
         (sb-thread:with-mutex ((client-lock client))
           (let ((session-id (when (eq direction :outbound)
                               (prog1 (cdr (gethash id (client-outstanding client)))
                                 (remhash id (client-outstanding client))))))
             (%emit-locked client (list :kind :error :method method :id id :session-id session-id
                                        :message message :fatal (not (null fatal)))))))
        (when fatal (throw 'writer-done nil))
        ;; Let the remote waiter fail closed if an answer was not serializable.
        (when (eq direction :answer)
          (encode (%rpc-error id -32603 "The SDK host could not serialize its answer.")))))))

(defun %write-stdin (client stream)
  (catch 'writer-done
    (loop for batch = (%next-output client) while batch
          do (dolist (entry batch)
               (let ((line (apply #'%encode-outgoing client entry)))
                 (when line (write-line line stream) (finish-output stream)))))))

(defun %initialize-params (directory provider model overrides)
  (let ((params (object "cwd" (namestring directory) "provider" provider "model" model
                        "approvalRequests" t "capabilities" (object "userQuestions" t))))
    (when overrides
      (maphash (lambda (key value) (setf (gethash key params) value)) overrides))
    params))

(defun %wait-process (process seconds)
  (handler-case (sb-ext:with-timeout seconds (sb-ext:process-wait process) t)
    (sb-ext:timeout () nil)))

(defun %signal-process (process signal)
  (when (and process (sb-ext:process-alive-p process))
    (ignore-errors (sb-ext:process-kill process signal :pid))))

(defun %join (thread timeout)
  (and thread (eq (nth-value 1 (sb-thread:join-thread thread :timeout timeout :default nil)) :timeout)))

(defun %finish-reader (thread)
  (when (%join thread 0.25)
    ;; A broken child can leave a grandchild holding the pipe open. Do not
    ;; leave a blocked worker around after our owned process has exited.
    (ignore-errors (sb-thread:terminate-thread thread))
    (%join thread 0.25)))

(defun %finalize-client (client process stdout-worker stderr-worker)
  (sb-thread:with-mutex ((client-lock client))
    (setf (client-state client) :stopping))
  (when process
    (ignore-errors (close (sb-ext:process-input process) :abort t))
    (unless (%wait-process process 0.25)
      (%signal-process process 15)
      (unless (%wait-process process 0.5)
        (%signal-process process 9)
        (%wait-process process 0.5)))
    (%finish-reader stdout-worker)
    (%finish-reader stderr-worker))
  (let* ((code (and process (sb-ext:process-exit-code process)))
         (status (and process (sb-ext:process-status process)))
         (diagnostic (and (client-stderr-tail client)
                          (string-trim '(#\Space #\Tab #\Newline #\Return) (client-stderr-tail client)))))
    (when process (ignore-errors (sb-ext:process-close process)))
    (%notify
     client
     (sb-thread:with-mutex ((client-lock client))
       (let* ((clean (and (client-shutdown-acknowledged client) (eq status :exited) (eql code 0)))
              (failure (or (client-failure client)
                           (unless clean
                             (if process
                                 (format nil "DSH SDK process closed unexpectedly (~(~A~)~@[ ~D~])." status code)
                                 "DSH SDK process could not be started."))))
              (message (if (and failure diagnostic (plusp (length diagnostic)))
                           (format nil "~A~%DSH stderr (tail): ~A" failure diagnostic)
                           (or failure "DSH SDK process shut down.")))
              (wake (null (client-incoming client))))
         (setf (client-process client) nil (client-state client) :closed
               (client-outgoing client) nil)
         (clrhash (client-outstanding client))
         (clrhash (client-requests client))
         (when failure
           (%emit-locked client (list :kind :error :method nil :id nil :message message :fatal t)))
         (%emit-locked client (list :kind :closed :message message :exit-code code))
         wake)))))

(defun %run-client (client path cwd provider model initialize initialize-timeout)
  (let (process stdout-worker stderr-worker)
    (unwind-protect
         (handler-case
             (let* ((directory (truename (uiop:ensure-directory-pathname (or cwd (uiop:getcwd)))))
                    (params (%initialize-params directory provider model initialize)))
               (setf process (sb-ext:run-program path '("--profile" "sdk") :search t :wait nil
                                                 :directory directory :external-format :utf-8
                                                 :input :stream :output :stream :error :stream))
               (sb-thread:with-mutex ((client-lock client))
                 (setf (client-process client) process
                       (client-initialize-deadline client) (+ (%now) initialize-timeout))
                 (%request-locked client "initialize" params))
               (setf stdout-worker (sb-thread:make-thread
                                    (lambda () (%read-stdout client (sb-ext:process-output process)))
                                    :name "DSH SDK stdout"))
               (setf stderr-worker (sb-thread:make-thread
                                    (lambda () (%read-stderr client (sb-ext:process-error process)))
                                    :name "DSH SDK stderr"))
               (%write-stdin client (sb-ext:process-input process)))
           (error (condition)
             (sb-thread:with-mutex ((client-lock client))
               (unless (client-failure client)
                 (setf (client-failure client)
                       (if process
                           (format nil "Cannot write DSH SDK stdin: ~A" condition)
                           (format nil "Cannot start DSH SDK (~A --profile sdk) in ~A: ~A"
                                   path (or cwd "current directory") condition)))))))
      (%finalize-client client process stdout-worker stderr-worker))))

(defun start (&key (dsh-path "dsh") cwd (provider "deepseek-official") (model "deepseek-v4-flash")
                   initialize on-packet (initialize-timeout 30))
  "Launch DSH SDK asynchronously. CWD defaults to the current directory and
sets both child cwd and initialize.cwd. INITIALIZE is an optional JSON object
whose entries override the default wire fields (including provider/model).
ON-PACKET is an optional zero-argument wake hint, called by workers outside the
queue lock when a previously empty packet queue gains work. It must not block,
call STOP, or touch UI state; instead schedule a DRAIN on the consumer thread."
  (check-type dsh-path (or string pathname))
  (check-type initialize (or null hash-table))
  (check-type on-packet (or null function))
  (check-type initialize-timeout (real (0)))
  (let ((client (%make-client :on-packet on-packet))
        (path (etypecase dsh-path (string dsh-path) (pathname (namestring dsh-path)))))
    (setf (client-worker client)
          (sb-thread:make-thread (lambda () (%run-client client path cwd provider model initialize initialize-timeout))
                                 :name "DSH SDK stdin"))
    client))

(defun stop (client &key (timeout 3))
  "Stop accepting user input, request SDK shutdown, and join the owned worker.
Allow TIMEOUT seconds for cooperation before terminating a stuck child.
Disable wake hints while closing; final packets are still available via DRAIN.
Call on the owning consumer thread (not from ON-PACKET). Safe to repeat."
  (check-type timeout (real 0))
  (unless (eq (client-worker client) sb-thread:*current-thread*)
    (sb-thread:with-mutex ((client-lock client))
      (setf (client-on-packet client) nil)
      (unless (member (client-state client) '(:stopping :closed))
        (let ((ready (eq (client-state client) :ready)))
          (setf (client-state client) :stopping (client-stop-deadline client) (+ (%now) timeout))
          (clrhash (client-requests client))
          (when ready (%queue-shutdown-locked client))))
      (sb-thread:condition-notify (client-wake client)))
    ;; A writer blocked in the kernel cannot check its own deadline. Signal the
    ;; owned process from here as a backstop; never write to its pipes here.
    (when (%join (client-worker client) timeout)
      (let ((process (sb-thread:with-mutex ((client-lock client)) (client-process client))))
        (when (and process (sb-ext:process-alive-p process))
          (sb-thread:with-mutex ((client-lock client))
            (unless (or (client-failure client) (eq (client-state client) :closed))
              (setf (client-failure client) "DSH SDK did not exit after shutdown in time.")))
          (%signal-process process 15))
        (when (%join (client-worker client) 0.5)
          (%signal-process process 9)
          (%join (client-worker client) 1.5))))
    ;; Even after forced shutdown, the caller can release its wake target as
    ;; soon as STOP returns. No current/future callback can then touch it.
    (sb-thread:with-mutex ((client-lock client))
      (loop while (plusp (client-callback-count client))
            do (sb-thread:condition-wait (client-callback-drained client) (client-lock client)))))
  (values))
