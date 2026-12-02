(asdf:defsystem #:dsh-ui
  :description "Native DeepSeek Harness chat UI on SBCL and infinity-ui/SDL3"
  :version "0.1.0"
  :depends-on (#:infinity-ui #:dsh-ui-sdk #:dsh-ui-live)
  :pathname "app"
  :serial t
  :components ((:file "package")
               (:file "chat")
               (:file "main")
               (:file "view")))
