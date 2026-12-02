(in-package #:infinity-ui)

;;; CFFI bindings for include/nitrostack_color.h. Loaded after ffi.lisp.

(defconstant +hdr-off+ 0)
(defconstant +hdr-auto+ 1)
(defconstant +hdr-required+ 2)
(defconstant +sdr-white-default-nits+ 203.0f0)
(defconstant +scrgb-reference-nits+ 80.0f0)

(cffi:defcstruct ns-color-options
  (:hdr :uint32)
  (:sdr-white-nits :float)
  (:clear-color (:struct ns-color)))

(cffi:defcstruct ns-color-info
  (:hdr :uint32)
  (:composition :uint32)
  (:sdr-white-nits :float)
  (:luminance-scale :float)
  (:clear-linear :float :count 4))

(defns ("ns_color_options_init" ns-color-options-init) :void (options :pointer))
(defns ("ns_color_options_check" ns-color-options-check) :int (options :pointer))
(defns ("ns_color_srgb_to_linear" ns-color-srgb-to-linear) :float (encoded :uint8))
(defns ("ns_color_luminance_scale" ns-color-luminance-scale) :float
  (hdr :uint32) (sdr-white-nits :float))
(defns ("ns_color_clear_linear" ns-color-clear-linear) :int
  (options :pointer) (hdr :uint32) (out :pointer))
(defns ("ns_color_negotiate" ns-color-negotiate) :int
  (request :uint32) (hdr-supported :uint32) (hdr :pointer))
(defns ("ns_app_create_color" ns-app-create-color) :pointer
  (options :pointer) (color :pointer))
(defns ("ns_color_output" ns-color-output) :int (app :pointer) (out :pointer))
(defns ("ns_color_set_clear" ns-color-set-clear) :int (app :pointer) (clear-color :pointer))

(defun set-color-options (options &key hdr sdr-white-nits clear-color)
  "Fill a foreign ns-color-options previously passed to ns-color-options-init.
CLEAR-COLOR is a list (r g b a) of sRGB bytes."
  (when hdr
    (setf (cffi:foreign-slot-value options '(:struct ns-color-options) :hdr) hdr))
  (when sdr-white-nits
    (setf (cffi:foreign-slot-value options '(:struct ns-color-options) :sdr-white-nits)
          (float sdr-white-nits 1.0f0)))
  (when clear-color
    (destructuring-bind (r g b a) clear-color
      (let ((slot (cffi:foreign-slot-pointer options '(:struct ns-color-options) :clear-color)))
        (setf (cffi:foreign-slot-value slot '(:struct ns-color) :r) r
              (cffi:foreign-slot-value slot '(:struct ns-color) :g) g
              (cffi:foreign-slot-value slot '(:struct ns-color) :b) b
              (cffi:foreign-slot-value slot '(:struct ns-color) :a) a))))
  options)

(defun color-info (app)
  "Return (values hdr composition sdr-white-nits luminance-scale clear-linear-list)."
  (cffi:with-foreign-object (info '(:struct ns-color-info))
    (checked (ns-color-output app info) app)
    (let ((linear (cffi:foreign-slot-pointer info '(:struct ns-color-info) :clear-linear)))
      (values (cffi:foreign-slot-value info '(:struct ns-color-info) :hdr)
              (cffi:foreign-slot-value info '(:struct ns-color-info) :composition)
              (cffi:foreign-slot-value info '(:struct ns-color-info) :sdr-white-nits)
              (cffi:foreign-slot-value info '(:struct ns-color-info) :luminance-scale)
              (loop for i below 4 collect (cffi:mem-aref linear :float i))))))

(defun set-clear-color (app r g b &optional (a 255))
  "Update the window clear color live (sRGB bytes; a=0 selects NS_THEME_BACKGROUND)."
  (cffi:with-foreign-object (col '(:struct ns-color))
    (setf (cffi:foreign-slot-value col '(:struct ns-color) :r) r
          (cffi:foreign-slot-value col '(:struct ns-color) :g) g
          (cffi:foreign-slot-value col '(:struct ns-color) :b) b
          (cffi:foreign-slot-value col '(:struct ns-color) :a) a)
    (checked (ns-color-set-clear app col) app)))
