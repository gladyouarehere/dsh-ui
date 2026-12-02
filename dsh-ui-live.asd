(asdf:defsystem "dsh-ui-live"
  :description "Opt-in SBCL live development over a private Linux Unix socket"
  :depends-on ("infinity-ui" "dsh-ui-sdk/json" "sb-bsd-sockets" "sb-posix" "sb-introspect")
  :components ((:file "app/live")))
