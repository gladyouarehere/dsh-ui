(in-package #:infinity-ui)

(define-condition stack-error (error)
  ((message :initarg :message :reader stack-error-message))
  (:report (lambda (c stream)
             (format stream "infinity-ui error: ~A" (stack-error-message c)))))

(defvar *library-loaded* nil)

(defun default-library-path ()
  (or (uiop:getenv "INFINITY_UI_LIBRARY")
      (namestring
       (merge-pathnames "build/libinfinityui.so"
                        (asdf:system-source-directory :infinity-ui)))))

(defun load-library (&optional path)
  "Load libinfinityui.so at runtime (never at compile time) and verify ABI."
  (let ((lib (or path (default-library-path))))
    (cffi:load-foreign-library lib)
    (let ((ver (ns-api-version)))
      (unless (= ver +api-version+)
        (error 'stack-error
               :message (format nil "ABI mismatch: expected ~D, got ~D" +api-version+ ver))))
    (setf *library-loaded* lib)))

(defun ensure-library (&optional path)
  (unless *library-loaded*
    (load-library path)))

(defmacro checked (call &optional (app '(cffi:null-pointer)))
  `(unless (= ,call +ok+)
     (error 'stack-error :message (or (ns-last-error ,app) "unknown error"))))

(defun theme-color (token)
  "Return (values r g b a) for a canonical theme token."
  (cffi:with-foreign-object (c '(:struct ns-color))
    (checked (ns-theme-color token c))
    (values (cffi:foreign-slot-value c '(:struct ns-color) :r)
            (cffi:foreign-slot-value c '(:struct ns-color) :g)
            (cffi:foreign-slot-value c '(:struct ns-color) :b)
            (cffi:foreign-slot-value c '(:struct ns-color) :a))))

(defun draw-quad (app x y w h r g b &optional (a 255))
  (cffi:with-foreign-objects ((rect '(:struct ns-rect))
                              (col '(:struct ns-color)))
    (setf (cffi:foreign-slot-value rect '(:struct ns-rect) :x) (float x 1.0f0)
          (cffi:foreign-slot-value rect '(:struct ns-rect) :y) (float y 1.0f0)
          (cffi:foreign-slot-value rect '(:struct ns-rect) :w) (float w 1.0f0)
          (cffi:foreign-slot-value rect '(:struct ns-rect) :h) (float h 1.0f0)
          (cffi:foreign-slot-value col '(:struct ns-color) :r) r
          (cffi:foreign-slot-value col '(:struct ns-color) :g) g
          (cffi:foreign-slot-value col '(:struct ns-color) :b) b
          (cffi:foreign-slot-value col '(:struct ns-color) :a) a)
    (checked (ns-quad app rect col) app)))

(defun draw-text (app x baseline-y text font-px r g b &optional (a 255))
  (cffi:with-foreign-string ((ptr len) text :encoding :utf-8)
    (cffi:with-foreign-object (col '(:struct ns-color))
      (setf (cffi:foreign-slot-value col '(:struct ns-color) :r) r
            (cffi:foreign-slot-value col '(:struct ns-color) :g) g
            (cffi:foreign-slot-value col '(:struct ns-color) :b) b
            (cffi:foreign-slot-value col '(:struct ns-color) :a) a)
      (checked (ns-text-run app (float x 1.0f0) (float baseline-y 1.0f0)
                            ptr (1- len) (float font-px 1.0f0) col)
               app))))

(defun measure-text (app text font-px)
  (cffi:with-foreign-string ((ptr len) text :encoding :utf-8)
    (cffi:with-foreign-object (w :float)
      (checked (ns-text-measure app ptr (1- len) (float font-px 1.0f0) w) app)
      (cffi:mem-ref w :float))))

(defmacro with-app ((app-var &key (title "infinity-ui") (width 1280) (height 800) (frames 0)) &body body)
  (let ((opts (gensym "OPTS"))
        (tptr (gensym "TPTR"))
        (tlen (gensym "TLEN")))
    `(progn
       (ensure-library)
       (cffi:with-foreign-object (,opts '(:struct ns-app-options))
         (ns-app-options-init ,opts)
         (setf (cffi:foreign-slot-value ,opts '(:struct ns-app-options) :width) ,width
               (cffi:foreign-slot-value ,opts '(:struct ns-app-options) :height) ,height
               (cffi:foreign-slot-value ,opts '(:struct ns-app-options) :frames) ,frames)
         (cffi:with-foreign-string ((,tptr ,tlen) ,title :encoding :utf-8)
           (let ((ts (cffi:foreign-slot-pointer ,opts '(:struct ns-app-options) :title)))
             (setf (cffi:foreign-slot-value ts '(:struct ns-string) :data) ,tptr
                   (cffi:foreign-slot-value ts '(:struct ns-string) :len) (1- ,tlen)))
           (let ((,app-var (ns-app-create ,opts)))
             (when (cffi:null-pointer-p ,app-var)
               (error 'stack-error :message (or (ns-last-error (cffi:null-pointer)) "create failed")))
             (unwind-protect (progn ,@body)
               (ns-app-destroy ,app-var))))))))
