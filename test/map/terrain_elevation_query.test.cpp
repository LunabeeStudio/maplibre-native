#include <mln/test/util.hpp>

#include <mln/map/terrain_elevation_query.hpp>
#include <mln/storage/file_source.hpp>
#include <mln/storage/resource.hpp>
#include <mln/storage/response.hpp>
#include <mln/util/async_request.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/io.hpp>
#include <mln/util/run_loop.hpp>

#include <atomic>
#include <chrono>
#include <cmath>
#include <future>
#include <mutex>
#include <numbers>
#include <stdexcept>

using namespace mln;
using namespace std::chrono_literals;

namespace {

constexpr const char* urlTemplate = "https://tiles.example.com/{z}/{x}/{y}.png";
constexpr uint8_t zoom = 12;
// The fixture tile: 8x8 terrarium pixels, height(px, py) = 1234.5 + 40 * px + 90 * py meters.
constexpr int32_t fixtureSize = 8;
constexpr uint32_t fixtureX = 2117;
constexpr uint32_t fixtureY = 1493;

double fixtureHeight(double px, double py) {
    return 1234.5 + 40.0 * px + 90.0 * py;
}

// The coordinate at fractional pixel (px, py) of a tile, the inverse of Web Mercator.
LatLng coordinateAt(uint32_t tileX, uint32_t tileY, double px, double py) {
    const double scale = double(1 << zoom);
    const double worldX = tileX + px / fixtureSize;
    const double worldY = tileY + py / fixtureSize;
    const double longitude = worldX / scale * 360.0 - 180.0;
    const double latitude = std::atan(std::sinh(std::numbers::pi * (1.0 - 2.0 * worldY / scale))) * 180.0 /
                            std::numbers::pi;
    return {latitude, longitude};
}

// The coordinate at the centre of fixture pixel (px, py), where the height is exactly the pixel's.
LatLng pixelCentre(int px, int py) {
    return coordinateAt(fixtureX, fixtureY, px + 0.5, py + 0.5);
}

/// A file source that answers from a script, on the run loop of the thread that asks, as the
/// default ones do. It records what it was asked.
class ScriptedFileSource : public FileSource {
public:
    using Script = std::function<std::optional<Response>(const Resource&)>;

    explicit ScriptedFileSource(Script script_)
        : script(std::move(script_)) {}

    std::unique_ptr<AsyncRequest> request(const Resource& resource, Callback callback) override {
        {
            std::scoped_lock lock(mutex);
            resources.push_back(resource);
        }
        auto request = std::make_unique<Request>();
        if (auto response = script(resource)) {
            util::RunLoop::Get()->invoke([cancelled = request->cancelled, callback, response = *response] {
                if (!*cancelled) callback(response);
            });
        }
        return request;
    }

    bool canRequest(const Resource&) const override { return true; }
    void setResourceOptions(ResourceOptions) override {}
    ResourceOptions getResourceOptions() override { return ResourceOptions::Default(); }
    void setClientOptions(ClientOptions) override {}
    ClientOptions getClientOptions() override { return ClientOptions(); }

    std::vector<Resource> requested() const {
        std::scoped_lock lock(mutex);
        return resources;
    }

private:
    class Request : public AsyncRequest {
    public:
        ~Request() override { *cancelled = true; }
        std::shared_ptr<std::atomic<bool>> cancelled = std::make_shared<std::atomic<bool>>(false);
    };

    Script script;
    mutable std::mutex mutex;
    std::vector<Resource> resources;
};

Response dataResponse(std::string data) {
    Response response;
    response.data = std::make_shared<const std::string>(std::move(data));
    return response;
}

Response notFoundResponse() {
    Response response;
    response.noContent = true;
    return response;
}

Response serverErrorResponse() {
    Response response;
    response.error = std::make_unique<Response::Error>(Response::Error::Reason::Server, "boom");
    return response;
}

class TerrainElevationQueryTest : public ::testing::Test {
protected:
    // fixtureX / fixtureY answers with the fixture, fixtureX + 1 is not found, fixtureY + 1 is a
    // server error, any other tile never answers.
    ScriptedFileSource::Script script = [this](const Resource& resource) -> std::optional<Response> {
        const auto& tile = *resource.tileData;
        if (tile.x == fixtureX && tile.y == fixtureY) return dataResponse(fixture);
        if (tile.x == fixtureX + 1 && tile.y == fixtureY) return notFoundResponse();
        if (tile.x == fixtureX && tile.y == fixtureY + 1) return serverErrorResponse();
        return std::nullopt;
    };

