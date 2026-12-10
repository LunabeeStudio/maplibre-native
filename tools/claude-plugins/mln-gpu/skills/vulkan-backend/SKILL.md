---
name: vulkan-backend
description: Map and conventions of the Vulkan backend of Lunabee's MapLibre Native fork (branch cumbly), and which vulkan-* skill or reference answers which question. Load before changing, reviewing or debugging src/mln/vulkan, include/mln/vulkan, the Vulkan shaders (include/mln/shaders/vulkan, src/mln/shaders/vulkan), cmake/vulkan.cmake, the Android or GLFW Vulkan surface code, Vulkan custom layers (TrackLayer, SkyLayer, custom_layer_vk.hpp), or when porting GL-only code to Vulkan, and when the vulkan flavor renders wrong.
---

# Vulkan backend

Goal of the branch: the Cumbly 3D terrain map on Vulkan on Android. OpenGL is the reference: "correct" means
"matches GL, which matches maplibre-gl-js", and when they disagree the GL shader in `shaders/*.glsl` is the
specification of the intended picture. Read `TERRAIN.md` (parity table, Vulkan sections) before touching terrain.

Vulkan code that compiles is routinely wrong. A change is finished when the registry has every name you wrote, the
validation layer reports nothing new from the code you touched, and the frame is right on the screens it affects.

## Where to look

| Symptom or question | Go to |
| --- | --- |
| A struct, command, enum or extension you would otherwise recall; is it in Vulkan 1.0 | `vulkan-spec-lookup` skill |
| A `VUID-...` or "Validation Error" in a log; proving a change is quiet; the base-commit baseline | `vulkan-validate` skill, then `vulkan-spec-lookup` for the VUID text |
| Validation is quiet but the frame is black, flipped, missing a draw, wrong depth or blending | the conventions below first, then `TERRAIN.md` symptom tables, then `vulkan-capture` |
| Which file owns instance, frames, descriptors, pipelines, swapchain, offscreen targets; descriptor set and push-constant layout | `references/map.md` |
| A clip-space, depth or thread question; which mdbook page to read | `references/map.md` (Project docs) |
| Adding or changing a shader; writing a Vulkan custom layer; terrain draw paths | `references/recipes.md` |
| Missing host tool (SDK, glslang, gfxrecon) | `scripts/vulkan-doctor.sh` (`--fix` only when the user asked) |

## What this backend is

- **Vulkan 1.0, SPIR-V 1.0**, device extension `VK_KHR_swapchain` only (plus portability on Apple): render passes
  and framebuffers, `VkImageMemoryBarrier`, classic descriptor sets. Sync2, dynamic rendering and other 1.1+ features
  are outside the baseline.
- **vulkan-hpp** with a dynamic dispatcher: every call takes `backend.getDispatcher()` last, objects are
  `vk::Unique*`. **VMA** owns all buffer and image memory.
- **MSAA**: the surface render pass is 4x (falls back to 1 when the device lacks it), resolved into the swapchain
  image. Offscreen (drape, hillshade) and headless passes are 1 sample. The sample count and the render pass are
  part of the pipeline hash: the same drawable drawn into a second target builds a second pipeline.
- **Shaders** are GLSL 450 strings in C++ headers, compiled by glslang at run time: a syntax error is a run-time
  `Event::Shader` log, not a build error.

## Conventions that bite

These differ from GL and from a generic Vulkan sample. Check them first when a frame is wrong.

- **Y flip is in the shader**: `applySurfaceTransform` in `include/mln/shaders/vulkan/common.hpp` negates
  `gl_Position.y`, and skips it while drawing into a drape target (`drape_tile.w != 0`). The viewport is not
  flipped. A vertex shader that writes `gl_Position` without calling it draws upside down.
- **Front face is not inverted** for that flip (`pipeline.cpp`): reason about winding and culling per shader.
- **Clip z**: matrices are GL convention (z in -1..1). Only terrain and drape matrices are remapped to 0..1, under
  `!MLN_RENDER_BACKEND_OPENGL`; `unpack_depth` in `common.hpp` undoes it for symbol occlusion.
  `PipelineInfo::setDepthMode` ignores `DepthMode.range`.
- **Android pre-rotation**: the swapchain uses `preTransform = currentTransform`, so the image is in the panel's
  native orientation. Rotation reaches shaders through `GlobalPlatformParamsUBO` and `USE_SURFACE_TRANSFORM`, and
  custom layers through `screenPreRotationRadiansClockwise`. Test portrait and landscape.
- **Textures bind by texture-id slot**, not declaration order (`descriptor_set.cpp`): the shader's `binding` must
  equal the id used on the C++ side.
- **UBO structs are shared by every backend** (`include/mln/shaders/*_ubo.hpp`, `alignas(16)`, size asserts): a
  layout change edits the GL, Metal, Vulkan and WebGPU shaders together, and `std140` padding must match the C++
  struct byte for byte.
- **Global set changes per render target are ignored**: per-target data travels in push constants (`drape_tile`).
- **Offscreen is not the surface**: code that casts the current renderable to `SurfaceRenderableResource` breaks in
  drape and hillshade passes.
- **Release through `Context::enqueueDeletion`** anything the GPU may still use; it runs once the frame that used it
  has finished. Destroying it directly is a use-after-free the validation layer reports.

## Working rules

- State the scope before editing ("only `offscreen_texture.cpp` and the terrain shader") and keep to it.
- One Cumbly change per commit, subject `vulkan: lowercase summary` (see `CLAUDE.md`).
- Report what you ran and what it printed. If a step could not run (no device, no SDK), say which one and what
  remains unverified.
