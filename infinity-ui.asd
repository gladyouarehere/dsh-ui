(asdf:defsystem #:infinity-ui
  :description "C17/SDL_gpu graphical stack with SBCL/CFFI bindings"
  :version "0.7.0"
  :depends-on (#:cffi)
  :pathname "lisp"
  :serial t
  :components ((:file "package")
               (:file "ffi")
               (:file "helpers")
               (:file "mesh")
               (:file "markdown")
               (:file "color")
               (:file "live")))