    std::string fixture = util::read_file("test/fixtures/terrain_elevation_query/terrarium_8x8.png");
    std::shared_ptr<ScriptedFileSource> fileSource = std::make_shared<ScriptedFileSource>(
        [this](const Resource& resource) { return script(resource); });

    TerrainElevationQuery::Options options() const {
        TerrainElevationQuery::Options options;
        options.urlTemplate = urlTemplate;
        options.zoom = zoom;
        return options;
    }

    std::unique_ptr<TerrainElevationQuery> makeQuery(TerrainElevationQuery::Options options) {
        return std::make_unique<TerrainElevationQuery>(std::move(options), fileSource);
    }

    // Asks for the heights and waits, on this thread, for the callback of the query's thread.
    static std::optional<TerrainElevationQuery::Heights> ask(TerrainElevationQuery& query,
                                                             std::vector<LatLng> coordinates,
                                                             std::chrono::milliseconds wait = 5s) {
        std::promise<TerrainElevationQuery::Heights> promise;
        auto future = promise.get_future();
        query.elevations(std::move(coordinates),
                         [&promise](TerrainElevationQuery::Heights heights) { promise.set_value(std::move(heights)); });
        if (future.wait_for(wait) != std::future_status::ready) {
            return std::nullopt;
        }
        return future.get();
    }
};

} // namespace

TEST_F(TerrainElevationQueryTest, HeightsAtPixelCentres) {
    auto query = makeQuery(options());
    const auto heights = ask(*query, {pixelCentre(0, 0), pixelCentre(3, 5), pixelCentre(7, 7)});

    ASSERT_TRUE(heights);
    ASSERT_EQ(3u, heights->size());
    EXPECT_NEAR(fixtureHeight(0, 0), heights->at(0).value(), 0.01);
    EXPECT_NEAR(fixtureHeight(3, 5), heights->at(1).value(), 0.01);
    EXPECT_NEAR(fixtureHeight(7, 7), heights->at(2).value(), 0.01);
}

TEST_F(TerrainElevationQueryTest, BilinearBetweenPixelCentres) {
    auto query = makeQuery(options());
    // Halfway between two centres, and a quarter of the way across a square of four.
    const auto heights = ask(
        *query, {coordinateAt(fixtureX, fixtureY, 3.0, 2.5), coordinateAt(fixtureX, fixtureY, 4.25, 5.75)});

    ASSERT_TRUE(heights);
    EXPECT_NEAR(fixtureHeight(2.5, 2.0), heights->at(0).value(), 0.01);
    EXPECT_NEAR(fixtureHeight(3.75, 5.25), heights->at(1).value(), 0.01);
}

TEST_F(TerrainElevationQueryTest, ClampedToTheOutermostCentres) {
    auto query = makeQuery(options());
    const auto heights = ask(*query,
                             {coordinateAt(fixtureX, fixtureY, 0.1, 0.1),
                              coordinateAt(fixtureX, fixtureY, 7.9, 7.9),
                              coordinateAt(fixtureX, fixtureY, 0.2, 3.5)});

    ASSERT_TRUE(heights);
    EXPECT_NEAR(fixtureHeight(0, 0), heights->at(0).value(), 0.01);
    EXPECT_NEAR(fixtureHeight(7, 7), heights->at(1).value(), 0.01);
    EXPECT_NEAR(fixtureHeight(0, 3), heights->at(2).value(), 0.01);
}

TEST_F(TerrainElevationQueryTest, RequestsTheUrlAndCacheKeyOfARasterSource) {
    auto query = makeQuery(options());
    ASSERT_TRUE(ask(*query, {pixelCentre(1, 1)}));

    const auto requested = fileSource->requested();
    ASSERT_EQ(1u, requested.size());
    const auto& resource = requested.front();
    EXPECT_EQ(Resource::Kind::Tile, resource.kind);
    EXPECT_EQ("https://tiles.example.com/12/2117/1493.png", resource.url);
    ASSERT_TRUE(resource.tileData);
    EXPECT_EQ(urlTemplate, resource.tileData->urlTemplate);
    EXPECT_EQ(1, resource.tileData->pixelRatio);
    EXPECT_EQ(fixtureX, uint32_t(resource.tileData->x));
    EXPECT_EQ(fixtureY, uint32_t(resource.tileData->y));
    EXPECT_EQ(zoom, uint8_t(resource.tileData->z));
    // The same resource a raster source builds from the tileset: the cache is shared.
    const auto sourceResource = Resource::tile(
        urlTemplate, 1.0f, fixtureX, fixtureY, zoom, Tileset::Scheme::XYZ, Resource::LoadingMethod::CacheOnly);
    EXPECT_EQ(sourceResource.url, resource.url);
    EXPECT_EQ(sourceResource.tileData->urlTemplate, resource.tileData->urlTemplate);
}

