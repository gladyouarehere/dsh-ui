(in-package #:dsh-ui)
(defvar *live-demo-original-heading* *heading*)
(setf *heading* (concatenate 'string *live-demo-original-heading* " · Live"))
