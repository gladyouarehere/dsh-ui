(in-package #:infinity-ui)

;;; CFFI bindings for src/gpu/mesh.h: the optional depth-tested 3D pass under
;;; the 2D overlay. Every struct travels by pointer; no groveller needed.

(defconstant +mesh-max-vertices+ 4096)
(defconstant +mesh-max-indices+ 6144)

(cffi:defcstruct ns-mesh-vec3
  (:x :float) (:y :float) (:z :float))

(cffi:defcstruct ns-mesh-vertex
  (:x :float) (:y :float) (:z :float)
  (:normal :uint32) (:color :uint32))

(cffi:defcstruct ns-mesh-scene
  (:view-projection :float :count 16)
  (:params :float :count 4))

(defns ("ns_mesh_create" ns-mesh-create) :pointer (app :pointer))
(defns ("ns_mesh_destroy" ns-mesh-destroy) :void (app :pointer) (mesh :pointer))
(defns ("ns_mesh_pack_normal" ns-mesh-pack-normal) :uint32 (n :pointer))
(defns ("ns_mesh_pack_color" ns-mesh-pack-color) :uint32 (color :pointer))
(defns ("ns_mesh_reset" ns-mesh-reset) :void (mesh :pointer))
(defns ("ns_mesh_set" ns-mesh-set) :int
  (mesh :pointer) (vertices :pointer) (vertex-count :size) (indices :pointer) (index-count :size))
(defns ("ns_mesh_quad" ns-mesh-quad) :int
  (mesh :pointer) (center :pointer) (u :pointer) (v :pointer)
  (normal :pointer) (color :pointer))
(defns ("ns_mesh_box" ns-mesh-box) :int
  (mesh :pointer) (center :pointer) (half :pointer) (color :pointer))
(defns ("ns_mesh_beam" ns-mesh-beam) :int
  (mesh :pointer) (a :pointer) (b :pointer) (radius :float) (color :pointer))
(defns ("ns_mesh_draw" ns-mesh-draw) :int
  (app :pointer) (mesh :pointer) (scene :pointer))