TEST_F(TerrainElevationQueryTest, OneRequestPerTile) {
    auto query = makeQuery(options());
    std::vector<LatLng> coordinates;
    for (int i = 0; i < 6; ++i) {
        coordinates.push_back(pixelCentre(i, i));
    }
    ASSERT_TRUE(ask(*query, coordinates));
    // A second call finds the tile decoded, and asks for nothing.
    ASSERT_TRUE(ask(*query, coordinates));

    EXPECT_EQ(1u, fileSource->requested().size());
}

TEST_F(TerrainElevationQueryTest, NullOutsideTheTileSet) {
    auto query = makeQuery(options());
    const auto heights = ask(*query, {LatLng(89.0, 6.0), LatLng(-89.0, 6.0), LatLng(45.0, 180.0), pixelCentre(2, 2)});

    ASSERT_TRUE(heights);
    EXPECT_FALSE(heights->at(0));
    EXPECT_FALSE(heights->at(1));
    EXPECT_FALSE(heights->at(2));
    EXPECT_NEAR(fixtureHeight(2, 2), heights->at(3).value(), 0.01);
    EXPECT_EQ(1u, fileSource->requested().size());
}

TEST_F(TerrainElevationQueryTest, EmptyListAnswersWithNothing) {
    auto query = makeQuery(options());
    const auto heights = ask(*query, {});

    ASSERT_TRUE(heights);
    EXPECT_TRUE(heights->empty());
}

TEST_F(TerrainElevationQueryTest, NullForTilesThatFail) {
    auto query = makeQuery(options());
    const auto heights = ask(
        *query,
        {pixelCentre(4, 4), coordinateAt(fixtureX + 1, fixtureY, 4, 4), coordinateAt(fixtureX, fixtureY + 1, 4, 4)});

    ASSERT_TRUE(heights);
    EXPECT_NEAR(fixtureHeight(4, 4), heights->at(0).value(), 0.01);
    EXPECT_FALSE(heights->at(1));
    EXPECT_FALSE(heights->at(2));
    EXPECT_TRUE(query->failedRecently(coordinateAt(fixtureX + 1, fixtureY, 4, 4)));
    EXPECT_TRUE(query->failedRecently(coordinateAt(fixtureX, fixtureY + 1, 4, 4)));
    EXPECT_FALSE(query->failedRecently(pixelCentre(4, 4)));
    EXPECT_FALSE(query->failedRecently(LatLng(89.0, 6.0)));
}

TEST_F(TerrainElevationQueryTest, NullForATileThatIsNotAnImage) {
    fixture = "not an image";
    auto query = makeQuery(options());
    const auto heights = ask(*query, {pixelCentre(1, 1)});

    ASSERT_TRUE(heights);
    EXPECT_FALSE(heights->at(0));
    EXPECT_TRUE(query->failedRecently(pixelCentre(1, 1)));
}

TEST_F(TerrainElevationQueryTest, AFailedTileIsNotAskedAgainBeforeTheRetry) {
    auto query = makeQuery(options());
    const auto lost = coordinateAt(fixtureX, fixtureY + 1, 4, 4);
    ASSERT_TRUE(ask(*query, {lost}));
    ASSERT_EQ(1u, fileSource->requested().size());

    const auto again = ask(*query, {lost});
    ASSERT_TRUE(again);
    EXPECT_FALSE(again->at(0));
    EXPECT_EQ(1u, fileSource->requested().size());
}

TEST_F(TerrainElevationQueryTest, AFailedTileIsAskedAgainAfterTheRetry) {
    auto retrying = options();
    retrying.retryAfter = 50ms;
    auto query = makeQuery(retrying);
    const auto lost = coordinateAt(fixtureX, fixtureY + 1, 4, 4);
    ASSERT_TRUE(ask(*query, {lost}));
    std::this_thread::sleep_for(100ms);

    EXPECT_FALSE(query->failedRecently(lost));
    ASSERT_TRUE(ask(*query, {lost}));
    EXPECT_EQ(2u, fileSource->requested().size());
}

