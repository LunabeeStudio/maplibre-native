# Vulkan backend map

Paths are relative to the maplibre-native fork root (`MLN_REPO` when it is elsewhere).

| File (`src/mln/vulkan/`) | Owns |
|---|---|
| `renderer_backend.cpp` | instance, debug messenger, device, VMA, shader registration (`initShaders`) |
| `context.cpp` | frame resources, deletion queues, descriptor and pipeline layouts, acquire/submit/present |
| `descriptor_set.cpp` | growable pools, one set per frame in flight, dirty tracking |
| `pipeline.cpp` | `PipelineInfo`: gfx state to vk enums, dynamic state, pipeline hash |
| `renderable_resource.cpp` | swapchain, surface render pass, framebuffers, Android pre-transform |
| `offscreen_texture.cpp` | offscreen render targets (terrain drape, hillshade prepare) |
| `drawable.cpp` | vertex bindings, descriptor binding, push constants, the draw call |
| `layer_group.cpp`, `tile_layer_group.cpp` | per-layer UBO binding, 3D depth mode |
| `texture2d.cpp`, `buffer_resource.cpp`, `uniform_buffer.cpp` | images, samplers, VMA buffers, UBO/SSBO |

Platform glue: `platform/android/MapLibreAndroid/src/cpp/android_vulkan_renderer_backend.cpp`,
`platform/glfw/glfw_vulkan_backend.cpp`, `platform/default/src/mln/vulkan/headless_backend.cpp`.
Shader plumbing: `src/mln/shaders/vulkan/shader_program.cpp`, `include/mln/shaders/vulkan/{common,shader_group}.hpp`.

**Descriptor sets** (index = `DescriptorSetType`, macros in `include/mln/shaders/vulkan/common.hpp`):
0 global UBOs (paint params, platform params), 1 layer (SSBO arrays of per-drawable UBOs first, then layer UBOs),
2 per-drawable uniforms, 3 textures. Push constants are 32 bytes: `ubo_index` at offset 0, `drape_tile` at offset 16.
Pipelines are created lazily in `ShaderProgram::getPipeline`, keyed by `PipelineInfo::hash()`, which includes the
render pass: drawing the same drawable into a second target builds a second pipeline.

## Project docs

The MapLibre Native book lives in `docs/mdbook/src/` (published at maplibre.org/maplibre-native/docs/book). It has
no page on Vulkan internals, validation or GPU debugging: the `vulkan-*` skills and `TERRAIN.md` cover those. Read from it:

- `design/coordinate-system.md`: world, tile and device coordinates, and the matrices between them. Read it before
  reasoning about a clip-space or depth bug.
- `design/android-map-rendering-data-flow.md`: which thread does what between the Java view and the render thread.
- `platforms/android/android-tests.md` and `render-tests.md`: the render-test app on a device, and the desktop runner.
- `profiling/tracy-profiling.md`: Tracy. On Vulkan only CPU zones and the frame mark exist, GPU zones are GL-only.
