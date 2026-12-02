(asdf:defsystem "dsh-ui-sdk"
  :description "SBCL stdio JSON-RPC client for DeepSeek Harness SDK"
  :depends-on ("dsh-ui-sdk/json")
  :components ((:file "app/sdk"))
  :in-order-to ((test-op (test-op "dsh-ui-sdk/tests"))))

(asdf:defsystem "dsh-ui-sdk/json"
  :description "Dependency-free JSON value codec shared by dsh-ui transports"
  :components ((:file "app/json")))

(asdf:defsystem "dsh-ui-sdk/tests"
  :description "Headless SDK transport tests with a deterministic fake subprocess"
  :depends-on ("dsh-ui-sdk")
  :components ((:file "tests/dsh-sdk-test"))
  :perform (test-op (operation component)
             (declare (ignore operation component))
             (uiop:symbol-call '#:dsh-ui/sdk-tests '#:run-tests)))
