(in-package #:infinity-ui)

;;; CFFI bindings for include/markdown.h. Load after ffi.lisp and helpers.lisp.
;;; Exports are added to #:infinity-ui here so this file owns its public names.

(defconstant +markdown-max-source+ (* 4 1024 1024))
(defconstant +markdown-bold+ 1)
(defconstant +markdown-italic+ 2)
(defconstant +markdown-link+ 4)
(defconstant +markdown-code+ 8)
(defconstant +markdown-strike+ 16)
(defconstant +markdown-heading+ 32)
(defconstant +markdown-quote+ 64)

(defns ("ns_markdown_create" ns-markdown-create) :pointer)
(defns ("ns_markdown_destroy" ns-markdown-destroy) :void (markdown :pointer))
(defns ("ns_markdown_set" ns-markdown-set) :int
  (markdown :pointer) (utf8 :pointer) (len :size) (width :float) (font-px :float))
(defns ("ns_markdown_height" ns-markdown-height) :float (markdown :pointer))
(defns ("ns_markdown_run_count" ns-markdown-run-count) :size (markdown :pointer))
(defns ("ns_markdown_event" ns-markdown-event) :uint32
  (markdown :pointer) (rect :pointer) (event :pointer))
(defns ("ns_markdown_reset" ns-markdown-reset) :void (markdown :pointer))
(defns ("ns_markdown_draw" ns-markdown-draw) :int
  (app :pointer) (markdown :pointer) (rect :pointer) (scale :float) (now-ns :uint64))
