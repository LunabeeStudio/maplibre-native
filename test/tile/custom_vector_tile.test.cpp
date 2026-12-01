#include <mln/test/util.hpp>
#include <mln/test/fake_file_source.hpp>
#include <mln/style/sources/custom_vector_source.hpp>
#include <mln/tile/custom_vector_tile.hpp>
#include <mln/style/custom_vector_tile_loader.hpp>

#include <mln/util/run_loop.hpp>
#include <mln/map/transform.hpp>
#include <mln/renderer/tile_parameters.hpp>
#include <mln/style/style.hpp>
#include <mln/annotation/annotation_manager.hpp>
#include <mln/renderer/image_manager.hpp>
#include <mln/text/glyph_manager.hpp>
#include <mln/gfx/dynamic_texture_atlas.hpp>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <vector>

using namespace mln;
using namespace mln::style;

class CustomVectorTileTest {
public:
    util::SimpleIdentity uniqueID;
    std::shared_ptr<FileSource> fileSource = std::make_shared<FakeFileSource>();
    TransformState transformState;
    util::RunLoop loop;
    AnnotationManager annotationManager{style};
    std::shared_ptr<ImageManager> imageManager = ImageManager::create();
    std::shared_ptr<GlyphManager> glyphManager = std::make_shared<GlyphManager>();
    gfx::DynamicTextureAtlasPtr dynamicTextureAtlas;

    TileParameters tileParameters;
    style::Style style;

    CustomVectorTileTest()
        : tileParameters{.pixelRatio = 1.0,
                         .debugOptions = MapDebugOptions(),
                         .transformState = transformState,
                         .fileSource = fileSource,
                         .mode = MapMode::Continuous,
                         .annotationManager = annotationManager.makeWeakPtr(),
                         .imageManager = imageManager,
                         .glyphManager = glyphManager,
                         .prefetchZoomDelta = 0,
                         .threadPool = {Scheduler::GetBackground(), uniqueID},
                         .dynamicTextureAtlas = dynamicTextureAtlas},
          style{fileSource, 1, tileParameters.threadPool} {}
};

TEST(CustomVectorTile, InvalidateFailedTile) {
    CustomVectorTileTest test;

    int fetches = 0;
    CustomVectorTileLoader loader([&](const CanonicalTileID&) { fetches++; }, nullptr);
    auto mb = std::make_shared<Mailbox>(*Scheduler::GetCurrent());
    ActorRef<CustomVectorTileLoader> loaderActor(loader, mb);

    CustomVectorTile tile(OverscaledTileID(0, 0, 0), "source", test.tileParameters, loaderActor);

    tile.setNecessity(TileNecessity::Required);
    test.loop.waitForEmpty();
    ASSERT_EQ(1, fetches);

    loader.setTileError(CanonicalTileID(0, 0, 0), std::make_exception_ptr(std::runtime_error("failed")));
    test.loop.waitForEmpty();

    loader.invalidateTile(CanonicalTileID(0, 0, 0));
    test.loop.waitForEmpty();

    // The render source updates the necessity of a changed tile.
    tile.setNecessity(TileNecessity::Required);
    test.loop.waitForEmpty();
    EXPECT_EQ(2, fetches);
}

TEST(CustomVectorTile, InvalidateRegion) {
    CustomVectorTileTest test;

    std::vector<CanonicalTileID> fetched;
    std::vector<CanonicalTileID> cancelled;
    CustomVectorTileLoader loader([&](const CanonicalTileID& tileID) { fetched.push_back(tileID); },
                                  [&](const CanonicalTileID& tileID) { cancelled.push_back(tileID); });
    auto mb = std::make_shared<Mailbox>(*Scheduler::GetCurrent());
    ActorRef<CustomVectorTileLoader> loaderActor(loader, mb);

    // The root tile, every tile at zoom 1, and two tiles at zoom 2.
    std::vector<OverscaledTileID> tileIDs{OverscaledTileID(0, 0, 0), OverscaledTileID(2, 2, 1), OverscaledTileID(2, 1, 1)};
    for (uint32_t y = 0; y < 2; y++) {
        for (uint32_t x = 0; x < 2; x++) {
            tileIDs.emplace_back(1, x, y);
        }
    }
    std::vector<std::unique_ptr<CustomVectorTile>> tiles;
    for (const auto& tileID : tileIDs) {
        tiles.push_back(std::make_unique<CustomVectorTile>(tileID, "source", test.tileParameters, loaderActor));
        tiles.back()->setNecessity(TileNecessity::Required);
    }
    test.loop.waitForEmpty();
    ASSERT_EQ(tileIDs.size(), fetched.size());

    // Cached data would otherwise answer the refetch.
    for (const auto& tile : tiles) {
        loader.setTileData(tile->id.canonical, nullptr, TileDataFormat::MVT);
    }
    test.loop.waitForEmpty();
    fetched.clear();

    // Northeast of the origin, so it intersects the root tile, 1/1/0, and 2/2/1.
    loader.invalidateRegion(LatLngBounds::hull({10, 10}, {20, 20}));
    test.loop.waitForEmpty();

    // The render source updates the necessity of a changed tile.
    for (const auto& tile : tiles) {
        tile->setNecessity(TileNecessity::Required);
    }
    test.loop.waitForEmpty();
    const std::vector<CanonicalTileID> intersecting{
        CanonicalTileID(0, 0, 0), CanonicalTileID(1, 1, 0), CanonicalTileID(2, 2, 1)};
    std::sort(cancelled.begin(), cancelled.end());
    std::sort(fetched.begin(), fetched.end());
    EXPECT_EQ(intersecting, cancelled);
    EXPECT_EQ(intersecting, fetched);
}
