;;;; Live-coding SBCL example for infinity-ui (ABI 7).
;;;; Run bounded: sbcl --script examples/lisp/live-demo.lisp --frames 30
;;;; Or load interactively from SLIME/SLY and re-evaluate RENDER-FRAME live!

(require :asdf)
(unless (asdf:find-system :cffi nil)
  (let ((setup (merge-pathnames "quicklisp/setup.lisp" (user-homedir-pathname))))
    (when (probe-file setup) (load setup))))
(let ((root (uiop:pathname-directory-pathname
             (or *load-truename* *default-pathname-defaults*))))
  (asdf:load-asd (truename (merge-pathnames "../../infinity-ui.asd" root))))
(asdf:load-system :infinity-ui)

(defvar *banner* "infinity-ui Live Lisp — redefine RENDER-FRAME and call (iui:wake-ui)!")
(defvar *accent* '(143 180 246))

(defun render-frame (app frame)
  (let* ((w (cffi:foreign-slot-value frame '(:struct iui:ns-frame) :width))
         (h (cffi:foreign-slot-value frame '(:struct iui:ns-frame) :height))
         (events (cffi:foreign-slot-value frame '(:struct iui:ns-frame) :events))
         (count (cffi:foreign-slot-value frame '(:struct iui:ns-frame) :event-count)))
    (dotimes (i count)
      (let* ((ev (cffi:mem-aptr events '(:struct iui:ns-event) i))
             (ty (cffi:foreign-slot-value ev '(:struct iui:ns-event) :type)))
        (when (= ty iui:+quit+)
          (iui:stop-live-loop))))
    (destructuring-bind (r g b) *accent*
      (iui:draw-quad app 32.0f0 32.0f0 (max 64.0f0 (- w 64.0f0)) 6.0f0 r g b))
    (iui:draw-text app 32.0f0 96.0f0 *banner* 24.0f0 232 232 236)
    (iui:draw-text app 32.0f0 (max 140.0f0 (- h 40.0f0))
                   "Idle-skipping is active; background edits wake via ns_app_wake."
                   16.0f0 135 148 166)))

(defun parse-frames-arg (argv)
  (let ((pos (position "--frames" argv :test #'string=)))
    (if (and pos (< (1+ pos) (length argv)))
        (parse-integer (nth (1+ pos) argv))
        0)))

(let ((frames (parse-frames-arg (uiop:command-line-arguments))))
  (iui:with-app (app :title "infinity-ui Live Demo" :width 960 :height 400 :frames frames)
    (iui:run-live-loop app 'render-frame :frames frames)))
