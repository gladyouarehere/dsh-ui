(defpackage #:infinity-ui
  (:nicknames #:iui)
  (:use #:cl)
  (:export
   ;; Library & ABI
   #:+api-version+
   #:+ok+ #:+error+
   #:stack-error #:stack-error-message
   #:load-library #:ensure-library
   ;; Event types
   #:+key-down+ #:+key-up+ #:+text+ #:+composition+ #:+button-down+
   #:+button-up+ #:+motion+ #:+wheel+ #:+resize+ #:+quit+ #:+focus-gained+
   #:+focus-lost+ #:+display-changed+ #:+pointer-left+
   ;; Theme tokens
   #:+theme-background+ #:+theme-surface+ #:+theme-border+ #:+theme-text+
   #:+theme-text-muted+ #:+theme-accent+ #:+theme-selection+ #:+theme-hover+
   #:+theme-caret+ #:+theme-focus+ #:+theme-field-focus+ #:+theme-document+
   #:+theme-toolbar-surface+ #:+theme-toolbar-hover+ #:+theme-toolbar-shadow+
   #:+theme-toolbar-disabled+ #:+theme-connection-surface+
   #:+theme-connection-hover+ #:+theme-connection-active+
   #:+theme-connection-selected+ #:+theme-connection-border+
   #:+theme-create-accent+ #:+theme-docker-accent+ #:+theme-syntax-comment+
   #:+theme-syntax-keyword+ #:+theme-syntax-type+ #:+theme-syntax-string+
   #:+theme-syntax-number+ #:+theme-syntax-function+ #:+theme-syntax-constant+
   #:+theme-syntax-none+ #:+theme-hover-match+ #:+theme-mark-amber+
   #:+theme-mark-green+ #:+theme-mark-pink+ #:+theme-mark-cyan+
   #:+theme-mark-violet+ #:+theme-mark-orange+
   #:+pane-focus-px+ #:+pane-focus-pad-px+ #:+field-focus-px+
   #:+document-clear-linear-r+ #:+document-clear-linear-g+
   #:+document-clear-linear-b+ #:+hover-delay-ns+
   ;; Actions
   #:+action-none+ #:+action-previous+ #:+action-next+ #:+action-page-up+
   #:+action-page-down+ #:+action-first+ #:+action-last+ #:+action-accept+
   #:+action-cancel+ #:+action-tab+ #:+action-zoom-in+ #:+action-zoom-out+
   #:+action-zoom-reset+ #:+action-zoom-all-in+ #:+action-zoom-all-out+
   #:+action-zoom-all-reset+ #:+action-zoom-wheel+ #:+action-double-click+
   ;; Focus routing
   #:+route-app+ #:+route-pane+ #:+route-overlay+
   ;; Widget constants
   #:+split-columns+ #:+split-rows+ #:+split-sized-first+ #:+split-sized-second+
   #:+split-none+ #:+split-started+ #:+split-resized+ #:+split-ended+
   #:+split-hit-list+ #:+split-hit-content+
   #:+scroll-none+ #:+scroll-moved+
   #:+textfield-capacity+ #:+textfield-select-all-on-open+ #:+textfield-history+
   #:+textfield-none+ #:+textfield-edited+ #:+textfield-moved+ #:+textfield-submitted+
   #:+textfield-cancelled+ #:+textfield-copied+
   #:+textarea-capacity+
   #:+textarea-none+ #:+textarea-edited+ #:+textarea-moved+ #:+textarea-submitted+
   #:+textarea-cancelled+ #:+textarea-copied+
   #:+tree-group+ #:+tree-expanded+ #:+tree-current+ #:+tree-filter-field+
   #:+tree-none+ #:+tree-consumed+ #:+tree-toggled+ #:+tree-opened+
   #:+tree-activated+ #:+tree-context+ #:+tree-filter-changed+
   #:+picker-tab-into-query+ #:+picker-create-on-unmatched-enter+ #:+picker-ignore-query-spaces+
   #:+picker-none+ #:+picker-consumed+ #:+picker-query-changed+ #:+picker-accepted+
   #:+picker-create+ #:+picker-completed+ #:+picker-cancelled+
   #:+picker-max-visible+
   #:+menu-separator+ #:+menu-disabled+
   #:+menu-none+ #:+menu-consumed+ #:+menu-chosen+ #:+menu-closed+
   #:+menu-max-items+
   #:+confirm-destructive+
   #:+confirm-none+ #:+confirm-consumed+ #:+confirm-chosen+ #:+confirm-cancelled+
   #:+tab-closable+ #:+tab-modified+
   #:+tabs-none+ #:+tabs-consumed+ #:+tabs-selected+ #:+tabs-close-requested+
   #:+tabstack-max+ #:+tabstack-label+ #:+tabstack-home+
   #:+tabstack-none+ #:+tabstack-consumed+ #:+tabstack-selected+ #:+tabstack-closed+
   #:+toast-info+ #:+toast-error+ #:+toast-none+ #:+toast-consumed+ #:+toast-copied+
   #:+toast-ns+ #:+toast-capacity+ #:+spinner-step-ns+
   #:+code-row-dim+ #:+code-row-tint+ #:+code-row-current+
   #:+code-none+ #:+code-consumed+ #:+code-clicked+ #:+code-context+
   #:+code-selection-changed+ #:+code-copy+ #:+codeview-marks+
   #:+caret-blink-ns+ #:+caret-settle-ns+ #:+jump-flash-ns+
   #:+spring-default-hz+
   #:+hdr-off+ #:+hdr-auto+ #:+hdr-required+
   #:+sdr-white-default-nits+ #:+scrgb-reference-nits+
   ;; Structs
   #:ns-string #:ns-app-options #:ns-event #:ns-frame #:ns-rect #:ns-color
   #:ns-stats #:ns-spring #:ns-pane #:ns-route
   #:ns-split #:ns-split-parts #:ns-scroll #:ns-hover-word
   #:ns-textfield #:ns-textarea
   #:ns-tree-row #:ns-tree-outcome #:ns-tree
   #:ns-picker-entry #:ns-picker-view #:ns-picker-outcome
   #:ns-menu-item #:ns-menu #:ns-menubar-menu #:ns-menubar
   #:ns-confirm-button #:ns-confirm-view #:ns-confirm
   #:ns-tab #:ns-tabstrip #:ns-tabstack-tab #:ns-tabstack #:ns-tabstack-outcome
   #:ns-toast #:ns-progress
   #:ns-code-span #:ns-code-row #:ns-codeview-view #:ns-code-point #:ns-code-outcome #:ns-codeview
   #:ns-color-options #:ns-color-info
   ;; C functions
   #:ns-api-version #:ns-app-options-init #:ns-args-parse
   #:ns-app-create #:ns-app-destroy #:ns-last-error
   #:ns-frame-begin #:ns-frame-wake-at #:ns-app-wake #:ns-frame-abort
   #:ns-window-set-title #:ns-frame-end #:ns-app-stats
   #:ns-quad #:ns-segment #:ns-glyph-rect #:ns-scissor-push #:ns-scissor-pop
   #:ns-text-run #:ns-text-measure #:ns-text-set-sharpen
   #:ns-stats-overlay-begin #:ns-stats-overlay-end
   #:ns-theme-color #:ns-theme-set-color #:ns-theme-reset
   #:ns-zoom-step #:ns-wheel-rows
   #:ns-spring-init #:ns-spring-snap #:ns-spring-retarget #:ns-spring-step #:ns-spring-at-rest
   #:ns-focus-get #:ns-focus-set #:ns-focus-text #:ns-focus-drag #:ns-focus-route #:ns-focus-draw
   #:ns-split-init #:ns-split-layout #:ns-split-event #:ns-split-draw
   #:ns-scroll-init #:ns-scroll-set-extent #:ns-scroll-event #:ns-scroll-reveal
   #:ns-scroll-center #:ns-scroll-snap #:ns-scroll-step #:ns-scroll-offset
   #:ns-word-byte #:ns-word-at #:ns-word-find #:ns-caret-visible #:ns-jump-flash-alpha
   #:ns-hover-word-clear #:ns-hover-word-point #:ns-hover-word-lit
   #:ns-textfield-init #:ns-textfield-set #:ns-textfield-event #:ns-textfield-draw
   #:ns-textarea-init #:ns-textarea-set #:ns-textarea-event #:ns-textarea-draw
   #:ns-tree-init #:ns-tree-row-height #:ns-tree-select #:ns-tree-event #:ns-tree-draw
   #:ns-fuzzy-score
   #:ns-picker-create #:ns-picker-destroy #:ns-picker-open #:ns-picker-query
   #:ns-picker-match-count #:ns-picker-rect #:ns-picker-event #:ns-picker-draw
   #:ns-menu-open #:ns-menu-rect #:ns-menu-event #:ns-menu-draw
   #:ns-menubar-init #:ns-menubar-event #:ns-menubar-draw
   #:ns-confirm-open #:ns-confirm-rect #:ns-confirm-event #:ns-confirm-draw
   #:ns-tabstrip-init #:ns-tabstrip-event #:ns-tabstrip-draw
   #:ns-tabstack-init #:ns-tabstack-open #:ns-tabstack-select #:ns-tabstack-cycle
   #:ns-tabstack-close #:ns-tabstack-active-key #:ns-tabstack-event #:ns-tabstack-draw
   #:ns-toast-show #:ns-toast-rect #:ns-toast-event #:ns-toast-draw
   #:ns-progress-init #:ns-progress-draw
   #:ns-statusbar-height #:ns-statusbar-draw
   #:ns-codeview-init #:ns-codeview-row-height #:ns-codeview-visible #:ns-codeview-reset
   #:ns-codeview-jump #:ns-codeview-event #:ns-codeview-copy #:ns-codeview-draw
   #:ns-image-create #:ns-image-update #:ns-image-destroy #:ns-image-size #:ns-image-draw
   #:ns-color-options-init #:ns-color-options-check #:ns-color-srgb-to-linear
   #:ns-color-luminance-scale #:ns-color-clear-linear #:ns-color-negotiate
   #:ns-app-create-color #:ns-color-output #:ns-color-set-clear
   ;; Markdown
   #:+markdown-max-source+
   #:+markdown-bold+ #:+markdown-italic+ #:+markdown-link+ #:+markdown-code+
   #:+markdown-strike+ #:+markdown-heading+ #:+markdown-quote+
   #:ns-markdown-create #:ns-markdown-destroy #:ns-markdown-set
   #:ns-markdown-height #:ns-markdown-run-count #:ns-markdown-event
   #:ns-markdown-reset #:ns-markdown-draw
   ;; Lisp helpers & live-coding runtime
   #:checked #:with-app #:draw-quad #:draw-text #:measure-text #:theme-color
   #:set-color-options #:color-info #:set-clear-color
   #:set-window-title #:set-theme-color
   #:with-float-traps-masked #:with-frame
   #:*live-app* #:wake-ui #:call-on-ui-thread #:run-live-loop #:stop-live-loop
   ;; Mesh (optional depth-tested 3D pass)
   #:+mesh-max-vertices+ #:+mesh-max-indices+
   #:ns-mesh-vec3 #:ns-mesh-vertex #:ns-mesh-scene
   #:ns-mesh-create #:ns-mesh-destroy #:ns-mesh-pack-normal #:ns-mesh-pack-color
   #:ns-mesh-reset #:ns-mesh-set #:ns-mesh-quad #:ns-mesh-box #:ns-mesh-beam
   #:ns-mesh-draw))
