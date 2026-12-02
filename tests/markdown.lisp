;;;; Markdown CFFI check. Run with: sbcl --script tests/markdown.lisp
;;;; Requires the ASDF system to include lisp/markdown.lisp after lisp/ffi.lisp.

(require :asdf)
(asdf:load-asd (truename (merge-pathnames "../infinity-ui.asd" *load-truename*)))
(asdf:load-system :infinity-ui)

(let ((md (iui:ns-markdown-create)))
  (unwind-protect
       (progn
         (cffi:with-foreign-string ((ptr len) "# Heading

- **bold** &amp; [link](https://example.com)

| a | b |
| - | - |
| 1 | 2 |
" :encoding :utf-8)
           (iui:checked (iui:ns-markdown-set md ptr (1- len) 480.0f0 16.0f0)))
         (assert (> (iui:ns-markdown-height md) 0.0f0))
         (assert (> (iui:ns-markdown-run-count md) 4))
         (iui:ns-markdown-reset md))
    (iui:ns-markdown-destroy md)))

(format t "PASS: Markdown CFFI bindings~%")
