(in-package #:dsh-ui)

(defconstant +history-font+ 15.0f0)
(defconstant +history-row+ 21.0f0)
(defconstant +request-row+ 18.0f0)
(defconstant +choice-row+ 39.0f0)
(defconstant +left-button+ 1)
;; ns_event keys/modifiers are SDL3 codes; use the library's action codes where possible.
(defconstant +key-tab+ #x09)
(defconstant +key-return+ #x0d)
(defconstant +key-kp-enter+ #x40000058)
(defconstant +key-up+ #x40000052)
(defconstant +key-down+ #x40000051)
(defconstant +key-page-up+ #x4000004b)
(defconstant +key-page-down+ #x4000004e)
(defconstant +mod-shift+ #x0003)
(defconstant +mod-alt+ #x0300)

(defstruct box
  (x 0.0f0 :type single-float) (y 0.0f0 :type single-float)
  (w 0.0f0 :type single-float) (h 0.0f0 :type single-float))

(defstruct view-layout
  (history (make-box)) (editor (make-box)) (send (make-box))
  (request (make-box)) (prompt (make-box)) (options (make-box))
  (x 0.0f0 :type single-float) (width 0.0f0 :type single-float)
  (history-rows 0) (prompt-rows 0) (choice-rows 0)
  ready-p)

(defparameter +canvas+ '(15 20 29))
(defparameter +panel+ '(20 27 38))
(defparameter +edge+ '(48 62 82))
(defparameter +paper+ '(235 242 252))
(defparameter +muted+ '(155 173 198))
(defparameter +accent+ '(134 180 250))
(defparameter +green+ '(113 217 171))
(defparameter +amber+ '(244 191 116))
(defparameter +red+ '(251 147 146))
(defparameter +ink+ '(20 34 57))
(defparameter +button+ '(34 47 67))

(defvar *paint-app*)
(defvar *paint-scale*)
(defvar *paint-bytes*)

(defun position-box (box x y width height)
  (setf (box-x box) x (box-y box) y (box-w box) width (box-h box) height)
  box)

(defun in-box-p (box x y)
  (and (<= (box-x box) x) (< x (+ (box-x box) (box-w box)))
       (<= (box-y box) y) (< y (+ (box-y box) (box-h box)))))

(defun fill-rect (x y w h color)
  (when (and (plusp w) (plusp h))
    (destructuring-bind (r g b) color
      (let ((s *paint-scale*))
        (iui:draw-quad *paint-app* (* s x) (* s y) (* s w) (* s h) r g b)))))

(defun fill-box (box color)
  (fill-rect (box-x box) (box-y box) (box-w box) (box-h box) color))

(defun paint-panel (box color edge)
  (fill-box box edge)
  (fill-rect (+ (box-x box) 1) (+ (box-y box) 1)
             (- (box-w box) 2) (- (box-h box) 2) color))

(defun utf8-size (string end)
  (loop for index below end for code = (char-code (char string index))
        sum (cond ((< code #x80) 1) ((< code #x800) 2) ((< code #x10000) 3) (t 4))))

(defun paint-text (text x y font color &optional (end (length text)))
  (when (plusp end)
    ;; Reuse frame-local CFFI storage instead of malloc/free for every displayed line.
    (let ((end (min end 1023)) (s *paint-scale*))
      (cffi:lisp-string-to-foreign text *paint-bytes* 4096 :end end :encoding :utf-8)
      (cffi:with-foreign-object (rgba '(:struct iui:ns-color))
        (destructuring-bind (r g b) color
          (setf (cffi:foreign-slot-value rgba '(:struct iui:ns-color) :r) r
                (cffi:foreign-slot-value rgba '(:struct iui:ns-color) :g) g
                (cffi:foreign-slot-value rgba '(:struct iui:ns-color) :b) b
                (cffi:foreign-slot-value rgba '(:struct iui:ns-color) :a) 255))
        (iui:checked (iui:ns-text-run *paint-app* (* s x) (* s y) *paint-bytes*
                                      (utf8-size text end) (* s font) rgba)
                     *paint-app*)))))

(defun text-cells (width font)
  ;; infinity-ui embeds JetBrains Mono (advance 0.6 em); leave an extra pixel per eleven cells.
  (max 1 (floor (max 0.0f0 width) (* 0.61f0 font))))

(defun paint-label (text x y font color width)
  (when (plusp width)
    (let* ((limit (text-cells width font))
           (stop (position-if (lambda (c) (or (char= c #\Newline) (char= c #\Return))) text))
           (length (or stop (length text))))
      (cond ((and (not stop) (<= length limit)) (paint-text text x y font color))
            (t (let ((visible (min length (max 0 (- limit 1)))))
                 (paint-text text x y font color visible)
                 (paint-text "…" (+ x (* visible 0.6f0 font)) y font color)))))))

(defun draw-header (x width)
  "Draw the desktop header in logical coordinates, in RENDER-FRAME's paint context."
  (fill-rect x 21.0f0 38.0f0 38.0f0 +button+)
  (fill-rect (+ x 9) 31.0f0 20.0f0 3.0f0 +accent+)
  (fill-rect (+ x 9) 39.0f0 15.0f0 3.0f0 +accent+)
  (fill-rect (+ x 9) 47.0f0 10.0f0 3.0f0 +accent+)
  (paint-text "NATIVE WORKSPACE" (+ x 51) 31.0f0 10.0f0 +accent+)
  (paint-label *heading* (+ x 51) 55.0f0 22.0f0 +paper+ (- width 51))
  (fill-rect x 73.0f0 width 1.0f0 +edge+))

(defun expand-tabs (line)
  (if (find #\Tab line)
      (with-output-to-string (out)
        (loop with column = 0 for char across line do
          (if (char= char #\Tab)
              (let ((spaces (- 4 (mod column 4))))
                (loop repeat spaces do (write-char #\Space out))
                (incf column spaces))
              (progn (write-char char out) (incf column)))))
      line))

(defun wrap-text (text columns emit)
  "Pass wrapped, Unicode-safe lines to EMIT, including explicit blank lines."
  (loop with start = 0
        for newline = (position #\Newline text :start start)
        for end = (or newline (length text))
        for line = (expand-tabs (subseq text start (if (and (> end start)
                                                           (char= #\Return (char text (1- end))))
                                                      (1- end) end)))
        do (if (zerop (length line))
               (funcall emit "")
               (loop with from = 0 while (< from (length line)) do
                 (let* ((hard (min (+ from columns) (length line)))
                        (soft (when (< hard (length line))
                                (position #\Space line :from-end t
                                          :start (+ from (max 1 (floor columns 3)))
                                          :end (1+ hard)))))
                   (funcall emit (subseq line from (or soft hard)))
                   (setf from (if soft (1+ soft) hard)))))
        while newline do (setf start (1+ newline))))

(defun cached-history (state columns)
  (let* ((chat (desktop-state-chat state))
         (revision (dsh-ui/chat:chat-state-revision chat)))
    (unless (and (= revision (desktop-state-history-revision state))
                 (= columns (desktop-state-history-columns state)))
      (let* ((entries (dsh-ui/chat:chat-state-entries chat))
             (tail (and (= columns (desktop-state-history-columns state))
                        (eq entries (desktop-state-history-source state))
                        (>= revision (desktop-state-history-revision state))
                        (desktop-state-history-tail state)))
             (rows (if tail (desktop-state-wrapped-history state)
                       (make-array 32 :adjustable t :fill-pointer 0))))
        ;; Resize reflows everything; otherwise wrap only the newly appended messages.
        (loop for cell on (if tail (cdr tail) entries) for entry = (car cell) do
          (vector-push-extend (dsh-ui/chat:chat-entry-kind entry) rows)
          (wrap-text (dsh-ui/chat:chat-entry-text entry) columns
                     (lambda (line) (vector-push-extend line rows)))
          (vector-push-extend nil rows)
          (setf tail cell))
        (setf (desktop-state-history-columns state) columns
              (desktop-state-history-revision state) revision
              (desktop-state-history-source state) entries
              (desktop-state-history-tail state) tail
              (desktop-state-wrapped-history state) rows)))
    (desktop-state-wrapped-history state)))

(defun cached-request (state request columns)
  (let ((source (and request (getf request :text))))
    (unless (and (equal source (desktop-state-request-source state))
                 (= columns (desktop-state-request-columns state)))
      (let ((rows (make-array 8 :adjustable t :fill-pointer 0)))
        (when (and source (plusp (length source)))
          (wrap-text source columns (lambda (line) (vector-push-extend line rows))))
        (setf (desktop-state-request-source state) source
              (desktop-state-request-columns state) columns
              (desktop-state-wrapped-request state) rows)))
    (desktop-state-wrapped-request state)))

(defun clamp (value low high)
  (max low (min value high)))

(defun scroll-max (count shown)
  (max 0 (- count shown)))

(defun prepare-view (state layout width height)
  (let* ((request (dsh-ui/chat:chat-state-request (desktop-state-chat state)))
         (key (and request (getf request :id request)))
         (free-p (or (not request) (request-free-text-p request)))
         (choices (length (getf request :choices)))
         (stripe (min 1120.0f0 (- width (if (< width 640) 24.0f0 48.0f0))))
         (x (* 0.5f0 (- width stripe)))
         (bottom (- height 52.0f0)))
    (unless (equal key (desktop-state-request-key state))
      (setf (desktop-state-request-key state) key
            (desktop-state-request-top state) 0
            (desktop-state-choice-top state) 0
            (desktop-state-choice-index state) nil
            (desktop-state-pressed-target state) nil
            (desktop-state-editor-focused-p state) free-p
            (area-text (desktop-state-answer state)) ""))
    (setf (view-layout-ready-p layout)
          (and (>= width 300) (>= height (cond ((not request) 282) (free-p 440) (t 330))))
          (view-layout-x layout) x
          (view-layout-width layout) stripe)
    (when (view-layout-ready-p layout)
      (let* ((editor-h (if free-p (min 100.0f0 (max 56.0f0 (* height 0.136f0))) 0.0f0))
             (editor-y (- bottom editor-h))
             (composer-space (if free-p (+ editor-h 27.0f0) 0.0f0))
             (request-bottom (- bottom composer-space))
             (request-lines (length (cached-request state request (text-cells (- stripe 43) 13.0f0))))
             (prompt-rows (if request (min request-lines (if (> height 575) 4 2)) 0))
             (granted (if request (min choices (cond ((> height 650) 3) ((> height 505) 2) (t 1))) 0))
             (request-h (if request (+ 46.0f0 (* prompt-rows +request-row+) (* granted +choice-row+)) 0.0f0))
             (request-y (- request-bottom request-h))
             (history-h (- (if request request-y request-bottom) 121.0f0))
             (history-rows (min 110 (max 1 (floor (- history-h 16.0f0) +history-row+))))
             (history-lines (length (cached-history state (text-cells (- stripe 54) +history-font+))))
             (last (scroll-max history-lines history-rows)))
        (position-box (view-layout-history layout) x 103.0f0 stripe history-h)
        (position-box (view-layout-editor layout) x editor-y (- stripe 117.0f0) editor-h)
        (position-box (view-layout-send layout) (+ x stripe -104.0f0) editor-y 104.0f0
                      (if free-p 34.0f0 0.0f0))
        (position-box (view-layout-request layout) x request-y stripe request-h)
        (position-box (view-layout-prompt layout) (+ x 15) (+ request-y 36) (- stripe 30)
                      (* +request-row+ prompt-rows))
        (position-box (view-layout-options layout) (+ x 15) (+ request-y 36 (* +request-row+ prompt-rows))
                      (- stripe 31) (* granted +choice-row+))
        (setf (view-layout-history-rows layout) history-rows
              (view-layout-prompt-rows layout) prompt-rows
              (view-layout-choice-rows layout) granted
              (desktop-state-history-top state) (if (desktop-state-history-follow-p state)
                                                     last (min (desktop-state-history-top state) last))
              (desktop-state-request-top state) (min (desktop-state-request-top state)
                                                      (scroll-max request-lines prompt-rows))
              (desktop-state-choice-top state) (min (desktop-state-choice-top state)
                                                     (scroll-max choices granted)))
        (when (and (desktop-state-choice-index state) (>= (desktop-state-choice-index state) choices))
          (setf (desktop-state-choice-index state) nil))))
    request))

(defun entry-name (kind)
  (case kind (:user "YOU") (:assistant "ASSISTANT") (:tool "TOOL")
        (:error "ERROR") (otherwise "SESSION")))

(defun entry-color (kind)
  (case kind (:user +accent+) (:assistant +green+) (:tool +amber+)
        (:error +red+) (otherwise +muted+)))

(defun draw-scrollbar (x y height position count rows)
  (when (> count rows)
    (let* ((thumb (min height (max 9.0f0 (* height (/ (float rows 1.0f0) count)))))
           (top (+ y (* (- height thumb) (/ (float position 1.0f0) (- count rows))))))
      (fill-rect x y 4.0f0 height +edge+)
      (fill-rect x top 4.0f0 thumb +accent+))))

(defun draw-history (state layout)
  (let* ((box (view-layout-history layout))
         (x (box-x box)) (y (box-y box)) (width (box-w box)) (height (box-h box))
         (rows (desktop-state-wrapped-history state))
         (top (desktop-state-history-top state))
         (shown (view-layout-history-rows layout)))
    (paint-text "CONVERSATION" x 94.0f0 11.0f0 +muted+)
    (when (> width 420)
      (paint-text (if (desktop-state-history-follow-p state) "LIVE EDGE" "SCROLLED ")
                  (+ x width -69) 94.0f0 11.0f0 +muted+))
    (paint-panel box +panel+ +edge+)
    (if (zerop (length rows))
        (let ((mid (+ y (* 0.48f0 height))))
          (paint-label "Start a conversation" (+ x 22) mid 19.0f0 +paper+ (- width 44))
          (when (> height 88)
            (paint-label "Write below, or enter /resume ID to open a session."
                         (+ x 22) (+ mid 26) 13.0f0 +muted+ (- width 44))))
        (progn
          (loop for index from top below (min (length rows) (+ top shown))
                for baseline from (+ y 23) by +history-row+
                for line = (aref rows index) do
            (cond ((stringp line) (paint-text line (+ x 19) baseline +history-font+ +paper+))
                  (line (fill-rect (+ x 11) (- baseline 9) 3.0f0 11.0f0 (entry-color line))
                        (paint-text (entry-name line) (+ x 19) baseline 11.0f0 (entry-color line)))))
          (draw-scrollbar (+ x width -11) (+ y 9) (- height 18) top (length rows) shown)))))

(defun choices-selected-p (state)
  (not (desktop-state-editor-focused-p state)))

(defun draw-request (state layout request)
  (when request
    (let* ((panel (view-layout-request layout))
           (prompt (view-layout-prompt layout))
           (options (view-layout-options layout))
           (rows (desktop-state-wrapped-request state))
           (prompt-top (desktop-state-request-top state))
           (lines (view-layout-prompt-rows layout))
           (choice-top (desktop-state-choice-top state))
           (choice-rows (view-layout-choice-rows layout))
           (choices (getf request :choices))
           (kind (if (eq (getf request :kind) :approval) "APPROVAL" "QUESTION"))
           (title (or (getf request :title) "")))
      (paint-panel panel +panel+ +edge+)
      (fill-rect (box-x panel) (box-y panel) 3.0f0 (box-h panel) +amber+)
      (paint-text kind (+ (box-x panel) 15) (+ (box-y panel) 23) 11.0f0 +amber+)
      (paint-label title (+ (box-x panel) 83) (+ (box-y panel) 23) 14.0f0 +paper+
                   (- (box-w panel) (if (and choices (> (box-w panel) 610)) 260 98)))
      (when (and choices (> (box-w panel) 610))
        (paint-text (if (request-free-text-p request) "ALT+↑/↓ · ENTER" "↑/↓ · ENTER")
                    (+ (box-x panel) (box-w panel) -143) (+ (box-y panel) 23) 11.0f0 +muted+))
      (loop for index from prompt-top below (min (length rows) (+ prompt-top lines))
            for baseline from (+ (box-y prompt) 12) by +request-row+
            do (paint-text (aref rows index) (box-x prompt) baseline 13.0f0 +paper+))
      (draw-scrollbar (+ (box-x prompt) (box-w prompt) -3) (box-y prompt) (box-h prompt)
                      prompt-top (length rows) lines)
      (loop for choice in (nthcdr choice-top choices)
            for slot below choice-rows for index from choice-top
            for y from (box-y options) by +choice-row+
            for selected = (and (eql index (desktop-state-choice-index state)) (choices-selected-p state))
            for description = (getf choice :description)
            for x = (box-x options) for width = (- (box-w options) 10) do
        (fill-rect x y width 33.0f0 (if selected +accent+ +button+))
        (let ((color (if selected +ink+ +paper+))
              (baseline (+ y (if (and description (plusp (length description))) 13.0f0 21.0f0))))
          (when (< index 9)
            (paint-text (aref #("1" "2" "3" "4" "5" "6" "7" "8" "9") index)
                        (+ x 8) baseline 12.0f0 color))
          (paint-label (getf choice :label) (+ x 27) baseline 13.0f0 color (- width 39))
          (when description
            (paint-label description (+ x 27) (+ y 27) 10.0f0 (if selected +ink+ +muted+) (- width 39)))))
      (draw-scrollbar (+ (box-x options) (box-w options) -3) (box-y options) (box-h options)
                      choice-top (length choices) choice-rows))))

(defun active-area (state request)
  (cond ((not request) (desktop-state-draft state))
        ((request-free-text-p request) (desktop-state-answer state))))

(defun store-rect (rect box)
  (setf (cffi:foreign-slot-value rect '(:struct iui:ns-rect) :x) (box-x box)
        (cffi:foreign-slot-value rect '(:struct iui:ns-rect) :y) (box-y box)
        (cffi:foreign-slot-value rect '(:struct iui:ns-rect) :w) (box-w box)
        (cffi:foreign-slot-value rect '(:struct iui:ns-rect) :h) (box-h box))
  rect)

(defun send-enabled-p (state request)
  (if request (request-free-text-p request)
      (let ((chat (desktop-state-chat state)))
        (and (dsh-ui/chat:chat-state-ready-p chat)
             (not (dsh-ui/chat:chat-state-busy-p chat))))))

(defun draw-composer (state layout request now)
  (let ((area (active-area state request)))
    (when area
      (let ((editor (view-layout-editor layout)) (button (view-layout-send layout))
            (focused (and (desktop-state-editor-focused-p state) (desktop-state-window-focused-p state)))
            (enabled (send-enabled-p state request)))
        (paint-text (if request "WRITE AN ANSWER" "MESSAGE") (box-x editor) (- (box-y editor) 9)
                    11.0f0 +muted+)
        (cffi:with-foreign-object (rect '(:struct iui:ns-rect))
          (iui:checked (iui:ns-textarea-draw *paint-app* area (store-rect rect editor)
                                            +editor-font+ *paint-scale* (if focused 1 0) now)
                       *paint-app*))
        (fill-box button (if enabled +accent+ +button+))
        (paint-text (if request "Answer" "Send")
                    (+ (box-x button) (if request 24 34))
                    (+ (box-y button) 22) 14.0f0 (if enabled +ink+ +muted+))
        (paint-text "Ctrl+Enter" (+ (box-x button) 12) (+ (box-y button) 49) 12.0f0 +muted+)))))

(defun draw-status (state layout request width height)
  (let* ((chat (desktop-state-chat state))
         (status (dsh-ui/chat:chat-state-status chat))
         (session (dsh-ui/chat:chat-state-session-id chat))
         (x (max 12.0f0 (view-layout-x layout)))
         (y (- height 38.0f0))
         (text-width (max 40.0f0 (- (view-layout-width layout) 22)))
         (session-width (if (and session (> text-width 540)) (min 385.0f0 (* 0.43f0 text-width)) 0.0f0)))
    (fill-rect 0.0f0 y width 38.0f0 +panel+)
    (fill-rect 0.0f0 y width 1.0f0 +edge+)
    (fill-rect x (+ y 15) 7.0f0 7.0f0
               (cond (request +amber+) ((dsh-ui/chat:chat-state-busy-p chat) +green+)
                     (session +accent+) (t +muted+)))
    (paint-label status (+ x 15) (+ y 23) 12.0f0 +paper+ (- text-width session-width))
    (when (plusp session-width)
      (let ((sx (+ x (view-layout-width layout) (- session-width))))
        (paint-text "SESSION" sx (+ y 23) 10.0f0 +muted+)
        (paint-label session (+ sx 54) (+ y 23) 11.0f0 +accent+ (- session-width 54))))))

(defun move-history (state layout delta)
  (let* ((last (scroll-max (length (desktop-state-wrapped-history state)) (view-layout-history-rows layout)))
         (top (clamp (+ (desktop-state-history-top state) delta) 0 last)))
    (setf (desktop-state-history-top state) top
          (desktop-state-history-follow-p state) (= top last))))

(defun move-prompt (state layout delta)
  (setf (desktop-state-request-top state)
        (clamp (+ (desktop-state-request-top state) delta) 0
               (scroll-max (length (desktop-state-wrapped-request state)) (view-layout-prompt-rows layout)))))

(defun select-choice (state layout choices index)
  (let* ((index (clamp index 0 (1- (length choices))))
         (top (desktop-state-choice-top state))
         (shown (view-layout-choice-rows layout)))
    (setf (desktop-state-editor-focused-p state) nil
          (desktop-state-choice-index state) index
          (desktop-state-choice-top state) (cond ((< index top) index)
                                                 ((>= index (+ top shown)) (1+ (- index shown)))
                                                 (t top)))))

(defun hit-choice (state layout request x y)
  (let ((box (view-layout-options layout)))
    (when (and request (in-box-p box x y) (< x (+ (box-x box) (box-w box) -10)))
      (multiple-value-bind (row offset) (floor (- y (box-y box)) +choice-row+)
        (when (< offset 33.0f0)
          (+ row (desktop-state-choice-top state)))))))

(defun option-dispatch (state layout request event)
  (let* ((choices (getf request :choices))
         (free-p (request-free-text-p request))
         (alt (logtest +mod-alt+ (cffi:foreign-slot-value event '(:struct iui:ns-event) :mod)))
         (shift (logtest +mod-shift+ (cffi:foreign-slot-value event '(:struct iui:ns-event) :mod)))
         (key (cffi:foreign-slot-value event '(:struct iui:ns-event) :key))
         (selected (desktop-state-choice-index state)))
    (when choices
      (cond
        ((= key +key-tab+)
         (if (and free-p (choices-selected-p state))
             (setf (desktop-state-editor-focused-p state) t)
             (select-choice state layout choices
                            (if selected (mod (+ selected (if shift -1 1)) (length choices))
                                (if shift (1- (length choices)) 0))))
         t)
        ((and (or alt (choices-selected-p state)) (or (= key +key-up+) (= key +key-down+)))
         (select-choice state layout choices (if selected (+ selected (if (= key +key-up+) -1 1))
                                                 (if (= key +key-up+) (1- (length choices)) 0)))
         t)
        ((and (choices-selected-p state) (<= (char-code #\1) key (char-code #\9)))
         (let ((index (- key (char-code #\1))))
           (when (< index (length choices)) (select-choice state layout choices index)))
         t)
        ((and (choices-selected-p state) (or (= key +key-return+) (= key +key-kp-enter+)))
         (when (and selected (zerop (cffi:foreign-slot-value event '(:struct iui:ns-event) :repeat)))
           (answer-choice state (nth selected choices)))
         t)))))

(defun edit-event (state layout request app event)
  (let ((area (active-area state request)))
    (when area
      (cffi:with-foreign-object (rect '(:struct iui:ns-rect))
        (let ((outcome (iui:ns-textarea-event app area (store-rect rect (view-layout-editor layout))
                                              +editor-font+ event)))
          (when (and (= outcome iui:+textarea-submitted+) (send-enabled-p state request)
                     (zerop (cffi:foreign-slot-value event '(:struct iui:ns-event) :repeat)))
            (submit-draft state)))))))

(defun wheel-delta (event)
  (let ((dy (cffi:foreign-slot-value event '(:struct iui:ns-event) :dy)))
    (if (zerop dy) 0 (* (if (plusp dy) -1 1) (ceiling (* 3 (abs dy)))))))

(defun dispatch-event (state layout request app event)
  (cffi:with-foreign-slots (((ev-type :type) (ev-button :button) (ev-x :x) (ev-y :y)
                             (ev-key :key) (ev-cancelled :cancelled) (ev-mod :mod))
                            event (:struct iui:ns-event))
    (cond
      ((= ev-type iui:+quit+) (stop))
      ((= ev-type iui:+focus-lost+)
       (setf (desktop-state-window-focused-p state) nil (desktop-state-pressed-target state) nil))
      ((= ev-type iui:+focus-gained+) (setf (desktop-state-window-focused-p state) t))
      ((not (view-layout-ready-p layout)) nil)
      ((= ev-type iui:+key-down+)
       (cond
         ((or (= ev-key +key-page-up+) (= ev-key +key-page-down+))
          (let ((direction (if (= ev-key +key-page-up+) -1 1)))
            (if (and request (logtest ev-mod +mod-alt+))
                (move-prompt state layout (* direction (max 1 (view-layout-prompt-rows layout))))
                (move-history state layout (* direction (view-layout-history-rows layout))))))
         ((option-dispatch state layout request event))
         ((and (= ev-key +key-tab+) (not (desktop-state-editor-focused-p state)) (active-area state request))
          (setf (desktop-state-editor-focused-p state) t))
         ((desktop-state-editor-focused-p state) (edit-event state layout request app event))))
      ((= ev-type iui:+text+)
       (when (desktop-state-editor-focused-p state) (edit-event state layout request app event)))
      ((= ev-type iui:+wheel+)
       (let ((delta (wheel-delta event)))
         (cond
           ((in-box-p (view-layout-history layout) ev-x ev-y) (move-history state layout delta))
           ((and request (in-box-p (view-layout-prompt layout) ev-x ev-y)) (move-prompt state layout delta))
           ((and request (in-box-p (view-layout-options layout) ev-x ev-y))
            (setf (desktop-state-choice-top state)
                  (clamp (+ (desktop-state-choice-top state) delta) 0
                         (scroll-max (length (getf request :choices)) (view-layout-choice-rows layout)))))
           ((in-box-p (view-layout-editor layout) ev-x ev-y) (edit-event state layout request app event)))))
      ((and (= ev-type iui:+button-down+) (= ev-button +left-button+))
       (let ((choice (hit-choice state layout request ev-x ev-y)))
         (cond
           ((and (active-area state request) (in-box-p (view-layout-editor layout) ev-x ev-y))
            (setf (desktop-state-editor-focused-p state) t)
            (edit-event state layout request app event))
           ((and (in-box-p (view-layout-send layout) ev-x ev-y) (send-enabled-p state request))
            (setf (desktop-state-pressed-target state) :send (desktop-state-editor-focused-p state) t))
           ((and choice (nth choice (getf request :choices)))
            (setf (desktop-state-pressed-target state) choice
                  (desktop-state-editor-focused-p state) nil
                  (desktop-state-choice-index state) choice))
           ((in-box-p (view-layout-history layout) ev-x ev-y)
            (setf (desktop-state-editor-focused-p state) nil)
            (let* ((box (view-layout-history layout))
                   (last (scroll-max (length (desktop-state-wrapped-history state))
                                     (view-layout-history-rows layout))))
              (when (and (plusp last) (> ev-x (+ (box-x box) (box-w box) -19)))
                (move-history state layout
                              (- (round (* last (/ (- ev-y (box-y box)) (box-h box))))
                                 (desktop-state-history-top state)))))))))
      ((and (= ev-type iui:+button-up+) (= ev-button +left-button+))
       (let ((pressed (shiftf (desktop-state-pressed-target state) nil)))
         (cond
           ((not pressed) (edit-event state layout request app event))
           ((not (zerop ev-cancelled)) nil)
           ((and (eq pressed :send) (in-box-p (view-layout-send layout) ev-x ev-y)
                 (send-enabled-p state request)) (submit-draft state))
           ((eql pressed (hit-choice state layout request ev-x ev-y))
            (answer-choice state (nth pressed (getf request :choices)))))))
      ((= ev-type iui:+motion+)
       (when (desktop-state-editor-focused-p state) (edit-event state layout request app event))))))

(defun render-frame (app frame)
  "Handle pending chat/SDL events and paint one frame. Redefine without replacing the state."
  (let* ((state (active-state *desktop-state*))
         (layout (or (desktop-state-layout state) (setf (desktop-state-layout state) (make-view-layout)))))
    (receive-sdk-packets state)
    (cffi:with-foreign-slots (((frame-logical-width :logical-width) (frame-logical-height :logical-height)
                               (frame-width :width) (frame-now-ns :now-ns)
                               (frame-events :events) (frame-event-count :event-count))
                              frame (:struct iui:ns-frame))
      (let* ((width (float frame-logical-width 1.0f0))
             (height (float frame-logical-height 1.0f0))
             (scale (/ (float frame-width 1.0f0) (max 1.0f0 width)))
             (request (prepare-view state layout width height))
             (revision (desktop-state-revision state)))
        (dotimes (index frame-event-count)
          (let ((event (cffi:mem-aptr frame-events '(:struct iui:ns-event) index)))
            (dispatch-event state layout request app event)
            ;; A choice or submitted answer may update or replace the active request.
            (unless (= revision (desktop-state-revision state))
              (setf revision (desktop-state-revision state)
                    request (prepare-view state layout width height)))))
        (when (and (plusp scale) (plusp height))
          (cffi:with-foreign-pointer (bytes 4096)
            (let ((*paint-app* app) (*paint-scale* scale) (*paint-bytes* bytes))
              (fill-rect 0.0f0 0.0f0 width height +canvas+)
              (if (view-layout-ready-p layout)
                  (progn
                    (draw-header (view-layout-x layout) (view-layout-width layout))
                    (draw-history state layout)
                    (draw-request state layout request)
                    (draw-composer state layout request frame-now-ns))
                  (paint-label "Resize to show the conversation" 12.0f0 31.0f0 13.0f0 +paper+ (- width 24)))
              (draw-status state layout request width height))))))))
