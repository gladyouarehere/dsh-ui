(defpackage #:dsh-ui-live
  (:use #:cl)
  (:export #:start-server #:stop-server))

(in-package #:dsh-ui-live)

;;; One UTF-8 JSON object and LF in each direction per connection. Socket
;;; transport and target identity are checked *before* queueing work. There is
;;; deliberately no default path, discovery, network listener or remote setup.
(defconstant +protocol+ 1)
(defconstant +request-limit+ 65536)
(defconstant +response-limit+ 1048576)
(defconstant +io-timeout+ 3)
(defconstant +ui-timeout+ 10)

(define-condition live-error (error)
  ((code :initarg :code :reader error-code)
   (message :initarg :message :reader error-message))
  (:report (lambda (c out) (write-string (error-message c) out))))

(defun fail (code control &rest args)
  (error 'live-error :code code :message (apply #'format nil control args)))

(defun truncate-string (text limit)
  (if (<= (length text) limit) text (concatenate 'string (subseq text 0 limit) "…")))

(defun condition-text (condition)
  (let ((text (truncate-string (or (ignore-errors (princ-to-string condition)) "Unprintable Lisp condition.") 2000)))
    ;; Conditions may themselves mention non-Unicode SBCL characters. Never
    ;; lose the JSON error reply just because its diagnostic cannot be encoded.
    (map 'string (lambda (c)
                   (if (or (<= #xd800 (char-code c) #xdfff) (> (char-code c) #x10ffff))
                       #\Replacement_Character c)) text)))

(defun valid-app-id-p (id)
  (and (stringp id) (<= 1 (length id) 128)
       (every (lambda (c) (or (char<= #\a c #\z) (char<= #\A c #\Z)
                              (char<= #\0 c #\9) (find c "._-"))) id)))

(defun valid-instance-id-p (id)
  (and (stringp id) (= (length id) 32) (every (lambda (c) (find c "0123456789abcdef")) id)))

(defun random-instance-id ()
  (let ((bytes (make-array 16 :element-type '(unsigned-byte 8))))
    (with-open-file (source "/dev/urandom" :element-type '(unsigned-byte 8))
      (unless (= (read-sequence bytes source) (length bytes))
        (error "Could not generate live instance ID.")))
    (string-downcase (format nil "~{~2,'0X~}" (coerce bytes 'list)))))

(defun lstat-if-exists (path)
  (handler-case (sb-posix:lstat path)
    (sb-posix:syscall-error (c)
      (unless (= (sb-posix:syscall-errno c) sb-posix:enoent) (error c)))))

(defun private-socket-path (path)
  (let* ((name (etypecase path (string path) (pathname (sb-ext:native-namestring path))))
         (uid (sb-posix:geteuid))
         (last (position #\/ name :from-end t)))
    ;; SB-BSD-SOCKETS and SB-POSIX don't necessarily encode non-ASCII path
    ;; strings the same way. Validate exactly the pathname we'll bind/lstat.
    (unless (and last (plusp last) (< last (1- (length name))) (char= (char name 0) #\/)
                 (<= (length name) 107)
                 (every (lambda (c) (<= 32 (char-code c) 126)) name))
      (fail "invalid_socket_path" "Expected an absolute printable ASCII Unix socket path of at most 107 bytes."))
    (loop for start = 1 then (1+ end)
          for end = (position #\/ name :start start)
          for part = (subseq name start end)
          do (when (member part '("" "." "..") :test #'equal)
               (fail "invalid_socket_path" "Socket path has an empty, dot, or dot-dot component."))
          while end
          do (let* ((dir (subseq name 0 end))
                    (stat (lstat-if-exists dir)))
               (unless stat (fail "socket_missing" "Socket directory does not exist: ~A" dir))
               (let ((mode (sb-posix:stat-mode stat)) (owner (sb-posix:stat-uid stat)))
                 (unless (and (sb-posix:s-isdir mode)
                              (if (= end last)
                                  (and (= owner uid) (zerop (logand mode #o077)))
                                  ;; Sticky ancestors (e.g. /tmp) protect our owned entries.
                                  (and (or (= owner 0) (= owner uid))
                                       (or (zerop (logand mode #o022)) (logtest mode #o1000)))))
                   (fail "insecure_socket" "Unsafe socket directory (use a private owner-only directory): ~A" dir)))))
    (copy-seq name)))

(defun owned-socket-p (stat)
  (and stat (sb-posix:s-issock (sb-posix:stat-mode stat))
       (= (sb-posix:stat-uid stat) (sb-posix:geteuid))))

(defun unlink-own-socket (path identity)
  (when identity
    ;; Do not follow a path whose parent has disappeared or been replaced.
    (let* ((safe-path (handler-case (private-socket-path path)
                        (live-error () nil)))
           (stat (and safe-path (lstat-if-exists safe-path))))
      (when (and (owned-socket-p stat)
                 (= (sb-posix:stat-dev stat) (sb-posix:stat-dev identity))
                 (= (sb-posix:stat-ino stat) (sb-posix:stat-ino identity)))
        (sb-posix:unlink safe-path)))))

(defun same-user-peer-p (socket)
  ;; Linux SO_PEERCRED returns a struct ucred (pid_t, uid_t, gid_t).
  (cffi:with-foreign-objects ((creds :uint 3) (len :uint))
    (setf (cffi:mem-ref len :uint) (* 3 (cffi:foreign-type-size :uint)))
    (and (zerop (cffi:foreign-funcall "getsockopt"
                                     :int (sb-bsd-sockets:socket-file-descriptor socket)
                                     :int sb-bsd-sockets-internal::sol-socket
                                     :int 17 :pointer creds :pointer len :int))
         (= (cffi:mem-ref len :uint) (* 3 (cffi:foreign-type-size :uint)))
         (= (cffi:mem-aref creds :uint 1) (sb-posix:geteuid)))))

(defun resolve-package (designator)
  (or (find-package designator)
      (and (stringp designator) (find-package (string-upcase designator)))
      (fail "package_not_found" "Lisp package ~S does not exist." designator)))

(defun printed-value (value &optional (limit 2000))
  (let ((*print-length* 40) (*print-level* 8) (*print-circle* t)
        (*print-pretty* nil) (*print-readably* nil))
    (truncate-string (or (ignore-errors (prin1-to-string value)) "#<unprintable value>") limit)))

(defun inspect-symbol (spec default-package)
  (let* ((colon (position #\: spec))
         (package (cond ((null colon) default-package)
                        ((zerop colon) (find-package :keyword))
                        (t (resolve-package (subseq spec 0 colon)))))
         (start (if colon (1+ colon) 0))
         (internal-p (and colon (plusp colon) (< start (length spec)) (char= (char spec start) #\:))))
    (when internal-p (incf start))
    (when (or (= start (length spec)) (position #\: spec :start start)
              (find-if (lambda (c) (find c '(#\Space #\Tab #\Return #\Newline))) spec))
      (fail "invalid_request" "Expected SYMBOL, PACKAGE:SYMBOL, or PACKAGE::SYMBOL."))
    (let ((name (subseq spec start)))
      (multiple-value-bind (symbol visibility) (find-symbol name package)
        (unless visibility (setf (values symbol visibility) (find-symbol (string-upcase name) package)))
        (unless (and visibility (or (null colon) internal-p (eq visibility :external)))
          (fail "symbol_not_found" "Lisp symbol ~S was not found." spec))
        (let* ((bound (boundp symbol)) (fbound (fboundp symbol))
               (special (special-operator-p symbol)) (macro (macro-function symbol))
               (fn (and fbound (not special) (or macro (symbol-function symbol))))
               (kind (cond (special "special-operator") (macro "macro")
                           ((typep fn 'generic-function) "generic-function")
                           (fbound "function") (t "none")))
               (args (and fn (ignore-errors
                               (let ((result (sb-introspect:function-lambda-list fn)))
                                 (unless (eq result :unknown) (printed-value result 500))))))
               (file (and fn (ignore-errors
                               (let* ((info (sb-introspect:find-definition-source fn))
                                      (path (and info (sb-introspect:definition-source-pathname info))))
                                 (and path (namestring path)))))))
          (dsh-ui/json:object "ok" t "found" t "name" (symbol-name symbol)
                              "package" (package-name (symbol-package symbol))
                              "kind" kind "fbound" (if fbound t :false) "bound" (if bound t :false)
                              "arglist" (or args :null) "source_file" (or file :null)
                              "function_doc" (or (and fbound (documentation symbol 'function)) :null)
                              "variable_doc" (or (and bound (documentation symbol 'variable)) :null)
                              "value" (if bound (printed-value (symbol-value symbol)) :null)))))))

(defun error-object (code message)
  (dsh-ui/json:object "ok" :false "code" code "error" message))

(defun evaluate-source (source package)
  (let* ((out (make-string-output-stream)) (err (make-string-output-stream))
         (in (make-string-input-stream "")) (term (make-two-way-stream in out))
         (*package* package) (*readtable* (copy-readtable nil)) (*read-eval* nil) (*read-base* 10)
         (*load-pathname* nil) (*load-truename* nil)
         (*standard-output* out) (*error-output* err) (*trace-output* out)
         (*standard-input* in) (*terminal-io* term) (*debug-io* term) (*query-io* term)
         (*debugger-hook* nil)
         (exit (gensym))
         (sb-ext:*invoke-debugger-hook*
           (lambda (condition &rest ignored)
             (declare (ignore ignored))
             (throw exit (error-object "lisp_error" (condition-text condition)))))
         (result
           (catch exit
             (handler-case
                 (let ((eof (gensym)) (vals nil) (read-any nil))
                   (with-input-from-string (stream source)
                     (loop for form = (read stream nil eof) until (eq form eof)
                           do (setf vals (multiple-value-list (eval form)) read-any t)))
                   (unless read-any (fail "invalid_request" "The Lisp file contained no forms."))
                   (dsh-ui/json:object "ok" t "values" (map 'vector #'printed-value vals)))
               (live-error (c) (error-object (error-code c) (error-message c)))
               (serious-condition (c)
                 (let ((object (error-object "lisp_error" (condition-text c))))
                   (setf (gethash "error_type" object) (printed-value (type-of c)))
                   object))))))
    (setf (gethash "package" result) (or (package-name *package*) :null)
          (gethash "stdout" result) (truncate-string (get-output-stream-string out) 16384)
          (gethash "stderr" result) (truncate-string (get-output-stream-string err) 16384))
    result))

(defstruct server
  path identity socket thread app app-id instance-id default-package state-provider
  (pid (sb-posix:getpid))
  (active t)
  (lock (sb-thread:make-mutex :name "infinity-live lifecycle")))

(defun response-bytes (server object)
  (setf (gethash "protocol" object) +protocol+
        (gethash "app_id" object) (server-app-id server)
        (gethash "pid" object) (server-pid server)
        (gethash "instance_id" object) (server-instance-id server))
  (let ((bytes (sb-ext:string-to-octets (dsh-ui/json:encode object) :external-format :utf-8)))
    (when (> (length bytes) +response-limit+)
      (fail "response_too_large" "Live response exceeds ~D bytes." +response-limit+))
    bytes))

(defun error-bytes (server condition default-code)
  (response-bytes server
                  (error-object (if (typep condition 'live-error) (error-code condition) default-code)
                                (condition-text condition))))

(defun read-message (stream)
  (let ((bytes (make-array 256 :element-type '(unsigned-byte 8) :adjustable t :fill-pointer 0)))
    (loop for byte = (read-byte stream nil nil)
          do (cond ((null byte) (fail "invalid_request" "EOF before JSON request terminator."))
                   ((= byte 10) (return))
                   ((>= (length bytes) +request-limit+)
                    (fail "request_too_large" "Live request exceeds ~D bytes." +request-limit+))
                   (t (vector-push-extend byte bytes))))
    (let ((obj (dsh-ui/json:decode (sb-ext:octets-to-string bytes :external-format :utf-8))))
      (unless (hash-table-p obj) (fail "invalid_request" "Expected a JSON request object."))
      obj)))

(defun validate-request (server request)
  (let* ((op (gethash "op" request))
         (args (cond ((equal op "status") nil)
                     ((equal op "inspect") '("symbol" "package"))
                     ((equal op "eval") '("code" "package"))
                     (t (fail "invalid_request" "Expected status, inspect, or eval."))))
         (app-id (gethash "app_id" request))
         (pid (gethash "pid" request))
         (instance-id (gethash "instance_id" request))
         (package (gethash "package" request)))
    (unless (eql (gethash "protocol" request) +protocol+)
      (fail "protocol_mismatch" "Live protocol version ~D is required." +protocol+))
    (maphash (lambda (key value)
               (declare (ignore value))
               (unless (or (member key args :test #'equal)
                           (member key '("protocol" "op" "app_id" "pid" "instance_id") :test #'equal))
                 (fail "invalid_request" "Unexpected request field ~S." key)))
             request)
    (unless (and (valid-app-id-p app-id)
                 (if (nth-value 1 (gethash "pid" request)) (typep pid '(integer 1 #x7fffffff))
                     (not (equal op "eval")))
                 (or (not (nth-value 1 (gethash "instance_id" request))) (valid-instance-id-p instance-id)))
      (fail "invalid_target" "An explicit app ID is required (and an explicit PID for eval)."))
    (unless (and (equal app-id (server-app-id server))
                 (or (not pid) (= pid (server-pid server)))
                 (or (not instance-id) (equal instance-id (server-instance-id server))))
      (fail "target_mismatch" "Live target does not match; use status to identify the intended instance."))
    (when (and (nth-value 1 (gethash "package" request))
               (not (and (stringp package) (<= 1 (length package) 512))))
      (fail "invalid_request" "Expected a nonempty Lisp package name."))
    (values op package)))

(defun dispatch-ui (server request op package-name)
  (let ((package (if package-name (resolve-package package-name) (server-default-package server))))
    (cond ((equal op "status")
           (let* ((provider (server-state-provider server))
                  (state (and provider (funcall provider))))
             (dsh-ui/json:object "ok" t "socket" (server-path server) "transport" "unix"
                                 "package" (package-name package) "state" (or state :null))))
          ((equal op "inspect")
           (let ((symbol (gethash "symbol" request)))
             (unless (and (stringp symbol) (<= 1 (length symbol) 512))
               (fail "invalid_request" "Expected a nonempty Lisp symbol name."))
             (inspect-symbol symbol package)))
          (t
           (let ((code (gethash "code" request)))
             (unless (and (stringp code) (plusp (length code)))
                 (fail "invalid_request" "Expected nonempty Lisp source in code."))
             ;; Even an unsuccessful request can have changed an earlier form.
             (unwind-protect (evaluate-source code package)
               (iui:wake-ui (server-app server))))))))

(defun call-ui (server request op package)
  (let ((done (sb-thread:make-semaphore)) (state :queued) (result nil)
        (lock (server-lock server)))
    (sb-thread:with-mutex (lock)
      (unless (server-active server) (fail "server_stopping" "Live development is stopping."))
      (handler-case
          (iui:call-on-ui-thread
           (lambda ()
             (when (sb-thread:with-mutex (lock)
                     (when (and (eq state :queued) (server-active server)) (setf state :running)))
               (unwind-protect
                    (setf result
                          (handler-case
                              ;; Serialize while still on the UI thread: the provider may
                              ;; have returned app-owned objects mutated by future frames.
                              (response-bytes server (dispatch-ui server request op package))
                            (serious-condition (c)
                              (error-bytes server c (if (equal op "status") "status_error" "lisp_error")))))
                 (sb-thread:with-mutex (lock) (setf state :done))
                 (sb-thread:signal-semaphore done))))
           :app (server-app server) :wait nil)
        (serious-condition (c)
          ;; The queue entry might have been pushed before ns_app_wake failed.
          (setf state :cancelled)
          (fail "ui_unavailable" "Could not wake the UI: ~A" (condition-text c)))))
    (unless (sb-thread:wait-on-semaphore done :timeout +ui-timeout+)
      (sb-thread:with-mutex (lock)
        (case state
          (:queued (setf state :cancelled)
                   (fail "ui_timeout" "The UI did not start the request; it was cancelled."))
          (:running (fail "ui_timeout" "The UI did not finish in time; the request may have run. Do not retry blindly.")))))
    (or result (fail "ui_error" "UI request exited without a result."))))

(defun serve-client (server client)
  (let* ((stream (sb-bsd-sockets:socket-make-stream client :input t :output t
                                                    :element-type '(unsigned-byte 8) :buffering :full))
         (bytes (handler-case
                    (progn
                      (unless (same-user-peer-p client)
                        (fail "peer_mismatch" "Live connections require matching effective user IDs."))
                      (let ((request (sb-ext:with-timeout +io-timeout+ (read-message stream))))
                        (multiple-value-bind (op package) (validate-request server request)
                          (call-ui server request op package))))
                  (sb-ext:timeout (c) (error-bytes server c "request_timeout"))
                  (serious-condition (c) (error-bytes server c "invalid_request")))))
    (sb-ext:with-timeout +io-timeout+
      (write-sequence bytes stream)
      (write-byte 10 stream)
      (finish-output stream))))

(defun socket-loop (server)
  (let ((listener (server-socket server)))
    (loop
      (when (sb-sys:wait-until-fd-usable (sb-bsd-sockets:socket-file-descriptor listener) :input 0.25)
        (sb-sys:without-interrupts
          (let ((client nil))
            (unwind-protect
                 (progn
                   (setf client (sb-bsd-sockets:socket-accept listener))
                   (sb-sys:with-local-interrupts
                     (handler-case (serve-client server client) (serious-condition () nil))))
              (when client (ignore-errors (sb-bsd-sockets:socket-close client :abort t))))))))))

(defun start-server (&key enabled app-id socket app (package :cl-user) state-provider)
  "When ENABLED is T, bind SOCKET (an absolute ASCII path in an existing owner-only directory).
Use a fresh path: existing filesystem entries, including stale sockets, are never removed.
APP is the Infinity UI app passed to IUI:RUN-LIVE-LOOP. All state queries, inspections
and trusted same-user evaluation run between frames via IUI:CALL-ON-UI-THREAD. A
successful or partially applied eval wakes the frame loop; pass a render symbol to
RUN-LIVE-LOOP so redefinitions take effect. STATE-PROVIDER is a no-argument function
returning a JSON-compatible value (string keys, vectors, T/:FALSE/:NULL) or NIL.
Returns a server handle, or NIL without listening unless ENABLED is exactly T.
Stop the handle on the UI thread before destroying APP. This is not a Lisp sandbox:
eval may block the UI, and previously evaluated forms are not rolled back on error."
  (when (eq enabled t)
    (unless (valid-app-id-p app-id)
      (fail "invalid_target" "App ID must have 1–128 ASCII alphanumeric, dot, underscore or hyphen characters."))
    (unless socket (fail "invalid_socket_path" "Live development requires an explicit socket path."))
    (let* ((path (private-socket-path socket))
           (package (resolve-package package))
           (instance-id (random-instance-id))
           (listener (make-instance 'sb-bsd-sockets:local-socket :type :stream))
           (identity nil) (started nil))
      (unwind-protect
           (progn
             (when (lstat-if-exists path)
               (fail "socket_exists" "Refusing to overwrite an existing socket path: ~A" path))
             ;; The private parent makes the socket inaccessible to other users before chmod.
             ;; Do not change the process umask in this multithreaded application.
             (sb-bsd-sockets:socket-bind listener path)
             (setf identity (sb-posix:lstat path))
             (sb-posix:chmod path #o600)
             (sb-bsd-sockets:socket-listen listener 8)
             (let ((server (make-server :path path :identity identity :socket listener :app app
                                        :app-id (copy-seq app-id) :instance-id instance-id
                                        :default-package package :state-provider state-provider)))
               (setf (server-thread server) (sb-thread:make-thread (lambda () (socket-loop server))
                                                                   :name "infinity-live socket")
                     started t)
               server))
        (unless started
          (unwind-protect (sb-bsd-sockets:socket-close listener :abort t)
            (unlink-own-socket path identity)))))))

(defun stop-server (server)
  "Stop SERVER (or do nothing for NIL) and unlink only the socket entry it bound."
  (when server
    (let ((thread (sb-thread:with-mutex ((server-lock server))
                    (setf (server-active server) nil)
                    (prog1 (server-thread server) (setf (server-thread server) nil)))))
      (when thread
        ;; The worker only does IO and queues closures. Never interrupt UI evaluation.
        (unwind-protect
             (progn
               (when (sb-thread:thread-alive-p thread)
                 (ignore-errors (sb-thread:terminate-thread thread)))
               (sb-thread:join-thread thread :default nil))
          (unwind-protect (sb-bsd-sockets:socket-close (server-socket server) :abort t)
            (unlink-own-socket (server-path server) (server-identity server)))))))
  nil)
