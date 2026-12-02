(in-package #:infinity-ui)

;;; Complete CFFI bindings for include/nitrostack.h (ABI 7).
;;; Every struct travels by pointer (no libffi / groveller needed).

(defconstant +api-version+ 7)
(defconstant +ok+ 0)
(defconstant +error+ 1)

;; Event types
(defconstant +key-down+ 1)
(defconstant +key-up+ 2)
(defconstant +text+ 3)
(defconstant +composition+ 4)
(defconstant +button-down+ 5)
(defconstant +button-up+ 6)
(defconstant +motion+ 7)
(defconstant +wheel+ 8)
(defconstant +resize+ 9)
(defconstant +quit+ 10)
(defconstant +focus-gained+ 11)
(defconstant +focus-lost+ 12)
(defconstant +display-changed+ 13)
(defconstant +pointer-left+ 14)

;; Theme tokens
(defconstant +theme-background+ 0)
(defconstant +theme-surface+ 1)
(defconstant +theme-border+ 2)
(defconstant +theme-text+ 3)
(defconstant +theme-text-muted+ 4)
(defconstant +theme-accent+ 5)
(defconstant +theme-selection+ 6)
(defconstant +theme-hover+ 7)
(defconstant +theme-caret+ 8)
(defconstant +theme-focus+ 9)
(defconstant +theme-field-focus+ 10)
(defconstant +theme-document+ 11)
(defconstant +theme-toolbar-surface+ 12)
(defconstant +theme-toolbar-hover+ 13)
(defconstant +theme-toolbar-shadow+ 14)
(defconstant +theme-toolbar-disabled+ 15)
(defconstant +theme-connection-surface+ 16)
(defconstant +theme-connection-hover+ 17)
(defconstant +theme-connection-active+ 18)
(defconstant +theme-connection-selected+ 19)
(defconstant +theme-connection-border+ 20)
(defconstant +theme-create-accent+ 21)
(defconstant +theme-docker-accent+ 22)
(defconstant +theme-syntax-comment+ 23)
(defconstant +theme-syntax-keyword+ 24)
(defconstant +theme-syntax-type+ 25)
(defconstant +theme-syntax-string+ 26)
(defconstant +theme-syntax-number+ 27)
(defconstant +theme-syntax-function+ 28)
(defconstant +theme-syntax-constant+ 29)
(defconstant +theme-hover-match+ 30)
(defconstant +theme-mark-amber+ 31)
(defconstant +theme-mark-green+ 32)
(defconstant +theme-mark-pink+ 33)
(defconstant +theme-mark-cyan+ 34)
(defconstant +theme-mark-violet+ 35)
(defconstant +theme-mark-orange+ 36)
(defconstant +theme-syntax-none+ +theme-text+)

(defconstant +pane-focus-px+ 2.0f0)
(defconstant +pane-focus-pad-px+ 9.0f0)
(defconstant +field-focus-px+ 1.5f0)
(defconstant +document-clear-linear-r+ 0.07f0)
(defconstant +document-clear-linear-g+ 0.07f0)
(defconstant +document-clear-linear-b+ 0.09f0)
(defconstant +hover-delay-ns+ 350000000)

;; Actions
(defconstant +action-none+ 0)
(defconstant +action-previous+ 1)
(defconstant +action-next+ 2)
(defconstant +action-page-up+ 3)
(defconstant +action-page-down+ 4)
(defconstant +action-first+ 5)
(defconstant +action-last+ 6)
(defconstant +action-accept+ 7)
(defconstant +action-cancel+ 8)
(defconstant +action-tab+ 9)
(defconstant +action-zoom-in+ 10)
(defconstant +action-zoom-out+ 11)
(defconstant +action-zoom-reset+ 12)
(defconstant +action-zoom-all-in+ 13)
(defconstant +action-zoom-all-out+ 14)
(defconstant +action-zoom-all-reset+ 15)
(defconstant +action-zoom-wheel+ 16)
(defconstant +action-double-click+ 17)

;; Focus routes
(defconstant +route-app+ 0)
(defconstant +route-pane+ 1)
(defconstant +route-overlay+ 2)
(defconstant +spring-default-hz+ 12.0f0)

;; Widget constants
(defconstant +split-columns+ 0)
(defconstant +split-rows+ 1)
(defconstant +split-sized-first+ 0)
(defconstant +split-sized-second+ 1)
(defconstant +split-none+ 0)
(defconstant +split-started+ 1)
(defconstant +split-resized+ 2)
(defconstant +split-ended+ 3)
(defconstant +split-hit-list+ 28.0f0)
(defconstant +split-hit-content+ 6.0f0)

(defconstant +scroll-none+ 0)
(defconstant +scroll-moved+ 1)

(defconstant +textfield-capacity+ 512)
(defconstant +textfield-select-all-on-open+ 1)
(defconstant +textfield-history+ 2)
(defconstant +textfield-none+ 0)
(defconstant +textfield-edited+ 1)
(defconstant +textfield-moved+ 2)
(defconstant +textfield-submitted+ 3)
(defconstant +textfield-cancelled+ 4)
(defconstant +textfield-copied+ 5)

(defconstant +textarea-capacity+ 16384)
(defconstant +textarea-none+ 0)
(defconstant +textarea-edited+ 1)
(defconstant +textarea-moved+ 2)
(defconstant +textarea-submitted+ 3)
(defconstant +textarea-cancelled+ 4)
(defconstant +textarea-copied+ 5)

(defconstant +tree-group+ 1)
(defconstant +tree-expanded+ 2)
(defconstant +tree-current+ 4)
(defconstant +tree-filter-field+ 1)
(defconstant +tree-none+ 0)
(defconstant +tree-consumed+ 1)
(defconstant +tree-toggled+ 2)
(defconstant +tree-opened+ 3)
(defconstant +tree-activated+ 4)
(defconstant +tree-context+ 5)
(defconstant +tree-filter-changed+ 6)

(defconstant +picker-tab-into-query+ 1)
(defconstant +picker-create-on-unmatched-enter+ 2)
(defconstant +picker-ignore-query-spaces+ 4)
(defconstant +picker-none+ 0)
(defconstant +picker-consumed+ 1)
(defconstant +picker-query-changed+ 2)
(defconstant +picker-accepted+ 3)
(defconstant +picker-create+ 4)
(defconstant +picker-completed+ 5)
(defconstant +picker-cancelled+ 6)
(defconstant +picker-max-visible+ 12)

(defconstant +menu-separator+ 1)
(defconstant +menu-disabled+ 2)
(defconstant +menu-none+ 0)
(defconstant +menu-consumed+ 1)
(defconstant +menu-chosen+ 2)
(defconstant +menu-closed+ 3)
(defconstant +menu-max-items+ 32)

(defconstant +confirm-destructive+ 1)
(defconstant +confirm-none+ 0)
(defconstant +confirm-consumed+ 1)
(defconstant +confirm-chosen+ 2)
(defconstant +confirm-cancelled+ 3)

(defconstant +tab-closable+ 1)
(defconstant +tab-modified+ 2)
(defconstant +tabs-none+ 0)
(defconstant +tabs-consumed+ 1)
(defconstant +tabs-selected+ 2)
(defconstant +tabs-close-requested+ 3)

(defconstant +tabstack-max+ 32)
(defconstant +tabstack-label+ 64)
(defconstant +tabstack-home+ 1)
(defconstant +tabstack-none+ 0)
(defconstant +tabstack-consumed+ 1)
(defconstant +tabstack-selected+ 2)
(defconstant +tabstack-closed+ 3)

(defconstant +toast-info+ 0)
(defconstant +toast-error+ 1)
(defconstant +toast-none+ 0)
(defconstant +toast-consumed+ 1)
(defconstant +toast-copied+ 2)
(defconstant +toast-ns+ 3000000000)
(defconstant +toast-capacity+ 256)
(defconstant +spinner-step-ns+ 90000000)

(defconstant +code-row-dim+ 1)
(defconstant +code-row-tint+ 2)
(defconstant +code-row-current+ 4)
(defconstant +code-none+ 0)
(defconstant +code-consumed+ 1)
(defconstant +code-clicked+ 2)
(defconstant +code-context+ 3)
(defconstant +code-selection-changed+ 4)
(defconstant +code-copy+ 5)
;; Text rules
(defconstant +caret-blink-ns+ 530000000)
(defconstant +caret-settle-ns+ 10000000000)
(defconstant +jump-flash-ns+ 700000000)
(defconstant +codeview-marks+ 6)
;;; Keyword slot names are public: consumers use :width, not package internals.
;;; Structs

(cffi:defcstruct ns-string
  (:data :pointer)
  (:len :size))

(cffi:defcstruct ns-app-options
  (:title (:struct ns-string))
  (:app-id (:struct ns-string))
  (:font-path (:struct ns-string))
  (:capture-path (:struct ns-string))
  (:width :uint32)
  (:height :uint32)
  (:frames-in-flight :uint32)
  (:frames :uint64)
  (:capture-frame :uint64)
  (:script (:struct ns-string)))

(cffi:defcstruct ns-event
  (:type :uint32) (:key :uint32) (:mod :uint32) (:button :uint32) (:clicks :uint32) (:repeat :uint32)
  (:x :float) (:y :float) (:dx :float) (:dy :float)
  (:start :int32) (:length :int32)
  (:text (:struct ns-string))
  (:timestamp-ns :uint64)
  (:action :uint32) (:scripted :uint32) (:cancelled :uint32))

(cffi:defcstruct ns-frame
  (:events :pointer) (:event-count :size)
  (:width :uint32) (:height :uint32)
  (:now-ns :uint64) (:refresh-period-ns :uint64)
  (:logical-width :uint32) (:logical-height :uint32))

(cffi:defcstruct ns-rect (:x :float) (:y :float) (:w :float) (:h :float))
(cffi:defcstruct ns-color (:r :uint8) (:g :uint8) (:b :uint8) (:a :uint8))

(cffi:defcstruct ns-stats
  (:frame-p50-ns :uint64) (:frame-p99-ns :uint64)
  (:input-submit-p50-ns :uint64) (:input-submit-p99-ns :uint64)
  (:presented-frames :uint64) (:idle-frames :uint64) (:draws-skipped :uint64))

(cffi:defcstruct ns-spring
  (:value :float) (:velocity :float) (:target :float) (:angular-frequency :float))

(cffi:defcstruct ns-pane (:id :uint32) (:rect (:struct ns-rect)))
(cffi:defcstruct ns-route (:target :uint32) (:pane :uint32) (:outside :uint32))

(cffi:defcstruct ns-split
  (:axis :uint32) (:sized :uint32) (:resizable :uint32) (:hovered :uint32) (:dragging :uint32)
  (:fraction :float)
  (:min-first :float) (:min-second :float) (:auto-min :float) (:auto-max :float) (:gap :float)
  (:hit-first :float) (:hit-second :float)
  (:manual :float) (:drag-offset :float))

(cffi:defcstruct ns-split-parts
  (:first (:struct ns-rect)) (:second (:struct ns-rect)) (:divider (:struct ns-rect)))

(cffi:defcstruct ns-scroll
  (:spring (:struct ns-spring))
  (:extent :float) (:view :float)
  (:horizontal :uint32)
  (:last-ns :uint64))

(cffi:defcstruct ns-hover-word
  (:word :uint8 :count 64)
  (:lit-word :uint8 :count 64)
  (:len :uint32) (:lit-len :uint32)
  (:since-ns :uint64))

(cffi:defcstruct ns-textfield
  (:text :uint8 :count 512)
  (:len :uint32) (:caret :uint32) (:anchor :uint32)
  (:options :uint32)
  (:history-index :int32)
  (:draft :uint8 :count 512)
  (:draft-len :uint32)
  (:scroll-x :float)
  (:input-ns :uint64))

(cffi:defcstruct ns-textarea
  (:text :uint8 :count 16384)
  (:len :uint32) (:caret :uint32) (:anchor :uint32)
  (:selecting :uint32)
  (:preferred-x :float)
  (:scroll-x :float)
  (:scroll (:struct ns-scroll))
  (:input-ns :uint64))

(cffi:defcstruct ns-tree-row
  (:id :uint64) (:depth :uint32) (:flags :uint32) (:icon-token :uint32)
  (:label (:struct ns-string)))

(cffi:defcstruct ns-tree-outcome (:kind :uint32) (:id :uint64) (:expand :uint32))

(cffi:defcstruct ns-tree
  (:options :uint32) (:has-selection :uint32) (:has-hover :uint32)
  (:selected :uint64) (:hovered :uint64) (:pressed :uint64)
  (:scroll (:struct ns-scroll))
  (:find :uint8 :count 128)
  (:find-len :uint32) (:find-saved-valid :uint32)
  (:find-saved :uint64)
  (:filter (:struct ns-textfield)))

(cffi:defcstruct ns-picker-entry
  (:label (:struct ns-string)) (:detail (:struct ns-string)) (:id :uint64))

(cffi:defcstruct ns-picker-view
  (:entries :pointer) (:count :size) (:generation :uint64)
  (:area (:struct ns-rect)) (:font-px :float)
  (:prompt (:struct ns-string)) (:status (:struct ns-string)))

(cffi:defcstruct ns-picker-outcome (:kind :uint32) (:id :uint64) (:index :size))

(cffi:defcstruct ns-menu-item
  (:label (:struct ns-string)) (:shortcut (:struct ns-string))
  (:action-id :uint32) (:flags :uint32))

(cffi:defcstruct ns-menu
  (:open :uint32) (:x :float) (:y :float) (:selected :int32))

(cffi:defcstruct ns-menubar-menu
  (:title (:struct ns-string)) (:items :pointer) (:count :size) (:menu-id :uint32))

(cffi:defcstruct ns-menubar
  (:open-index :int32) (:hovered :int32) (:menu (:struct ns-menu)))

(cffi:defcstruct ns-confirm-button
  (:label (:struct ns-string)) (:key :uint32) (:flags :uint32))

(cffi:defcstruct ns-confirm-view
  (:title (:struct ns-string)) (:message (:struct ns-string))
  (:buttons :pointer) (:count :size)
  (:area (:struct ns-rect)) (:font-px :float))

(cffi:defcstruct ns-confirm (:open :uint32) (:selected :uint32))

(cffi:defcstruct ns-tab (:label (:struct ns-string)) (:flags :uint32))
(cffi:defcstruct ns-tabstrip (:hovered :int32) (:close-hovered :int32))

(cffi:defcstruct ns-tabstack-tab
  (:key :uint64) (:label :uint8 :count 64) (:label-len :uint32) (:flags :uint32))

(cffi:defcstruct ns-tabstack
  (:tabs (:struct ns-tabstack-tab) :count 32)
  (:count :uint32) (:active :uint32) (:options :uint32)
  (:strip (:struct ns-tabstrip)))

(cffi:defcstruct ns-tabstack-outcome (:kind :uint32) (:key :uint64) (:home-active :uint32))

(cffi:defcstruct ns-toast
  (:text :uint8 :count 256)
  (:len :uint32) (:kind :uint32) (:visible :uint32) (:copied :uint32)
  (:dragging :uint32) (:moved :uint32)
  (:sel-start :uint32) (:sel-end :uint32)
  (:shown-ns :uint64))

(cffi:defcstruct ns-progress (:bar (:struct ns-spring)) (:last-ns :uint64))

(cffi:defcstruct ns-code-span
  (:start :uint32) (:end :uint32) (:token :uint32) (:mark :int32))

(cffi:defcstruct ns-code-row
  (:gutter (:struct ns-string)) (:text (:struct ns-string))
  (:spans :pointer) (:span-count :size) (:flags :uint32))

(cffi:defcstruct ns-codeview-view
  (:row-count :uint64) (:rect (:struct ns-rect))
  (:gutter-columns :uint32) (:max-columns :uint32))

(cffi:defcstruct ns-code-point (:row :uint64) (:column :uint32))

(cffi:defcstruct ns-code-outcome
  (:kind :uint32) (:point (:struct ns-code-point)) (:span :size))

(cffi:defcstruct ns-codeview
  (:scroll (:struct ns-scroll)) (:hscroll (:struct ns-scroll))
  (:font-px :float) (:default-font-px :float)
  (:anchor (:struct ns-code-point)) (:cursor (:struct ns-code-point))
  (:has-selection :uint32) (:selecting :uint32)
  (:hover (:struct ns-hover-word))
  (:flash-row :uint64) (:flash-ns :uint64) (:now-ns :uint64)
  (:flashing :uint32))

;;; Functions (inlined to avoid boxing floats/pointers on the frame path)

(defmacro defns ((c-name lisp-name) return-type &body args)
  `(progn
     (declaim (inline ,lisp-name))
     (cffi:defcfun (,c-name ,lisp-name) ,return-type ,@args)))

;; Core & lifecycle
(defns ("ns_api_version" ns-api-version) :uint32)
(defns ("ns_app_options_init" ns-app-options-init) :void (options :pointer))
(defns ("ns_args_parse" ns-args-parse) :int (argc :int) (argv :pointer) (options :pointer))
(defns ("ns_app_create" ns-app-create) :pointer (options :pointer))
(defns ("ns_app_destroy" ns-app-destroy) :void (app :pointer))
(defns ("ns_last_error" ns-last-error) :string (app :pointer))
(defns ("ns_frame_begin" ns-frame-begin) :int (app :pointer) (frame :pointer))
(defns ("ns_frame_wake_at" ns-frame-wake-at) :int (app :pointer) (deadline-ns :uint64))
(defns ("ns_app_wake" ns-app-wake) :int (app :pointer))
(defns ("ns_frame_abort" ns-frame-abort) :void (app :pointer))
(defns ("ns_window_set_title" ns-window-set-title) :int
  (app :pointer) (utf8 :pointer) (len :size))
(defns ("ns_frame_end" ns-frame-end) :int (app :pointer) (submitted-ns :pointer))
(defns ("ns_app_stats" ns-app-stats) :int (app :pointer) (stats :pointer))

;; Drawing & text
(defns ("ns_quad" ns-quad) :int (app :pointer) (rect :pointer) (color :pointer))
(defns ("ns_segment" ns-segment) :int
  (app :pointer) (x0 :float) (y0 :float) (x1 :float) (y1 :float) (width :float) (color :pointer))
(defns ("ns_glyph_rect" ns-glyph-rect) :int
  (app :pointer) (codepoint :uint32) (rect :pointer) (color :pointer))
(defns ("ns_scissor_push" ns-scissor-push) :int (app :pointer) (rect :pointer))
(defns ("ns_scissor_pop" ns-scissor-pop) :int (app :pointer))
(defns ("ns_text_run" ns-text-run) :int
  (app :pointer) (x :float) (baseline-y :float) (utf8 :pointer) (len :size)
  (font-px :float) (color :pointer))
(defns ("ns_text_measure" ns-text-measure) :int
  (app :pointer) (utf8 :pointer) (len :size) (font-px :float) (width :pointer))
(defns ("ns_text_set_sharpen" ns-text-set-sharpen) :int (app :pointer) (amount :float))
(defns ("ns_stats_overlay_begin" ns-stats-overlay-begin) :int (app :pointer))
(defns ("ns_stats_overlay_end" ns-stats-overlay-end) :int (app :pointer))

;; Images
(defns ("ns_image_create" ns-image-create) :pointer
  (app :pointer) (width :uint32) (height :uint32) (rgba :pointer))
(defns ("ns_image_update" ns-image-update) :int (app :pointer) (image :pointer) (rgba :pointer))
(defns ("ns_image_destroy" ns-image-destroy) :void (app :pointer) (image :pointer))
(defns ("ns_image_size" ns-image-size) :int (image :pointer) (width :pointer) (height :pointer))
(defns ("ns_image_draw" ns-image-draw) :int
  (app :pointer) (image :pointer) (rect :pointer) (tint :pointer))

;; Theme, actions, springs, focus
(defns ("ns_theme_color" ns-theme-color) :int (token :uint32) (out :pointer))
(defns ("ns_theme_set_color" ns-theme-set-color) :int (token :uint32) (color :pointer))
(defns ("ns_theme_reset" ns-theme-reset) :void)
(defns ("ns_zoom_step" ns-zoom-step) :float (current-px :float) (direction :int32))
(defns ("ns_wheel_rows" ns-wheel-rows) :int32 (remainder :pointer) (delta :float))
(defns ("ns_spring_init" ns-spring-init) :int (spring :pointer) (initial :float) (hz :float))
(defns ("ns_spring_snap" ns-spring-snap) :int (spring :pointer) (value :float))
(defns ("ns_spring_retarget" ns-spring-retarget) :int (spring :pointer) (target :float))
(defns ("ns_spring_step" ns-spring-step) :void (spring :pointer) (dt :float))
(defns ("ns_spring_at_rest" ns-spring-at-rest) :uint32 (spring :pointer))
(defns ("ns_focus_get" ns-focus-get) :uint32 (app :pointer))
(defns ("ns_focus_set" ns-focus-set) :int (app :pointer) (pane :uint32))
(defns ("ns_focus_text" ns-focus-text) :int (app :pointer) (active :uint32))
(defns ("ns_focus_drag" ns-focus-drag) :int (app :pointer) (button :uint32))
(defns ("ns_focus_route" ns-focus-route) :int
  (app :pointer) (event :pointer) (panes :pointer) (count :size) (overlay :pointer) (route :pointer))
(defns ("ns_focus_draw" ns-focus-draw) :int
  (app :pointer) (panes :pointer) (count :size) (scale-x :float) (scale-y :float))

;; Split & Scroll
(defns ("ns_split_init" ns-split-init) :void (split :pointer) (axis :uint32) (fraction :float))
(defns ("ns_split_layout" ns-split-layout) :void (split :pointer) (bounds :pointer) (out :pointer))
(defns ("ns_split_event" ns-split-event) :uint32 (split :pointer) (bounds :pointer) (event :pointer))
(defns ("ns_split_draw" ns-split-draw) :int (app :pointer) (split :pointer) (bounds :pointer) (scale :float))

(defns ("ns_scroll_init" ns-scroll-init) :void (scroll :pointer))
(defns ("ns_scroll_set_extent" ns-scroll-set-extent) :void (scroll :pointer) (content :float) (view :float))
(defns ("ns_scroll_event" ns-scroll-event) :uint32 (scroll :pointer) (rect :pointer) (event :pointer) (row-px :float))
(defns ("ns_scroll_reveal" ns-scroll-reveal) :void (scroll :pointer) (start :float) (len :float) (margin :float))
(defns ("ns_scroll_center" ns-scroll-center) :void (scroll :pointer) (start :float) (len :float))
(defns ("ns_scroll_snap" ns-scroll-snap) :void (scroll :pointer) (offset :float))
(defns ("ns_scroll_step" ns-scroll-step) :uint32 (scroll :pointer) (now-ns :uint64))
(defns ("ns_scroll_offset" ns-scroll-offset) :float (scroll :pointer))

;; Text rules & hover word
(defns ("ns_word_byte" ns-word-byte) :uint32 (byte :uint8))
(defns ("ns_word_at" ns-word-at) :uint32 (text :pointer) (len :size) (at :size) (start :pointer) (end :pointer))
(defns ("ns_word_find" ns-word-find) :size (text :pointer) (len :size) (word :pointer) (word-len :size) (from :size))
(defns ("ns_caret_visible" ns-caret-visible) :uint32 (since-ns :uint64) (next-ns :pointer))
(defns ("ns_jump_flash_alpha" ns-jump-flash-alpha) :float (since-ns :uint64))
(defns ("ns_hover_word_clear" ns-hover-word-clear) :void (hover :pointer))
(defns ("ns_hover_word_point" ns-hover-word-point) :void
  (hover :pointer) (text :pointer) (len :size) (at :size) (now-ns :uint64))
(defns ("ns_hover_word_lit" ns-hover-word-lit) :uint32
  (hover :pointer) (now-ns :uint64) (word :pointer) (len :pointer) (wake-ns :pointer))

;; TextField & TextArea
(defns ("ns_textfield_init" ns-textfield-init) :void (field :pointer) (options :uint32))
(defns ("ns_textfield_set" ns-textfield-set) :int (field :pointer) (utf8 :pointer) (len :size))
(defns ("ns_textfield_event" ns-textfield-event) :uint32
  (app :pointer) (field :pointer) (event :pointer) (history :pointer) (history-count :size))
(defns ("ns_textfield_draw" ns-textfield-draw) :int
  (app :pointer) (field :pointer) (rect :pointer) (font-px :float) (scale :float)
  (focused :uint32) (now-ns :uint64))

(defns ("ns_textarea_init" ns-textarea-init) :void (area :pointer))
(defns ("ns_textarea_set" ns-textarea-set) :int (area :pointer) (utf8 :pointer) (len :size))
(defns ("ns_textarea_event" ns-textarea-event) :uint32
  (app :pointer) (area :pointer) (rect :pointer) (font-px :float) (event :pointer))
(defns ("ns_textarea_draw" ns-textarea-draw) :int
  (app :pointer) (area :pointer) (rect :pointer) (font-px :float) (scale :float)
  (focused :uint32) (now-ns :uint64))

;; TreeView, Fuzzy, Picker
(defns ("ns_tree_init" ns-tree-init) :void (tree :pointer) (options :uint32))
(defns ("ns_tree_row_height" ns-tree-row-height) :float (font-px :float))
(defns ("ns_tree_select" ns-tree-select) :int (tree :pointer) (id :uint64))
(defns ("ns_tree_event" ns-tree-event) :uint32
  (app :pointer) (tree :pointer) (rows :pointer) (count :size) (rect :pointer)
  (font-px :float) (event :pointer) (out :pointer))
(defns ("ns_tree_draw" ns-tree-draw) :int
  (app :pointer) (tree :pointer) (rows :pointer) (count :size) (rect :pointer)
  (font-px :float) (scale :float) (focused :uint32) (now-ns :uint64))

(defns ("ns_fuzzy_score" ns-fuzzy-score) :uint32
  (query :pointer) (qlen :size) (cand :pointer) (clen :size) (ignore-spaces :uint32) (score :pointer))

(defns ("ns_picker_create" ns-picker-create) :pointer (options :uint32))
(defns ("ns_picker_destroy" ns-picker-destroy) :void (picker :pointer))
(defns ("ns_picker_open" ns-picker-open) :int (picker :pointer) (query :pointer) (len :size))
(defns ("ns_picker_query" ns-picker-query) :pointer (picker :pointer) (len :pointer))
(defns ("ns_picker_match_count" ns-picker-match-count) :size (picker :pointer) (view :pointer))
(defns ("ns_picker_rect" ns-picker-rect) :int (picker :pointer) (view :pointer) (out :pointer))
(defns ("ns_picker_event" ns-picker-event) :uint32
  (app :pointer) (picker :pointer) (view :pointer) (event :pointer) (out :pointer))
(defns ("ns_picker_draw" ns-picker-draw) :int
  (app :pointer) (picker :pointer) (view :pointer) (scale :float) (now-ns :uint64))

;; Menu, MenuBar, Confirm
(defns ("ns_menu_open" ns-menu-open) :void (menu :pointer) (x :float) (y :float))
(defns ("ns_menu_rect" ns-menu-rect) :int
  (app :pointer) (menu :pointer) (items :pointer) (count :size) (bounds :pointer) (font-px :float) (out :pointer))
(defns ("ns_menu_event" ns-menu-event) :uint32
  (app :pointer) (menu :pointer) (items :pointer) (count :size) (bounds :pointer)
  (font-px :float) (event :pointer) (action-id :pointer))
(defns ("ns_menu_draw" ns-menu-draw) :int
  (app :pointer) (menu :pointer) (items :pointer) (count :size) (bounds :pointer) (font-px :float) (scale :float))

(defns ("ns_menubar_init" ns-menubar-init) :void (bar :pointer))
(defns ("ns_menubar_event" ns-menubar-event) :uint32
  (app :pointer) (bar :pointer) (menus :pointer) (count :size) (strip :pointer) (bounds :pointer)
  (font-px :float) (event :pointer) (menu-id :pointer) (action-id :pointer))
(defns ("ns_menubar_draw" ns-menubar-draw) :int
  (app :pointer) (bar :pointer) (menus :pointer) (count :size) (strip :pointer) (bounds :pointer)
  (font-px :float) (scale :float))

(defns ("ns_confirm_open" ns-confirm-open) :void (dialog :pointer) (default-button :uint32))
(defns ("ns_confirm_rect" ns-confirm-rect) :int (view :pointer) (out :pointer))
(defns ("ns_confirm_event" ns-confirm-event) :uint32
  (dialog :pointer) (view :pointer) (event :pointer) (button :pointer))
(defns ("ns_confirm_draw" ns-confirm-draw) :int
  (app :pointer) (dialog :pointer) (view :pointer) (scale :float))

;; Tabs, Notifications, CodeView
(defns ("ns_tabstrip_init" ns-tabstrip-init) :void (strip :pointer))
(defns ("ns_tabstrip_event" ns-tabstrip-event) :uint32
  (strip :pointer) (tabs :pointer) (count :size) (row :pointer) (font-px :float) (event :pointer) (index :pointer))
(defns ("ns_tabstrip_draw" ns-tabstrip-draw) :int
  (app :pointer) (strip :pointer) (tabs :pointer) (count :size) (active :size)
  (row :pointer) (font-px :float) (scale :float))

(defns ("ns_tabstack_init" ns-tabstack-init) :void
  (stack :pointer) (options :uint32) (home-key :uint64) (label :pointer) (len :size))
(defns ("ns_tabstack_open" ns-tabstack-open) :int
  (stack :pointer) (key :uint64) (label :pointer) (len :size) (closable :uint32) (index :pointer))
(defns ("ns_tabstack_select" ns-tabstack-select) :int (stack :pointer) (index :uint32))
(defns ("ns_tabstack_cycle" ns-tabstack-cycle) :void (stack :pointer) (direction :int32))
(defns ("ns_tabstack_close" ns-tabstack-close) :int (stack :pointer) (index :uint32))
(defns ("ns_tabstack_active_key" ns-tabstack-active-key) :uint32 (stack :pointer) (key :pointer))
(defns ("ns_tabstack_event" ns-tabstack-event) :uint32
  (stack :pointer) (row :pointer) (font-px :float) (event :pointer) (out :pointer))
(defns ("ns_tabstack_draw" ns-tabstack-draw) :int
  (app :pointer) (stack :pointer) (row :pointer) (font-px :float) (scale :float))

(defns ("ns_toast_show" ns-toast-show) :int
  (toast :pointer) (kind :uint32) (utf8 :pointer) (len :size) (now-ns :uint64))
(defns ("ns_toast_rect" ns-toast-rect) :int
  (app :pointer) (toast :pointer) (area :pointer) (font-px :float) (out :pointer))
(defns ("ns_toast_event" ns-toast-event) :uint32
  (app :pointer) (toast :pointer) (area :pointer) (font-px :float) (event :pointer))
(defns ("ns_toast_draw" ns-toast-draw) :int
  (app :pointer) (toast :pointer) (area :pointer) (font-px :float) (scale :float) (now-ns :uint64))

(defns ("ns_progress_init" ns-progress-init) :void (card :pointer))
(defns ("ns_progress_draw" ns-progress-draw) :int
  (app :pointer) (card :pointer) (area :pointer) (title :pointer) (detail :pointer)
  (progress :float) (font-px :float) (scale :float) (now-ns :uint64))

(defns ("ns_statusbar_height" ns-statusbar-height) :float (font-px :float))
(defns ("ns_statusbar_draw" ns-statusbar-draw) :int
  (app :pointer) (bar :pointer) (left :pointer) (center :pointer) (right :pointer)
  (font-px :float) (scale :float))

(defns ("ns_codeview_init" ns-codeview-init) :void (view :pointer) (font-px :float))
(defns ("ns_codeview_row_height" ns-codeview-row-height) :float (view :pointer))
(defns ("ns_codeview_visible" ns-codeview-visible) :void
  (view :pointer) (v :pointer) (first :pointer) (count :pointer))
(defns ("ns_codeview_reset" ns-codeview-reset) :void (view :pointer))
(defns ("ns_codeview_jump" ns-codeview-jump) :void
  (view :pointer) (v :pointer) (row :uint64) (snap :uint32) (now-ns :uint64))
(defns ("ns_codeview_event" ns-codeview-event) :uint32
  (view :pointer) (v :pointer) (rows :pointer) (first :uint64) (count :size)
  (event :pointer) (out :pointer))
(defns ("ns_codeview_copy" ns-codeview-copy) :int
  (app :pointer) (view :pointer) (rows :pointer) (first :uint64) (count :size) (copied :pointer))
(defns ("ns_codeview_draw" ns-codeview-draw) :int
  (app :pointer) (view :pointer) (v :pointer) (rows :pointer) (first :uint64) (count :size)
  (focused :uint32) (scale :float) (now-ns :uint64))
