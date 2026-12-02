;;;; Headless SBCL/CFFI smoke for include/nitrostack_color.h.

(require :asdf)
(asdf:load-asd (truename (merge-pathnames "../infinity-ui.asd" *load-truename*)))
(asdf:load-system :infinity-ui)

(iui:load-library)
(assert (= (iui:ns-api-version) iui:+api-version+))

(cffi:with-foreign-object (options '(:struct iui::ns-color-options))
  (iui::ns-color-options-init options)
  (assert (= (cffi:foreign-slot-value options '(:struct iui::ns-color-options) :hdr)
             iui::+hdr-off+))
  (assert (= (cffi:foreign-slot-value options '(:struct iui::ns-color-options) :sdr-white-nits)
             iui::+sdr-white-default-nits+))
  (iui::checked (iui::ns-color-options-check options))

  ;; SDR white and HDR clear conversion follow Zig's scRGB rule (nits / 80).
  (iui::set-color-options options :hdr iui::+hdr-auto+
                                  :sdr-white-nits 203.0f0
                                  :clear-color '(255 255 255 255))
  (cffi:with-foreign-object (clear :float 4)
    (iui::checked (iui::ns-color-clear-linear options 1 clear))
    (assert (< (abs (- (cffi:mem-aref clear :float 0)
                       (/ iui::+sdr-white-default-nits+ iui::+scrgb-reference-nits+)))
               1e-5))
    (assert (= (cffi:mem-aref clear :float 3) 1.0f0)))
  (assert (< (abs (- (iui::ns-color-luminance-scale 1 400.0f0) 5.0f0)) 1e-5))
  (assert (= (iui::ns-color-luminance-scale 0 203.0f0) 1.0f0))
  (assert (eql (iui::ns-color-srgb-to-linear 0) 0.0f0))
  (assert (eql (iui::ns-color-srgb-to-linear 255) 1.0f0))

  ;; Required HDR must never silently fall back to SDR.
  (cffi:with-foreign-object (hdr :uint32)
    (iui::checked (iui::ns-color-negotiate iui::+hdr-required+ 1 hdr))
    (assert (= (cffi:mem-ref hdr :uint32) 1))
    (assert (= (iui::ns-color-negotiate iui::+hdr-required+ 0 hdr) iui:+error+))
    (iui::checked (iui::ns-color-negotiate iui::+hdr-auto+ 0 hdr))
    (assert (= (cffi:mem-ref hdr :uint32) 0))))

(format t "PASS: CFFI color/HDR bindings~%")
(sb-ext:exit :code 0)