TEST_F(TerrainElevationQueryTest, CachedElevationReadsOnlyDecodedTiles) {
    auto query = makeQuery(options());
    const auto coordinate = pixelCentre(5, 2);
    EXPECT_FALSE(query->cachedElevation(coordinate));
    EXPECT_TRUE(fileSource->requested().empty());

    ASSERT_TRUE(ask(*query, {pixelCentre(0, 0)}));

    // Another coordinate of the same tile, never asked for.
    ASSERT_TRUE(query->cachedElevation(coordinate));
    EXPECT_NEAR(fixtureHeight(5, 2), query->cachedElevation(coordinate).value(), 0.01);
    EXPECT_FALSE(query->cachedElevation(LatLng(45.0, 7.0)));
    EXPECT_FALSE(query->cachedElevation(LatLng(89.0, 6.0)));
    EXPECT_EQ(1u, fileSource->requested().size());
}

TEST_F(TerrainElevationQueryTest, KeepsOnlyTheLastTilesDecoded) {
    script = [this](const Resource&) -> std::optional<Response> {
        return dataResponse(fixture);
    };
    auto small = options();
    small.maxCachedTiles = 2;
    auto query = makeQuery(small);
    const auto first = coordinateAt(fixtureX, fixtureY, 4, 4);
    const auto second = coordinateAt(fixtureX + 1, fixtureY, 4, 4);
    const auto third = coordinateAt(fixtureX + 2, fixtureY, 4, 4);

    ASSERT_TRUE(ask(*query, {first}));
    ASSERT_TRUE(ask(*query, {second}));
    ASSERT_TRUE(query->cachedElevation(first));
    ASSERT_TRUE(ask(*query, {third}));

    // `first` was read after `second`, so `second` went out.
    EXPECT_TRUE(query->cachedElevation(first));
    EXPECT_FALSE(query->cachedElevation(second));
    EXPECT_TRUE(query->cachedElevation(third));
}

TEST_F(TerrainElevationQueryTest, ATileThatNeverAnswersTimesOutAsNull) {
    auto impatient = options();
    impatient.requestTimeout = 200ms;
    auto query = makeQuery(impatient);
    const auto silent = coordinateAt(fixtureX + 5, fixtureY, 4, 4);

    const auto start = std::chrono::steady_clock::now();
    const auto heights = ask(*query, {silent, pixelCentre(1, 1)});
    const auto elapsed = std::chrono::steady_clock::now() - start;

    ASSERT_TRUE(heights);
    EXPECT_FALSE(heights->at(0));
    EXPECT_NEAR(fixtureHeight(1, 1), heights->at(1).value(), 0.01);
    EXPECT_GE(elapsed, 150ms);
    EXPECT_LT(elapsed, 2s);
    EXPECT_TRUE(query->failedRecently(silent));
}

TEST_F(TerrainElevationQueryTest, TheDefaultTimeoutIsTenSeconds) {
    EXPECT_EQ(10s, std::chrono::duration_cast<std::chrono::seconds>(options().requestTimeout));
    EXPECT_EQ(30s, std::chrono::duration_cast<std::chrono::seconds>(options().retryAfter));
    EXPECT_EQ(12u, options().maxCachedTiles);
}

TEST_F(TerrainElevationQueryTest, NoFileSourceAnswersNull) {
    TerrainElevationQuery query(options(), nullptr);
    const auto heights = ask(query, {pixelCentre(1, 1)});

    ASSERT_TRUE(heights);
    EXPECT_FALSE(heights->at(0));
}

TEST_F(TerrainElevationQueryTest, DestroyingAnswersTheCallsStillWaiting) {
    auto patient = options();
    patient.requestTimeout = 60s;
    auto query = makeQuery(patient);
    std::promise<TerrainElevationQuery::Heights> promise;
    auto future = promise.get_future();
    query->elevations({coordinateAt(fixtureX + 5, fixtureY, 4, 4)},
                      [&promise](TerrainElevationQuery::Heights heights) { promise.set_value(std::move(heights)); });
    // Let the call reach the query's thread.
    while (fileSource->requested().empty()) {
        std::this_thread::sleep_for(1ms);
    }

    query.reset();

    ASSERT_EQ(std::future_status::ready, future.wait_for(0s));
    const auto heights = future.get();
    ASSERT_EQ(1u, heights.size());
    EXPECT_FALSE(heights[0]);
}

TEST_F(TerrainElevationQueryTest, AZoomBeyondTheTileSetIsRefused) {
    auto tooDeep = options();
    tooDeep.zoom = util::DEFAULT_MAX_ZOOM + 1;
    EXPECT_THROW(makeQuery(tooDeep), std::invalid_argument);

    auto deepest = options();
    deepest.zoom = util::DEFAULT_MAX_ZOOM;
    EXPECT_NO_THROW(makeQuery(deepest));

    auto wrapping = options();
    wrapping.zoom = 200;
    EXPECT_THROW(makeQuery(wrapping), std::invalid_argument);
}
