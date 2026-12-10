# Metal backend map

Paths are relative to the maplibre-native fork root (`MLN_REPO` when it is elsewhere).

| File (`src/mln/mtl/`) | Owns |
|---|---|
| `renderer_backend.cpp` | device, queue, feature flags (base vertex/instance: Apple3, memoryless: Apple2), `initShaders` |
| `context.cpp` | buffers, run-time MSL compile, textures/samplers, UBOs, tile clipping masks, `makeDepthStencilState` |
| `render_pass.cpp` | render encoder from the renderable's descriptor; caches buffers, textures, pipeline, depth-stencil, cull, winding, scissor; depth range via `setViewport` znear/zfar; debug groups |
| `command_encoder.cpp` | `present()`, debug-group stack replayed into each pass |
| `upload_pass.cpp`, `texture2d.cpp` | vertex/index buffers (no blit encoder), textures by CPU `replaceRegion`, pixel-format map |
| `drawable.cpp` (`drawable_impl.hpp`) | the draw: `uboIndex` bytes, attributes, textures, UBOs, cull/winding, pipeline, 2D depth-stencil, `drawIndexedPrimitives` |
| `layer_group.cpp`, `tile_layer_group.cpp` | per-layer UBO binding and 3D depth-stencil state |
| `buffer_resource.cpp`, `uniform_buffer.cpp` | MTLBuffer or `set*Bytes` under 4 KB; UBO bind per stage |
| `offscreen_texture.cpp` | render targets (terrain drape, hillshade prepare); commits without waiting |

Platform glue: `platform/ios/src/MLNMapView+Metal.mm`, `platform/macos/src/MLNMapView+Metal.mm`,
`platform/darwin/src/MLNBackendResource.{h,mm}`, `platform/default/src/mln/mtl/headless_backend.cpp`,
`platform/glfw/metal_backend.mm`. Platform interface: `include/mln/mtl/renderable_resource.hpp`.
Shader plumbing: `include/mln/shaders/mtl/{common,shader_group,shader_program}.hpp`,
`src/mln/shaders/mtl/shader_program.cpp` (pipelines, cached by hash of colour mode, vertex layout and attachment
formats, labelled `<ShaderName>#<hash>`).

**Binding model** (one `[[buffer(N)]]` index space per stage): `idGlobalPaintParamsUBO` = 0, `idGlobalUBOIndex`
= 1 (the per-draw `uboIndex`, pushed with `set*Bytes`), then `idDrawableReservedVertexOnlyUBO` /
`FragmentOnlyUBO`, then the layer's UBO ids, then vertex attribute buffers after all UBOs
(`AttributeInfo{..., <Shader>UBOCount + n, ...}` in `src/mln/shaders/mtl/*.cpp`). With `MLN_UBO_CONSOLIDATION`,
per-drawable UBOs are one array read as `drawableVector[uboIndex]`. Textures and samplers bind by `TextureInfo`
location to **both** stages. A missing attribute is bound to a shared 32-byte empty buffer.
