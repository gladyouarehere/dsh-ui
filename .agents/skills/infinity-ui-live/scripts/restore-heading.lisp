(in-package #:dsh-ui)
(when (boundp '*live-demo-original-heading*)
  (setf *heading* *live-demo-original-heading*)
  (makunbound '*live-demo-original-heading*))
*heading*
