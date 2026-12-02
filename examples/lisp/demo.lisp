;;;; Example SBCL application using infinity-ui as a submodule.
;;;; Run from any directory: sbcl --script /path/to/infinity-ui/examples/lisp/demo.lisp
;;;; Runs a fixed 600-frame batch so the script exits on its own.

(require :asdf)
(unless (asdf:find-system :cffi nil)
  (let ((setup (merge-pathnames "quicklisp/setup.lisp" (user-homedir-pathname))))
    (when (probe-file setup) (load setup))))
(let ((root (uiop:pathname-directory-pathname
             (or *load-truename* *default-pathname-defaults*))))
  (asdf:load-asd (truename (merge-pathnames "../../infinity-ui.asd" root))))
(asdf:load-system :infinity-ui)

(iui:with-app (app :title "infinity-ui Lisp Demo" :width 960 :height 600 :frames 600)
  (cffi:with-foreign-objects ((frame '(:struct iui:ns-frame))
                              (submitted :uint64)
                              (ta '(:struct iui:ns-textarea))
                              (rect '(:struct iui:ns-rect)))
    (iui:ns-textarea-init ta)
    (cffi:with-foreign-string ((p l) "Welcome to infinity-ui from SBCL!
Type here, press Escape to quit."
                               :encoding :utf-8)
      (iui:checked (iui:ns-textarea-set ta p (1- l)) app))
    (let ((frames 0))
      (loop named main do
        (when (>= frames 600) (return-from main))
        (iui:checked (iui:ns-frame-begin app frame) app)
        (let* ((w (cffi:foreign-slot-value frame '(:struct iui:ns-frame) :width))
               (lw (cffi:foreign-slot-value frame '(:struct iui:ns-frame) :logical-width))
               (lh (cffi:foreign-slot-value frame '(:struct iui:ns-frame) :logical-height))
               (scale (if (> lw 0) (/ (float w 1.0f0) (float lw 1.0f0)) 1.0f0))
               (now (cffi:foreign-slot-value frame '(:struct iui:ns-frame) :now-ns))
               (events (cffi:foreign-slot-value frame '(:struct iui:ns-frame) :events))
               (count (cffi:foreign-slot-value frame '(:struct iui:ns-frame) :event-count)))
          (setf (cffi:foreign-slot-value rect '(:struct iui:ns-rect) :x) 24.0f0
                (cffi:foreign-slot-value rect '(:struct iui:ns-rect) :y) 24.0f0
                (cffi:foreign-slot-value rect '(:struct iui:ns-rect) :w) (max 100.0f0 (- lw 48.0f0))
                (cffi:foreign-slot-value rect '(:struct iui:ns-rect) :h) (max 100.0f0 (- lh 48.0f0)))
          (dotimes (i count)
            (let* ((ev (cffi:mem-aptr events '(:struct iui:ns-event) i))
                   (ty (cffi:foreign-slot-value ev '(:struct iui:ns-event) :type)))
              (when (= ty iui:+quit+) (return-from main))
              (when (= (iui:ns-textarea-event app ta rect 16.0f0 ev) iui:+textarea-cancelled+)
                (return-from main))))
          (iui:checked (iui:ns-textarea-draw app ta rect 16.0f0 scale 1 now) app)
          (iui:checked (iui:ns-frame-end app submitted) app)
          (incf frames))))))
