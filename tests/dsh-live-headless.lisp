;;;; Real Infinity UI task queue, with no window, native library or GPU.
(require :asdf)
(let ((root (uiop:pathname-parent-directory-pathname (uiop:pathname-directory-pathname *load-truename*))))
  (unless (asdf:find-system :cffi nil)
    (let ((setup (merge-pathnames "quicklisp/setup.lisp" (user-homedir-pathname))))
      (when (probe-file setup) (load setup))))
  (dolist (name '("infinity-ui.asd" "dsh-ui-sdk.asd" "dsh-ui-live.asd"))
    (asdf:load-asd (merge-pathnames name root))))
(asdf:load-system :dsh-ui-live)

(defpackage #:dsh-live-test
  (:use #:cl))
(in-package #:dsh-live-test)

(defvar *draft* "preserved draft")
(defvar *status-broken* nil)
(defun render-probe () "A replaceable renderer stand-in." "before")

(defun state ()
  (assert (iui::on-ui-thread-p))
  (when *status-broken* (error "broken state provider"))
  (dsh-ui/json:object "draft" *draft* "render" (render-probe) "on_ui_thread" t))

(destructuring-bind (mode path) (uiop:command-line-arguments)
  (flet ((start () (dsh-ui-live:start-server :enabled t :app-id "dsh-ui-test" :socket path
                                             :package :dsh-live-test :state-provider #'state))
         (marked (name) (probe-file (concatenate 'string path name))))
    (cond
      ((equal mode "disabled")
       (assert (not (dsh-ui-live:start-server :app-id "dsh-ui-test" :socket path)))
       (assert (not (probe-file path)))
       (format t "DISABLED~%"))
      ((equal mode "check")
       (dsh-ui-live:stop-server
        (handler-case (start)
          (dsh-ui-live::live-error (c)
            (format t "~A~%" (dsh-ui-live::error-code c))
            (uiop:quit 1))))
       (format t "STARTED~%"))
      (t
       (let ((iui::*ui-thread* sb-thread:*current-thread*)
             (server nil) (restarted nil))
         (unwind-protect
              (progn
                (setf server (start))
                (with-open-file (ack (concatenate 'string path ".ready") :direction :output)
                  (write-line "READY" ack))
                (loop until (marked ".stop") do
                  (when (and (not restarted) (marked ".restart"))
                    (dsh-ui-live:stop-server server)
                    (setf server (start) restarted t)
                    (with-open-file (ack (concatenate 'string path ".restarted") :direction :output)
                      (write-line "RESTARTED" ack)))
                  (unless (marked ".pause") (iui::drain-ui-queue))
                  (sleep 0.005)))
           (dsh-ui-live:stop-server server)))))))
