(defpackage #:dsh-ui
  (:use #:cl)
  (:export #:main #:start #:stop #:render-frame
           #:*desktop-state* #:desktop-state-chat #:desktop-draft-text #:submit-draft
           #:*heading* #:draw-header))

(in-package #:dsh-ui)

(defstruct (desktop-state (:constructor make-desktop-state (chat draft answer)))
  chat
  ;; The native widgets are owned by START and survive redefining RENDER-FRAME.
  draft
  answer
  backend
  (revision 0)
  (request-key nil)
  (history-top 0)
  (history-follow-p t)
  (request-top 0)
  (choice-index nil)
  (choice-top 0)
  (editor-focused-p t)
  (window-focused-p t)
  pressed-target
  layout
  (wrapped-history #())
  (history-columns 0)
  (history-revision -1)
  history-source
  history-tail
  (wrapped-request #())
  (request-columns 0)
  request-source)

(defvar *desktop-state* nil
  "The current desktop state, bound on the SDL main thread for the live loop.")

(defvar *heading* "DeepSeek Harness UI"
  "Header text drawn by DRAW-HEADER; changing it does not recreate the window.")
