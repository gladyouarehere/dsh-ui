(in-package #:infinity-ui)

;;; Live-coding runtime for SBCL (SLIME/SLY/REPL/agent workflows):
;;; - Masks floating-point traps around Vulkan/SDL_gpu calls on SBCL.
;;; - Provides a thread-safe UI-thread task queue backed by ns_app_wake.
;;; - Provides with-frame and run-live-loop with ns_frame_abort recovery
;;;   so a mid-frame Lisp error never wedges or kills the running window.

(defmacro with-float-traps-masked (&body body)
  "Mask FP exceptions that Vulkan/Mesa/C code may trigger on SBCL x86-64."
  #+sbcl `(sb-int:with-float-traps-masked (:invalid :divide-by-zero :overflow)
            ,@body)
  #-sbcl `(progn ,@body))

(defmacro with-frame ((app frame-var &optional submitted-var) &body body)
  "Begin a frame, run BODY, and end it; on non-local exit abort cleanly."
  (let ((completed (gensym "COMPLETED"))
        (sub (or submitted-var (gensym "SUBMITTED")))
        (app-sym (gensym "APP")))
    `(let ((,app-sym ,app)
           (,completed nil))
       (cffi:with-foreign-objects ((,frame-var '(:struct ns-frame))
                                   (,sub :uint64))
         (checked (ns-frame-begin ,app-sym ,frame-var) ,app-sym)
         (unwind-protect
              (multiple-value-prog1 (progn ,@body)
                (checked (ns-frame-end ,app-sym ,sub) ,app-sym)
                (setf ,completed t))
           (unless ,completed
             (ns-frame-abort ,app-sym)))))))

(defun set-window-title (app title)
  "Update the window title live."
  (cffi:with-foreign-string ((ptr len) title :encoding :utf-8)
    (checked (ns-window-set-title app ptr (1- len)) app)))

(defun set-theme-color (token r g b &optional (a 255))
  "Override a canonical theme token live (sRGB bytes)."
  (cffi:with-foreign-object (col '(:struct ns-color))
    (setf (cffi:foreign-slot-value col '(:struct ns-color) :r) r
          (cffi:foreign-slot-value col '(:struct ns-color) :g) g
          (cffi:foreign-slot-value col '(:struct ns-color) :b) b
          (cffi:foreign-slot-value col '(:struct ns-color) :a) a)
    (checked (ns-theme-set-color token col))))

(defvar *live-app* nil
  "Active ns_app pointer while RUN-LIVE-LOOP is running.")
(defvar *live-running* nil
  "Non-NIL while RUN-LIVE-LOOP should continue running.")
(defvar *ui-thread* nil
  "Thread currently driving RUN-LIVE-LOOP.")
(defvar *ui-queue* nil
  "Pending thunks queued for execution on the UI main thread.")
(defvar *ui-queue-lock*
  #+sbcl (sb-thread:make-mutex :name "infinity-ui-queue")
  #-sbcl nil)

(defmacro with-ui-queue-lock (&body body)
  #+sbcl `(sb-thread:with-mutex (*ui-queue-lock*) ,@body)
  #-sbcl `(progn ,@body))

(defun wake-ui (&optional (app *live-app*))
  "Thread-safe: wake an idle infinity-ui window and mark the next frame dirty."
  (when (and app (not (cffi:null-pointer-p app)))
    (checked (ns-app-wake app) app))
  t)

(defun on-ui-thread-p ()
  #+sbcl (and *ui-thread* (eq sb-thread:*current-thread* *ui-thread*))
  #-sbcl t)

(defun call-on-ui-thread (thunk &key (wait nil) (app *live-app*))
  "Run THUNK on the UI main thread between frames and wake the window immediately.
If already on the UI thread, calls THUNK directly. With :WAIT T, blocks until
THUNK finishes and returns its values (or re-signals any error)."
  (if (on-ui-thread-p)
      (funcall thunk)
      (let* ((sem (when wait
                    #+sbcl (sb-thread:make-semaphore :name "infinity-ui-wait")
                    #-sbcl nil))
             (result (when wait (list nil nil)))
             (entry (list thunk sem result)))
        (with-ui-queue-lock
          (push entry *ui-queue*))
        (wake-ui app)
        (when wait
          #+sbcl (sb-thread:wait-on-semaphore sem)
          (if (second result)
              (error (second result))
              (values-list (first result)))))))

(defun drain-ui-queue ()
  "Run all queued UI-thread thunks in FIFO order. Returns T if any ran."
  (let ((items (with-ui-queue-lock
                 (prog1 (nreverse *ui-queue*)
                   (setf *ui-queue* nil)))))
    (when items
      (dolist (entry items)
        (destructuring-bind (thunk sem result) entry
          (if sem
              (unwind-protect
                   (handler-case
                       (setf (first result) (multiple-value-list (funcall thunk)))
                     (error (c)
                       (setf (second result) c)))
                #+sbcl (sb-thread:signal-semaphore sem))
              (handler-case (funcall thunk)
                (error (c)
                  (format *error-output* "~&[infinity-ui] UI-queue error: ~A~%" c))))))
      t)))

(defun stop-live-loop ()
  "Signal RUN-LIVE-LOOP to exit cleanly and wake the window."
  (setf *live-running* nil)
  (wake-ui))

(defun default-live-error-handler (condition)
  (format *error-output* "~&[infinity-ui] Frame error (aborted frame, waiting for fix): ~A~%" condition)
  (finish-output *error-output*)
  (let ((r (find-restart 'skip-frame condition)))
    (when r (invoke-restart r))))

(defun run-live-loop (app on-frame &key (on-error #'default-live-error-handler) (frames 0))
  "Drive APP in a live-coding-safe frame loop on the calling (main) thread.
Pass a symbol for ON-FRAME (e.g. 'render-frame) so re-evaluating (defun render-frame ...)
takes effect on the very next frame without restarting.
ON-ERROR defaults to logging the condition and invoking the SKIP-FRAME restart
(which calls ns_frame_abort); pass :ON-ERROR NIL to enter the SLIME/SLY debugger
with SKIP-FRAME available. FRAMES > 0 stops after that many presented frames."
  (with-float-traps-masked
    (let ((*live-app* app)
          (*live-running* t)
          (*ui-thread* #+sbcl sb-thread:*current-thread* #-sbcl t)
          (presented 0))
      (cffi:with-foreign-objects ((frame '(:struct ns-frame))
                                  (submitted :uint64))
        (loop while (and *live-running* (or (zerop frames) (< presented frames))) do
          (drain-ui-queue)
          (let ((in-frame nil))
            (restart-case
                (handler-bind
                    ((error (lambda (c)
                              (when on-error (funcall on-error c)))))
                  (checked (ns-frame-begin app frame) app)
                  (setf in-frame t)
                  (funcall on-frame app frame)
                  (checked (ns-frame-end app submitted) app)
                  (setf in-frame nil)
                  (when (> (cffi:mem-ref submitted :uint64) 0)
                    (incf presented)))
              (skip-frame ()
                :report "Abort this frame and continue the live loop."
                (when in-frame
                  (ns-frame-abort app)
                  (setf in-frame nil)))))
          (when (drain-ui-queue)
            (wake-ui app)))))))
