---
name: metal-backend
description: Map and conventions of the Metal backend of Lunabee's MapLibre Native fork (branch cumbly), and which metal-* skill or reference answers which question. Load before changing, reviewing or debugging src/mln/mtl, include/mln/mtl, the Metal shaders (include/mln/shaders/mtl, src/mln/shaders/mtl), cmake/metal.cmake, the iOS/macOS Metal glue (MLNMapView+Metal.mm, MLNBackendResource, headless and GLFW Metal backends), Metal custom layers (MLNCustomStyleLayer), or when porting GL or Vulkan-only code to Metal, and when the iOS or macOS Metal build renders wrong, asserts in validation or fails to compile a shader.
---

# Metal backend

Goal of the branch: the Cumbly 3D terrain map on Metal on iOS. OpenGL is the reference: "correct" means "matches GL,
which matches maplibre-gl-js", and when they disagree the GL shader in `shaders/*.glsl` is the specification of the
intended picture. Read `TERRAIN.md` (parity table, Metal rows) before touching terrain.

Metal code that compiles is routinely wrong: shaders compile at run time, metal-cpp renames every API, and recall
mixes Metal 2, 3 and 4. A change is finished when every name you wrote is in the SDK and available on iOS 16.0 /
macOS 14.3, `msl-check.py` adds no failure, API and shader validation report nothing new on the tests and screens it
affects, and the frame is right.

## Where to look

| Symptom or question | Go to |
| --- | --- |
| A Metal class, method, enum, MSL builtin or attribute you would otherwise recall; its availability; a GPU-family limit | `metal-spec-lookup` skill |
| A shader that may not compile; a validation assertion; proving a change is clean on macOS or iOS | `metal-validate` skill |
| Validation is quiet but the frame is black, flipped, missing a draw, wrong depth or blending | the conventions below first, then `TERRAIN.md`, then `metal-capture` |
| Which file owns device, buffers, encoders, pipelines, offscreen targets; the `[[buffer(N)]]` binding model | `references/map.md` |
| Adding or changing a shader; a Metal custom layer; terrain; macOS and iOS build and test commands; mdbook pages | `references/recipes.md` |
| Claiming an iOS simulator | the `berth` skill (`berth claim --ios`) |

## What this backend is

- **metal-cpp** (`vendor/metal-cpp`), not Objective-C: `MTL::`, `NS::`, `CA::`; Objective-C++ only in the platform
  glue. Cocoa ownership: `NS::TransferPtr` for what `new*`/`alloc`/`copy` return, `NS::RetainPtr` for autoreleased
  objects kept past the pool; objects live in `NS::SharedPtr` aliases (`include/mln/mtl/mtl_fwd.hpp`). A per-frame
  autorelease pool exists only with `MLN_CREATE_AUTORELEASEPOOL`.
- **Classic Metal**: no `MTL4*`, argument buffers or residency sets. One device, one queue, one render command
  encoder per pass, `set*Buffer`/`set*Bytes`/`set*Texture` binds.
- **MSL 2.4**, compiled at run time with fast math (`Context::createProgram`): source = `shaders::prelude` + the
  shader's prelude + its source, plus defines (`DEVICE_PIXEL_RATIO`, `HAS_UNIFORM_u_*`). A syntax error is a run-time
  "compile failed" log and `assert(false)`, not a build error.
- **No MSAA**. Surface: `MTKView`, `BGRA8Unorm`, `Depth32Float_Stencil8`. Offscreen: RGBA, separate `Depth32Float` +
  `Stencil8`, memoryless when Apple2 is supported; `Depth32Float_Stencil8` and private storage on the simulator.
- **No in-flight frame semaphore**: overlap is safe only because `BufferResource::update` allocates a new `MTLBuffer`
  instead of writing in place. Keep it that way or add real synchronisation.

## Conventions that bite

Check these first when a frame is wrong.

- **Clip z**: matrices are GL convention (z in -1..1), Metal clips to 0..1. Terrain, drape/RTT, terrain-clip and
  depth-pass matrices are remapped with `matrix::remapClipZToUnitRange` (`util/mat4.hpp`) under
  `#if !MLN_RENDER_BACKEND_OPENGL`; shaders do not remap. 2D layers rely on the viewport depth range
  (`RenderPass` applies `DepthMode.range` through `setViewport`; `makeDepthStencilState` ignores it). A new 3D draw
  path that skips the remap is clipped or z-fights.
- **Y and V**: Metal NDC is y-up like GL, textures are top-left. The drape is stored upright: do not flip V in
  `include/mln/shaders/mtl/terrain.hpp`; depth-texture lookups do flip V on Metal.
- **Cull and winding are per drawable** (`drawable.cpp`); a pass starts at `CullModeNone` / clockwise, the clip mask
  forces `CullModeNone`.
- **Depth-stencil state** applies only to attachments that have a texture. 2D drawables cache it and rebuild on a
  stencil reference change; 3D drawables get it from the layer group. `LayerGroup::render` sets the stencil reference
  on the encoder directly, bypassing the `RenderPass` cache: a stale-state suspect.
- **UBO structs are shared by every backend** (`include/mln/shaders/*_ubo.hpp`, `alignas(16)`): a layout change edits
  the GL, Metal, Vulkan and WebGPU shaders together. MSL `float3` is 16 bytes: use `packed_float3` or pad as the
  existing structs do.
- **Source lists are duplicated**: a new Metal file goes in `cmake/metal.cmake` and `bazel/core.bzl`
  (`MLN_DRAWABLES_MTL_SOURCE` / `_HEADERS`). iOS builds with Bazel: forgetting `core.bzl` breaks only iOS.
- **Simulator is not the device**: other depth formats and storage, no memoryless, the Mac's GPU; shader validation
  crashes there. Final proof is a device, or at least the simulator plus the macOS runner.
- **Offscreen is not the surface**: drape and hillshade passes have their own descriptor, formats and store actions
  (depth `DontCare`). Code that assumes the `MTKView` drawable breaks there.
- **Lifetime**: keep an object's `NS::SharedPtr` alive until the command buffer that uses it completes, or rely on
  the replace-on-update buffers. API validation reports a use-after-free only when it sees the release.

## Working rules

- State the scope before editing and keep to it.
- One Cumbly change per commit: `ios:` for darwin glue, `metal:` for the backend, `core:` for shared code. Shared
  core changes affect Android too: build the `vulkan` Android flavor or say you did not.
- Never commit local debugging switches: `EnableMetalCapture` in `renderer_impl.cpp`, a raised language version,
  `setEnableLogging`, command-buffer error options.
- Report what you ran and what it printed. If a step could not run (no device, no simulator, sandbox), say which one
  and what remains unverified.
