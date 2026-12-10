# Vulkan backend recipes

**New or changed shader**: header in `include/mln/shaders/vulkan/x.hpp` (specialise `ShaderSource<BuiltIn::X,
gfx::Backend::Type::Vulkan>`), array definitions in `src/mln/shaders/vulkan/x.cpp`, both listed in
`cmake/vulkan.cmake`, type added to `registerTypes` in `RendererBackend::initShaders`. Copy the closest existing
shader (`terrain.hpp` for SSBO + push constant, `fill.hpp` for a draped layer). Vulkan is not built by Bazel, so
`bazel/core.bzl` only changes for files shared with other backends.

**Custom layer on Vulkan**: host code receives `style::vulkan::CustomLayerRenderParameters` (device, dispatcher,
render pass, command buffer, pre-rotation, `sampleCount`, `extent`, `minDepth`/`maxDepth`). The render pass is only
known at `render()`, so create the pipeline there on first use, one per render pass and sample count: the surface
pass is 4x MSAA and the drape and offscreen passes are not. Cumbly's `TrackLayer` and `SkyLayer`
(`platform/android/MapLibreAndroid/src/cpp/style/layers/{track,sky}_layer_vulkan.cpp`) are the working references,
with the shared helpers in `custom_layer_vk.hpp` (run-time GLSL compile, host-visible buffers, pipeline per render pass
and sample count, deferred destruction); upstream's minimal one is `platform/android/src/example_vulkan_custom_layer.cpp`.

**Terrain**: non-GL backends use per-tile depth drawables (`render_terrain.cpp`, `!MLN_RENDER_BACKEND_OPENGL`);
the instanced depth pass is GL-only by design. Update the parity table in `TERRAIN.md` when behaviour changes.
