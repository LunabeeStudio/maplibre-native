#include <mln/test/util.hpp>
#include <mln/test/stub_file_source.hpp>
#include <mln/test/map_adapter.hpp>

#include <mln/gfx/headless_frontend.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/map_options.hpp>
#include <mln/map/mode.hpp>
#include <mln/style/style.hpp>
#include <mln/util/image.hpp>
#include <mln/util/run_loop.hpp>

#include <chrono>
#include <cstdio>
#include <set>
#include <string>
#include <thread>

using namespace mln;

namespace {

std::string makeFlatDEMTile() {
    constexpr uint32_t size = 64;
    PremultipliedImage image({size, size});
    for (uint32_t i = 0; i < size * size; ++i) {
        uint8_t* px = image.data.get() + i * 4;
        px[0] = 1;
        px[1] = 173;
        px[2] = 176;
        px[3] = 255;
    }
    return encodePNG(image);
}

constexpr auto style = R"STYLE({
  "version": 8,
  "sources": {
    "vector": {"type": "vector", "tiles": ["http://example.com/vector/{z}-{x}-{y}.pbf"]},
    "dem": {
      "type": "raster-dem",
      "tiles": ["http://example.com/dem/{z}-{x}-{y}.png"],
      "encoding": "mapbox",
      "tileSize": 512,
      "maxzoom": 14
    }
  },
  "layers": [
    {"id": "vector", "type": "fill", "source": "vector", "source-layer": "land"},
    {"id": "shade", "type": "hillshade", "source": "dem"}
  ]
})STYLE";

uint8_t zoomFromURL(const std::string& url) {
    const size_t slash = url.rfind('/');
    unsigned z = 0, x = 0, y = 0;
    std::sscanf(url.c_str() + slash + 1, "%u-%u-%u", &z, &x, &y);
    return static_cast<uint8_t>(z);
}

// A flat map with a vector source and a raster-dem source behind a stub file source that records
// the tile zoom each one is asked for.
class TileZoomHysteresisTest {
public:
    explicit TileZoomHysteresisTest(double margin)
        : fileSource(std::make_shared<StubFileSource>(ResourceOptions::Default(), ClientOptions())),
          demTile(makeFlatDEMTile()),
          frontend({800, 800}, 1),
          map(frontend,
              MapObserver::nullObserver(),
              fileSource,
              MapOptions().withMapMode(MapMode::Static).withSize(frontend.getSize())) {
        fileSource->tileResponse = [this](const Resource& resource) {
            Response res;
            if (resource.url.find("/vector/") != std::string::npos) {
                vectorZooms.insert(zoomFromURL(resource.url));
                res.noContent = true;
            } else {
                demZooms.insert(zoomFromURL(resource.url));
                res.data = std::make_shared<std::string>(demTile);
            }
            return res;
        };
        map.setTileZoomHysteresis(margin);
        map.getStyle().loadJSON(style);
    }

    // Moves to `zoom` and returns the tile zooms the vector source asked for there, which are
    // none when it keeps the tiles it already holds.
    std::set<uint8_t> vectorZoomsAt(double zoom) {
        vectorZooms.clear();
        renderAt(zoom);
        return vectorZooms;
    }

    std::set<uint8_t> demZoomsAt(double zoom) {
        demZooms.clear();
        renderAt(zoom);
        return demZooms;
    }

    void renderAt(double zoom) {
        map.jumpTo(CameraOptions().withCenter(LatLng{45.85, 6.3}).withZoom(zoom));
        for (int i = 0; i < 5; ++i) {
            loop.runOnce();
            frontend.render(map);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }

    util::RunLoop loop;
    std::shared_ptr<StubFileSource> fileSource;
    std::string demTile;
    HeadlessFrontend frontend;
    MapAdapter map;
    std::set<uint8_t> vectorZooms;
    std::set<uint8_t> demZooms;
};

using Zooms = std::set<uint8_t>;

} // namespace

TEST(TileZoomHysteresis, DefaultsToZero) {
    TileZoomHysteresisTest test(0.0);
    EXPECT_EQ(0.0, test.map.getTileZoomHysteresis());
}

TEST(TileZoomHysteresis, VectorKeepsItsLevelBelowTheWholeNumberWithinTheMargin) {
    TileZoomHysteresisTest test(0.25);
    EXPECT_EQ(Zooms({11}), test.vectorZoomsAt(11.03));
    EXPECT_EQ(Zooms(), test.vectorZoomsAt(10.97));
}

TEST(TileZoomHysteresis, VectorSwitchesLevelPastTheMargin) {
    TileZoomHysteresisTest test(0.25);
    EXPECT_EQ(Zooms({11}), test.vectorZoomsAt(11.03));
    EXPECT_EQ(Zooms(), test.vectorZoomsAt(10.97));
    EXPECT_EQ(Zooms({10}), test.vectorZoomsAt(10.70));
}

TEST(TileZoomHysteresis, VectorKeepsItsLevelAboveTheWholeNumberWithinTheMargin) {
    TileZoomHysteresisTest test(0.25);
    EXPECT_EQ(Zooms({10}), test.vectorZoomsAt(10.97));
    EXPECT_EQ(Zooms(), test.vectorZoomsAt(11.03));
    EXPECT_EQ(Zooms({11}), test.vectorZoomsAt(11.30));
}

TEST(TileZoomHysteresis, WithoutMarginVectorSwitchesAtTheWholeNumber) {
    TileZoomHysteresisTest test(0.0);
    EXPECT_EQ(Zooms({11}), test.vectorZoomsAt(11.03));
    EXPECT_EQ(Zooms({10}), test.vectorZoomsAt(10.97));
}

TEST(TileZoomHysteresis, RasterDemIgnoresTheMargin) {
    TileZoomHysteresisTest test(0.25);
    EXPECT_EQ(Zooms({12}), test.demZoomsAt(11.55));
    EXPECT_EQ(Zooms({11}), test.demZoomsAt(11.45));
}
