# Metal backend recipes, builds and tests

**New or changed shader**: header `include/mln/shaders/mtl/x.hpp` (specialise `ShaderSource<BuiltIn::X,
gfx::Backend::Type::Metal>` with `name`, entry points, `prelude`, `source`), attribute/texture tables in
`src/mln/shaders/mtl/x.cpp`, both listed in `cmake/metal.cmake` and `bazel/core.bzl`, type added to
`registerTypes` in `RendererBackend::initShaders`. Copy the closest shader (`terrain.hpp` for the
`drawableVector[uboIndex]` pattern, `fill.hpp` for a draped layer). Then `msl-check.py X`.

**Custom layer on Metal**: `style::mtl::CustomLayerRenderParameters`
(`include/mln/style/layers/mtl/custom_layer_render_parameters.hpp`) carries `renderPass`, `encoder`,
`commandBuffer`, `renderPassDesc` and `terrainDepthTexture`, plus the base `projectionMatrix`,
`nearClippedProjectionMatrix` and `terrainExaggeration`. The host tweaker resets pass state and sets the depth
range to the terrain's 3D range when terrain is on. On iOS, `MLNCustomStyleLayer` exposes `commandBuffer` /
`renderPassDesc` in pre-render and `renderEncoder` / `terrainDepthTexture` in render. Build the pipeline lazily
against the pass's actual attachment formats. Cumbly's `TrackLayer` and `SkyLayer` exist only for Android
(Vulkan): an iOS port is new work, and its reference is the Vulkan host in
`platform/android/MapLibreAndroid/src/cpp/style/layers/`.

**Terrain**: non-GL backends use per-tile depth drawables (`render_terrain.cpp`, `!MLN_RENDER_BACKEND_OPENGL`).
`TERRAIN.md` lists Metal items still unverified (symbol occlusion on screen, the exaggeration fix re-run) and the
encode-time cost of terrain. Update its parity table when behaviour changes.

## Builds and tests

- macOS: `cmake --preset macos-metal` (dir `build-macos-metal`), targets `mbgl-test-runner`,
  `mbgl-render-test-runner`, `mbgl-render`; render tests with `metrics/macos-xcode11-release-style.json`.
  `./mln macos build|run --backend metal` runs the GLFW app on Metal.
- iOS: `bazel build //platform/ios:MapLibre.dynamic --compilation_mode=opt --//:renderer=metal`; app and Xcode
  project through `bazel run //platform/ios:xcodeproj` (see `CLAUDE.md`); unit tests
  `bazel test //platform/ios/test:ios_test --//:renderer=metal`; render tests in `render-test/ios`
  (manifest `metrics/ios-metal-render-test-runner-style.json`, ignores `metrics/ignores/platform-ios-metal.json`).
  Simulators are claimed through the `berth` skill. `ios_test` runs without a provisioning profile; the app and
  `RenderTest` need one, even for the simulator. Shader validation crashes in the iOS simulator: use it on the
  macOS runner or a device only (`metal-validate`).
- Docs: `docs/mdbook/src/platforms/ios/` (`ios-rendering-backends.md`, `ios-tests.md`, `dev-apps.md`),
  `docs/mdbook/src/platforms/macos/README.md`, `docs/mdbook/src/design/coordinate-system.md` (read it before a
  clip-space or depth bug), `docs/mdbook/src/profiling/tracy-profiling.md` (no GPU zones on Metal).
