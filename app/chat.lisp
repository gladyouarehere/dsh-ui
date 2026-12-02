(defpackage #:dsh-ui/chat
  (:use #:cl)
  (:local-nicknames (#:json #:dsh-ui/json) (#:sdk #:dsh-ui/sdk))
  (:export #:make-chat-state #:chat-state-backend #:chat-state-status
           #:chat-state-session-id #:chat-state-entries #:chat-state-request
           #:chat-state-busy-p #:chat-state-ready-p #:chat-state-revision #:chat-entry-kind #:chat-entry-text
           #:chat-set-error #:chat-submit #:chat-resume #:chat-answer #:chat-receive))

(in-package #:dsh-ui/chat)

(defstruct chat-entry kind text)
(defstruct call name arguments)
(defstruct input-request rpc-id session-id request-id kind title detail questions
  (index 0) selected answers view)
(defstruct operation id kind session-id idle-p command-id completion)

(defstruct (chat-state (:constructor %make-chat-state))
  backend query resume answer
  (phase :connecting)
  session-id entries tail (revision 0) requests operation last-error
  assistant-text
  (calls (make-hash-table :test 'equal))
  (descendants (make-hash-table :test 'equal)))

(defun make-chat-state (&key offline (query #'sdk:query) (resume #'sdk:resume)
                             (answer #'sdk:answer))
  (%make-chat-state :phase (if offline :offline :connecting)
                    :query query :resume resume :answer answer))

(defun text (value &optional (fallback ""))
  (if (stringp value) value fallback))

(defun nonblank-p (value)
  (and (stringp value)
       (find-if-not (lambda (c) (member c '(#\Space #\Tab #\Newline #\Return))) value)))

(defun items (value)
  (when (and (vectorp value) (not (stringp value))) (coerce value 'list)))

(defun add-entry (state kind value)
  (when (nonblank-p value)
    (let ((cell (list (make-chat-entry :kind kind :text value))))
      (if (chat-state-tail state)
          (setf (cdr (chat-state-tail state)) cell)
          (setf (chat-state-entries state) cell))
      (setf (chat-state-tail state) cell)
      (incf (chat-state-revision state)))))

(defun chat-set-error (state message)
  (setf (chat-state-last-error state) message)
  (add-entry state :error message)
  nil)

(defun chat-state-busy-p (state)
  (or (chat-state-operation state) (chat-state-requests state)))

(defun chat-state-status (state)
  (let ((request (first (chat-state-requests state)))
        (op (chat-state-operation state)))
    (cond
      (request (if (eq (input-request-kind request) :approval)
                   "Waiting for permission" "Waiting for your answer"))
      ((and op (eq (operation-kind op) :resume)) "Resuming session…")
      ((chat-state-last-error state) (chat-state-last-error state))
      (op "Agent working…")
      (t (ecase (chat-state-phase state)
           (:connecting "Connecting to DSH…")
           (:offline "Offline — no agent connected")
           (:closed "DSH disconnected")
           (:ready "Ready"))))))

(defun active-session-p (state id)
  (and (stringp id)
       (or (equal id (chat-state-session-id state))
           (gethash id (chat-state-descendants state)))))

(defun chat-state-ready-p (state)
  (eq (chat-state-phase state) :ready))

(defun can-send-p (state)
  (and (chat-state-ready-p state) (not (chat-state-busy-p state))))

(defun unavailable-message (state)
  (case (chat-state-phase state)
    (:connecting "DSH is still connecting.")
    (:offline "This window is offline.")
    (:closed "DSH is disconnected. Restart the window to reconnect.")
    (otherwise "Finish the current interaction first.")))

(defun new-session-id ()
  (string-downcase (format nil "dsh-ui-~32,'0X" (random (ash 1 128) (make-random-state t)))))

(defun chat-submit (state prompt)
  (cond
    ((not (nonblank-p prompt)) nil)
    ((not (can-send-p state)) (chat-set-error state (unavailable-message state)))
    (t
     (let* ((session-id (or (chat-state-session-id state) (new-session-id)))
            (id (funcall (chat-state-query state) (chat-state-backend state) session-id prompt)))
       (unless id (return-from chat-submit (chat-set-error state "DSH could not queue the prompt.")))
       (setf (chat-state-session-id state) session-id
             (chat-state-operation state) (make-operation :id id :kind :query :session-id session-id)
             (chat-state-assistant-text state) nil
             (chat-state-last-error state) nil)
       (add-entry state :user prompt)
       t))))

(defun chat-resume (state session-id)
  (cond
    ((not (nonblank-p session-id)) (chat-set-error state "Usage: /resume SESSION-ID"))
    ((not (can-send-p state)) (chat-set-error state (unavailable-message state)))
    ((equal session-id (chat-state-session-id state))
     (add-entry state :system (format nil "Session ~A is already active." session-id)) t)
    (t
     (let ((id (funcall (chat-state-resume state) (chat-state-backend state) session-id)))
       (unless id
         (return-from chat-resume (chat-set-error state "DSH could not queue the resume request.")))
       (setf (chat-state-operation state) (make-operation :id id :kind :resume :session-id session-id)
             (chat-state-last-error state) nil)
       t))))

(defun choice (label value &key description selected)
  (list :label label :value value :description description :selected selected))

(defun question-item (request)
  (nth (input-request-index request) (input-request-questions request)))

(defun question-multiselect-p (item)
  (eq t (json:get item "multiSelect")))

(defun question-free-text-p (item)
  (not (equal "approval" (json:get (json:get item "intent") "kind"))))

(defun question-labels (item)
  (remove-if-not (lambda (option) (nonblank-p (json:get option "label")))
                 (items (json:get item "options"))))

(defun question-action (request action &optional data)
  (list (input-request-rpc-id request) (input-request-index request) action data))

(defun make-request-view (request)
  (flet ((value (action &optional data) (question-action request action data)))
    (ecase (input-request-kind request)
      (:approval
       (list :kind :approval :id (value :identity) :title (input-request-title request)
             :text (input-request-detail request)
             :choices (list (choice "Allow once" (value :decision "allowed-once"))
                            (choice "Deny" (value :decision "rejected"))
                            (choice "Dismiss" (value :cancel)))))
      (:question
       (let* ((item (question-item request))
              (multi (question-multiselect-p item))
              (heading (text (json:get item "header") "Question"))
              (question (text (json:get item "question")))
              (detail (json:get item "detail"))
              (options
                (loop for option in (question-labels item)
                      for label = (json:get option "label")
                      for selected = (member label (input-request-selected request) :test #'equal)
                      collect (choice (if multi (format nil "[~A] ~A" (if selected "x" " ") label) label)
                                      (value (if multi :toggle :select) label)
                                      :selected (not (null selected))
                                      :description (text (json:get option "description"))))))
         (list :kind :question :id (value :identity)
               :title (format nil "~A (~D/~D)" heading (1+ (input-request-index request))
                              (length (input-request-questions request)))
               :text (if (nonblank-p detail) (format nil "~A~%~A" question detail) question)
               :free-text-p (question-free-text-p item)
               :choices (append options
                                (when (and multi (input-request-selected request))
                                  (list (choice "Confirm selection" (value :confirm))))
                                (list (choice "Dismiss" (value :cancel))))))))))

(defun chat-state-request (state)
  (let ((request (first (chat-state-requests state))))
    (when request
      (or (input-request-view request)
          (setf (input-request-view request) (make-request-view request))))))

(defun send-answer (state request result summary)
  (if (funcall (chat-state-answer state) (chat-state-backend state)
               (input-request-rpc-id request) result)
      (progn
        (pop (chat-state-requests state))
        (add-entry state :system summary)
        t)
      (chat-set-error state "The request could not be answered. It may have expired.")))

(defun complete-question (state request selected &optional custom)
  (let* ((item (question-item request))
         (row (json:object "id" (json:get item "id") "selected" (coerce selected 'vector)))
         (answers (cons row (input-request-answers request))))
    (when custom (setf (gethash "custom" row) custom))
    (if (< (1+ (input-request-index request)) (length (input-request-questions request)))
        (progn
          (setf (input-request-selected request) nil
                (input-request-answers request) answers (input-request-view request) nil)
          (incf (input-request-index request))
          t)
        (send-answer state request (json:object "answers" (coerce (reverse answers) 'vector))
                     "Question answered."))))

(defun chat-answer (state answer)
  (let* ((request (first (chat-state-requests state)))
         (item (and request (question-item request))))
    (unless request (return-from chat-answer nil))
    (cond
      ((stringp answer)
       (when (and item (nonblank-p answer) (question-free-text-p item))
         (complete-question state request (input-request-selected request) answer)))
      ((and (listp answer) (= (length answer) 4)
            (equal (first answer) (input-request-rpc-id request))
            (eql (second answer) (input-request-index request)))
       (destructuring-bind (id index action data) answer
         (declare (ignore id index))
         (case action
           (:cancel (send-answer state request
                                 (if (eq (input-request-kind request) :approval)
                                     (json:object "outcome" "cancelled")
                                     (json:object "cancelled" t))
                                 "Request dismissed."))
           (:decision
            (when (and (eq (input-request-kind request) :approval)
                       (member data '("allowed-once" "rejected") :test #'equal))
              (send-answer state request (json:object "outcome" data)
                           (if (equal data "allowed-once") "Allowed once." "Permission denied."))))
           ((:select :toggle)
            (when (find data (question-labels item)
                        :key (lambda (option) (json:get option "label")) :test #'equal)
              (if (question-multiselect-p item)
                  (progn
                    (if (member data (input-request-selected request) :test #'equal)
                        (setf (input-request-selected request)
                              (remove data (input-request-selected request) :test #'equal))
                        (setf (input-request-selected request)
                              (append (input-request-selected request) (list data))))
                    (setf (input-request-view request) nil)
                    t)
                  (complete-question state request (list data)))))
           (:confirm
            (when (and item (question-multiselect-p item) (input-request-selected request))
              (complete-question state request (input-request-selected request))))))))))

(defun queue-request (state request)
  (unless (find (input-request-rpc-id request) (chat-state-requests state)
                :key #'input-request-rpc-id :test #'equal)
    (setf (chat-state-requests state) (append (chat-state-requests state) (list request)))))

(defun receive-request (state method params rpc-id)
  (let ((session-id (json:get params "sessionId")))
    (cond
      ((equal method "approval/request")
       (if (active-session-p state session-id)
           (let* ((tool (text (json:get params "toolName") "Tool"))
                  (reason (text (json:get params "reason") "This tool needs your permission."))
                  (call-id (json:get params "callId"))
                  (call (and call-id (gethash (cons session-id call-id) (chat-state-calls state))))
                  (arguments (and call (call-arguments call))))
             (queue-request state
                            (make-input-request :rpc-id rpc-id :session-id session-id :kind :approval
                                                :title (format nil "Permission · ~A" tool)
                                                :detail (format nil "~A~@[~%Call: ~A~]~@[~%Arguments: ~A~]"
                                                                reason (and (nonblank-p call-id) call-id)
                                                                (and (nonblank-p arguments) arguments)))))
           (funcall (chat-state-answer state) (chat-state-backend state) rpc-id
                    (json:object "outcome" "cancelled"))))
      ((equal method "user-question/ask")
       (let ((questions (items (json:get params "questions"))))
         (if (and (active-session-p state session-id) questions
                  (every (lambda (q) (and (nonblank-p (json:get q "id"))
                                          (nonblank-p (json:get q "question")))) questions))
             (queue-request state (make-input-request :rpc-id rpc-id :session-id session-id
                                                      :request-id (json:get params "requestId")
                                                      :kind :question :questions questions))
             (funcall (chat-state-answer state) (chat-state-backend state) rpc-id
                      (json:object "cancelled" t))))))))

(defun blocks-text (message)
  (with-output-to-string (out)
    (loop with seen = nil
          for block in (items (json:get message "content"))
          for value = (json:get block "text")
          when (and (equal (json:get block "type") "text") (nonblank-p value)) do
            (when seen (terpri out))
            (setf seen t)
            (write-string value out))))

(defun short-text (value &optional (limit 480))
  (if (> (length value) limit)
      (concatenate 'string (subseq value 0 limit) "…") value))

(defun session-event (state event session-id)
  (let ((kind (json:get event "type")) (data (json:get event "data")))
    (cond
      ((and (equal session-id (chat-state-session-id state)) (equal kind "assistant/message"))
       (let ((message (blocks-text (json:get data "message"))))
         (when (nonblank-p message)
           (setf (chat-state-assistant-text state) message)
           (add-entry state :assistant message))))
      ((equal kind "tool/call")
       (let ((id (json:get data "callId")) (name (text (json:get data "name") "tool")))
         (setf (gethash (cons session-id id) (chat-state-calls state))
               (make-call :name name :arguments (json:get data "arguments")))
         (add-entry state :tool (format nil "→ ~A" name))))
      ((equal kind "tool/result")
       (let* ((message (json:get data "message"))
              (key (cons session-id (json:get message "toolCallId")))
              (call (gethash key (chat-state-calls state)))
              (failed (eq t (json:get message "isError")))
              (summary (if failed (text (json:get (json:get data "error") "reason") (blocks-text message)) "")))
         (remhash key (chat-state-calls state))
         (add-entry state :tool (format nil "← ~A · ~A~@[ — ~A~]" (if call (call-name call) "tool")
                                        (if failed "failed" "done") (when (nonblank-p summary) (short-text summary))))))
      ((and (equal session-id (chat-state-session-id state)) (equal kind "turn/end"))
       (let* ((reason (json:get data "reason")) (kind (json:get reason "kind")))
         (cond
           ((equal kind "error")
            (chat-set-error state (text (json:get (json:get reason "error") "message") "Agent turn failed.")))
           ((member kind '("aborted" "blocked" "max-tokens") :test #'equal)
            (add-entry state :system (format nil "Turn ended: ~A." kind)))))))))

(defun finish-operation (state)
  (setf (chat-state-operation state) nil))

(defun complete-command (state params)
  (let ((response (json:get params "finalResponse")))
    (when (and (nonblank-p response) (not (equal response (chat-state-assistant-text state))))
      (add-entry state :assistant response))
    (finish-operation state)))

(defun drop-approvals (state session-id)
  ;; The SDK has no approval-cancelled notification. A blocking approval is
  ;; stale once its owning agent is idle or disposed, even after an aborted turn.
  (setf (chat-state-requests state)
        (remove-if (lambda (request)
                     (and (eq (input-request-kind request) :approval)
                          (equal session-id (input-request-session-id request))))
                   (chat-state-requests state))))

(defun receive-notification (state method params)
  (let ((session-id (json:get params "sessionId")) (op (chat-state-operation state)))
    (cond
      ((equal method "subagent.started")
       (let ((child (json:get params "childSessionId")))
         (when (and (stringp child) (active-session-p state (json:get params "parentSessionId")))
           (setf (gethash child (chat-state-descendants state)) t)
           (add-entry state :tool (format nil "Subagent started: ~A" child)))))
      ((equal method "subagent.finished")
       (let ((child (json:get params "childSessionId")))
         (when (remhash child (chat-state-descendants state))
           (drop-approvals state child)
           (add-entry state :tool (format nil "Subagent finished: ~A (~A)" child
                                          (text (json:get params "status") "unknown"))))))
      ((equal method "user-question.cancelled")
       (let ((request-id (json:get params "requestId")))
         (setf (chat-state-requests state)
               (remove-if (lambda (request)
                            (and (eq :question (input-request-kind request))
                                 (equal request-id (input-request-request-id request))
                                 (equal session-id (input-request-session-id request))))
                          (chat-state-requests state)))))
      ((not (active-session-p state session-id)) nil)
      ((equal method "session.event") (session-event state (json:get params "event") session-id))
      ((and (equal method "session.status") (equal "idle" (json:get params "status")))
       (drop-approvals state session-id)
       (when (and op (equal session-id (chat-state-session-id state)))
         (if (eq (operation-kind op) :turn) (finish-operation state)
             (setf (operation-idle-p op) t))))
      ((and (equal session-id (chat-state-session-id state)) op
            (equal method "session.query.completed"))
          (cond
            ((and (eq :command (operation-kind op))
                  (equal (operation-command-id op) (json:get params "commandId")))
             (complete-command state params))
            ((eq :query (operation-kind op)) (setf (operation-completion op) params)))))))

(defun receive-response (state packet)
  (let ((op (chat-state-operation state)) (method (getf packet :method))
        (result (getf packet :result)))
    (cond
      ((equal method "initialize")
       (setf (chat-state-phase state) :ready (chat-state-last-error state) nil))
      ((not (and op (eql (getf packet :id) (operation-id op)))) nil)
      ((equal method "session/resume")
       (setf (chat-state-session-id state) (operation-session-id op)
             (chat-state-entries state) nil (chat-state-tail state) nil
             (chat-state-requests state) nil)
       (clrhash (chat-state-descendants state))
       (clrhash (chat-state-calls state))
       (finish-operation state)
       (add-entry state :system (format nil "Resumed ~A. New events appear below."
                                        (chat-state-session-id state))))
      ((equal method "session/query")
       (cond
         ((equal "prompt" (json:get result "kind"))
          (if (operation-idle-p op) (finish-operation state) (setf (operation-kind op) :turn)))
         ((equal "command" (json:get result "kind"))
          (let* ((execution (json:get result "execution"))
                 (command-id (json:get execution "commandId"))
                 (outcome (json:get execution "result"))
                 (early (operation-completion op)))
            (cond
              ((equal (json:get outcome "kind") "error")
               (finish-operation state)
               (chat-set-error state (text (json:get outcome "text") "DSH command failed.")))
              ((and (stringp command-id) early (equal command-id (json:get early "commandId")))
               (complete-command state early))
              ((stringp command-id)
               (setf (operation-kind op) :command (operation-command-id op) command-id))
              (t (finish-operation state) (chat-set-error state "DSH returned a command without an ID.")))))
         (t (finish-operation state) (chat-set-error state "Unrecognized response to the prompt.")))))))

(defun chat-receive (state packet)
  "Apply one SDK packet on the same thread that owns the state and view."
  (let ((op (chat-state-operation state)))
    (case (getf packet :kind)
      (:response (receive-response state packet))
      (:notification (receive-notification state (getf packet :method) (getf packet :params)))
      (:request (receive-request state (getf packet :method) (getf packet :params) (getf packet :id)))
      (:error
       (when (eql (getf packet :id) (and op (operation-id op))) (finish-operation state))
       (when (getf packet :fatal)
         (setf (chat-state-phase state) :closed (chat-state-requests state) nil)
         (finish-operation state))
       (chat-set-error state (text (getf packet :message) "Unknown SDK error.")))
      (:closed
       (setf (chat-state-phase state) :closed (chat-state-requests state) nil)
       (finish-operation state)
       (unless (chat-state-last-error state)
         (chat-set-error state (text (getf packet :message) "DSH disconnected.")))))))
