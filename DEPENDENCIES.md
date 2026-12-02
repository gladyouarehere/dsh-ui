# Build dependencies

Linux: GCC or Clang with C17, Make, pkg-config and system SDL3 ≥3.2 (development headers and SDL_gpu runtime). `pkg-config --atleast-version=3.2 sdl3` checks the version. Running the demo requires a display and an SDL_gpu-capable driver. The build must not download dependencies.

`glslangValidator` from glslang regenerates SPIR-V, not needed to consume committed blobs. Debug/test builds need the compiler's AddressSanitizer and UndefinedBehaviorSanitizer runtimes. Python 3 runs the routing test; Hyprland smokes also require `hyprctl`.

Only the optional Windows milestone needs a Windows cross compiler, the retained SDL3 3.4.14 devel package, `spirv-cross` and `dxc` for DXIL. Ask before installing the shader tools. No Zig toolchain or vendored Linux SDL/Vulkan build is needed for the C port.
