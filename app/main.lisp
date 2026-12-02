(in-package #:dsh-ui)

(defconstant +editor-font+ 15.0f0)

(defun area-text (area)
  (let ((length (cffi:foreign-slot-value area '(:struct iui:ns-textarea) :len)))
    (if (zerop length) ""
        (cffi:foreign-string-to-lisp
         (cffi:foreign-slot-pointer area '(:struct iui:ns-textarea) :text)
         :count length :encoding :utf-8))))

(defun (setf area-text) (text area)
  (cffi:with-foreign-string ((pointer size) text :encoding :utf-8)
    (iui:checked (iui:ns-textarea-set area pointer (1- size))))
  text)

(defun active-state (state)
  (or state (error "DeepSeek Harness UI is not running on this thread.")))

(defun desktop-draft-text (&optional (state *desktop-state*))
  "Return the unsent chat draft on the UI thread, not a pending answer."
  (area-text (desktop-state-draft (active-state state))))

(defun (setf desktop-draft-text) (text &optional (state *desktop-state*))
  (setf (area-text (desktop-state-draft (active-state state))) text))

(defun whitespace-p (char)
  (find char '(#\Space #\Tab #\Newline #\Return #\Page)))

(defun trimmed-text (text)
  (string-trim '(#\Space #\Tab #\Newline #\Return #\Page) text))

(defun resume-command-p (text)
  (let ((prefix "/resume"))
    (and (>= (length text) (length prefix))
         (string= prefix text :end2 (length prefix))
         (or (= (length text) (length prefix))
             (whitespace-p (char text (length prefix)))))))

(defun request-free-text-p (request)
  (and request
       ;; Even a question with preset choices can accept a free answer.
       (getf request :free-text-p
             (and (eq (getf request :kind) :question) (not (getf request :choices))))))

(defun submit-draft (&optional (state *desktop-state*))
  "Submit the active input, retaining drafts until the chat accepted the text."
  (let* ((state (active-state state))
         (chat (desktop-state-chat state))
         (request (dsh-ui/chat:chat-state-request chat))
         (area (if request (desktop-state-answer state) (desktop-state-draft state)))
         (text (area-text area))
         (trimmed (trimmed-text text)))
    (when (and (plusp (length trimmed)) (or (not request) (request-free-text-p request)))
      (let ((accepted
              (cond
                (request (dsh-ui/chat:chat-answer chat text))
                ((resume-command-p trimmed)
                 (let ((session (trimmed-text (subseq trimmed (length "/resume")))))
                   (if (and (plusp (length session)) (notany #'whitespace-p session))
                       (dsh-ui/chat:chat-resume chat session)
                       (progn (dsh-ui/chat:chat-set-error chat "Usage: /resume SESSION-ID") nil))))
                (t (dsh-ui/chat:chat-submit chat text)))))
        (incf (desktop-state-revision state))
        (when accepted
          (setf (area-text area) ""))
        accepted))))

(defun answer-choice (state choice)
  (prog1 (dsh-ui/chat:chat-answer (desktop-state-chat state) (getf choice :value))
    (incf (desktop-state-revision state))))

(defun receive-sdk-packets (state)
  (let ((backend (desktop-state-backend state)))
    (when backend
      (let ((packets (dsh-ui/sdk:drain backend)))
        (when packets
          (dolist (packet packets)
            (dsh-ui/chat:chat-receive (desktop-state-chat state) packet))
          (incf (desktop-state-revision state)))))))

(defun set-option-string (options slot pointer length)
  (let ((string (cffi:foreign-slot-pointer options '(:struct iui:ns-app-options) slot)))
    (setf (cffi:foreign-slot-value string '(:struct iui:ns-string) :data) pointer
          (cffi:foreign-slot-value string '(:struct iui:ns-string) :len) length)))

(defun create-window (frames capture)
  (iui:ensure-library)
  (cffi:with-foreign-strings (((title title-size) "DeepSeek Harness UI" :encoding :utf-8)
                              ((id id-size) "dsh-ui" :encoding :utf-8)
                              ((path path-size) (or capture "") :encoding :utf-8))
    (cffi:with-foreign-object (options '(:struct iui:ns-app-options))
      (iui:ns-app-options-init options)
      (set-option-string options :title title (1- title-size))
      (set-option-string options :app-id id (1- id-size))
      (when capture (set-option-string options :capture-path path (1- path-size)))
      (setf (cffi:foreign-slot-value options '(:struct iui:ns-app-options) :width) 1000
            (cffi:foreign-slot-value options '(:struct iui:ns-app-options) :height) 740
            (cffi:foreign-slot-value options '(:struct iui:ns-app-options) :frames) frames)
      (let ((app (iui:ns-app-create options)))
        (when (cffi:null-pointer-p app)
          (error 'iui:stack-error :message (or (iui:ns-last-error app) "Cannot open the SDL3 window")))
        app))))

(defun start-sdk (app state dsh-path cwd provider model)
  (let ((chat (desktop-state-chat state)))
    (handler-case
        (let ((client (apply #'dsh-ui/sdk:start :dsh-path dsh-path :cwd cwd
                             ;; WAKE-UI is the thread-safe exception; receiving and dispatching
                             ;; the queued packets happens in RENDER-FRAME on the main thread.
                             :on-packet (lambda () (iui:wake-ui app))
                             (append (when provider (list :provider provider))
                                     (when model (list :model model))))))
          (setf (desktop-state-backend state) client
                (dsh-ui/chat:chat-state-backend chat) client))
      (error (condition)
        (dsh-ui/chat:chat-set-error chat (format nil "Cannot start DSH: ~A" condition))))))

(defun live-status (state)
  (let ((chat (desktop-state-chat state)))
    (dsh-ui/json:object
     "project_root" (namestring (asdf:system-source-directory :dsh-ui))
     "heading" *heading*
     "draft_length" (length (desktop-draft-text state))
     "entry_count" (length (dsh-ui/chat:chat-state-entries chat))
     "session_id" (or (dsh-ui/chat:chat-state-session-id chat) :null)
     "status" (dsh-ui/chat:chat-state-status chat))))

(defun start (&key offline (frames 0) capture live-socket (dsh-path "dsh") (cwd (uiop:getcwd))
                   provider model)
  "Open and drive the SDL window on the process main thread until STOP or close."
  (unless (sb-thread:main-thread-p)
    (error "DeepSeek Harness UI must start on the SBCL process main thread."))
  (when *desktop-state*
    (error "DeepSeek Harness UI is already running."))
  (iui:with-float-traps-masked
    (let ((app (create-window frames capture)))
      (unwind-protect
           (cffi:with-foreign-objects ((draft '(:struct iui:ns-textarea))
                                       (answer '(:struct iui:ns-textarea)))
             (iui:ns-textarea-init draft)
             (iui:ns-textarea-init answer)
             (let* ((state (make-desktop-state (dsh-ui/chat:make-chat-state :offline offline) draft answer))
                    (*desktop-state* state)
                    (server nil))
               (unwind-protect
                    (progn
                      (when live-socket
                        (setf server (dsh-ui-live:start-server
                                      :enabled t :app-id "dsh-ui" :socket live-socket
                                      :app app :package :dsh-ui
                                      :state-provider (lambda () (live-status state)))))
                      (unless offline (start-sdk app state dsh-path cwd provider model))
                      ;; Bounded invocations fail fast; interactive ones keep the live repair restart.
                      (if (plusp frames)
                          (iui:run-live-loop app 'render-frame :frames frames :on-error nil)
                          (iui:run-live-loop app 'render-frame)))
                 ;; Stop both workers before freeing the native window or its composer.
                 (unwind-protect (when server (dsh-ui-live:stop-server server))
                   (when (desktop-state-backend state)
                     (dsh-ui/sdk:stop (desktop-state-backend state)))))))
        (iui:ns-frame-abort app)
        (iui:ns-app-destroy app)))))

(defun stop ()
  "Stop the live loop cleanly. Call from the UI thread (or queue via IUI)."
  (active-state *desktop-state*)
  (iui:stop-live-loop))

(defun usage (&optional (stream *standard-output*))
  (format stream "Usage: dsh-ui [--offline] [--frames N] [--capture PNG] [--live-socket PATH]~%~
                  ~14T[--cwd DIRECTORY] [--dsh EXECUTABLE] [--provider NAME] [--model NAME]~%~%~
                  --offline      Do not launch the DSH SDK process.~%~
                  --frames N     Close after N presented frames (N > 0).~%~
                  --capture PNG  Save the last bounded frame, or the first frame if unbounded.~%~
                  --live-socket PATH  Opt in to trusted Lisp evaluation via a socket in a private directory.~%~
                   --cwd DIR      Workspace for DSH (defaults to the caller's working directory).~%~
                  --dsh PATH     DSH executable path or name (default: dsh).~%~
                  --provider ID  Select the DSH provider.~%~
                  --model ID     Select the DSH model.~%~
                  --help         Print this help without opening a window.~%~%~
                  In the composer, Enter adds a line, Ctrl+Enter sends, and /resume ID~%~
                  resumes a known DSH session. Scroll the transcript with the wheel or Page Up/Down.~%"))

(define-condition usage-error (error)
  ((message :initarg :message :reader usage-error-message))
  (:report (lambda (condition stream) (write-string (usage-error-message condition) stream))))

(defun invalid-option (control &rest args)
  (error 'usage-error :message (apply #'format nil control args)))

(defun parse-options (arguments)
  (let ((cwd (uiop:getcwd)) (base (uiop:getcwd))
        (dsh-path "dsh") (frames 0) offline capture live-socket provider model help)
    (labels ((value (option)
               (let ((text (pop arguments)))
                 (unless (and text (plusp (length text))
                              (not (and (>= (length text) 2) (string= text "--" :end1 2))))
                   (invalid-option "~A requires a value." option))
                 text))
             (absolute (text)
               (uiop:ensure-absolute-pathname (pathname text) base)))
      (loop while arguments for option = (pop arguments) do
        (cond
          ((member option '("--help" "-h") :test #'string=) (setf help t))
          ((string= option "--offline") (setf offline t))
          ((string= option "--frames")
           (let ((text (value option)))
             (unless (and (every #'digit-char-p text)
                          (<= 1 (setf frames (parse-integer text)) (1- (ash 1 64))))
               (invalid-option "--frames expects a positive 64-bit integer."))))
          ((string= option "--capture") (setf capture (namestring (absolute (value option)))))
          ((string= option "--live-socket")
            (setf live-socket (namestring (absolute (value option)))))
           ((string= option "--cwd") (setf cwd (uiop:ensure-directory-pathname (absolute (value option)))))
          ((string= option "--dsh")
           (let ((text (value option)))
             (setf dsh-path (if (find #\/ text) (namestring (absolute text)) text))))
          ((string= option "--provider") (setf provider (value option)))
          ((string= option "--model") (setf model (value option)))
          (t (invalid-option "Unknown option: ~A" option)))))
    (unless (or help offline (uiop:directory-exists-p cwd))
      (invalid-option "DSH workspace directory does not exist: ~A" (namestring cwd)))
    (values (list :offline offline :frames frames :capture capture :live-socket live-socket
                  :dsh-path dsh-path :cwd cwd :provider provider :model model)
            help)))

(defun main (arguments)
  (handler-case
      (multiple-value-bind (options help) (parse-options arguments)
        (if help (usage) (apply #'start options))
        0)
    (usage-error (condition)
      (format *error-output* "dsh-ui: ~A~%~%" condition)
      (usage *error-output*)
      2)
    (error (condition)
      (format *error-output* "dsh-ui: ~A~%" condition)
      1)))
