#include "terrain_elevation_query.hpp"

#include "attach_env.hpp"

#include <mln/util/logging.hpp>

#include <cmath>
#include <limits>
#include <optional>

namespace mln {
namespace android {

namespace {

constexpr jni::jdouble noHeight = std::numeric_limits<jni::jdouble>::quiet_NaN();

// The core coordinate type throws for what Java may hand over: NaN, infinity, a latitude beyond the poles.
std::optional<mln::LatLng> toLatLng(jni::jdouble latitude, jni::jdouble longitude) {
    if (!std::isfinite(latitude) || !std::isfinite(longitude) || std::abs(latitude) > 90.0) {
        return std::nullopt;
    }
    return mln::LatLng(latitude, longitude);
}

mln::TerrainElevationQuery::Options makeOptions(jni::JNIEnv& env,
                                                const jni::String& urlTemplate,
                                                jni::jint encoding,
                                                jni::jint zoom) {
    mln::TerrainElevationQuery::Options options;
    options.urlTemplate = jni::Make<std::string>(env, urlTemplate);
    // The order of TerrainElevationQuery.Encoding
    options.encoding = encoding == 0 ? Tileset::RasterEncoding::Mapbox : Tileset::RasterEncoding::Terrarium;
    options.zoom = static_cast<uint8_t>(zoom);
    return options;
}

} // namespace

TerrainElevationQuery::TerrainElevationQuery(jni::JNIEnv& env,
                                             const jni::Object<FileSource>& jFileSource,
                                             const jni::String& urlTemplate,
                                             jni::jint encoding,
                                             jni::jint zoom)
    : query(makeOptions(env, urlTemplate, encoding, zoom),
            FileSource::getSharedResourceOptions(env, jFileSource),
            FileSource::getSharedClientOptions(env, jFileSource)) {}

TerrainElevationQuery::~TerrainElevationQuery() = default;

void TerrainElevationQuery::elevations(jni::JNIEnv& env,
                                       const jni::Array<jni::jdouble>& latitudes,
                                       const jni::Array<jni::jdouble>& longitudes,
                                       const jni::Object<Callback>& callback) {
    jni::NullCheck(env, &latitudes);
    jni::NullCheck(env, &longitudes);
    jni::NullCheck(env, &callback);
    const std::size_t count = latitudes.Length(env);
    if (count != longitudes.Length(env)) {
        jni::ThrowNew(env,
                      jni::FindClass(env, "java/lang/IllegalArgumentException"),
                      "latitudes and longitudes must have the same length");
        return;
    }

    std::vector<jni::jdouble> latitudeValues(count);
    std::vector<jni::jdouble> longitudeValues(count);
    latitudes.GetRegion(env, 0, latitudeValues);
    longitudes.GetRegion(env, 0, longitudeValues);

    // Only the coordinates the core can hold go to the query; `slots` says where their heights go back.
    std::vector<mln::LatLng> valid;
    std::vector<std::size_t> slots;
    for (std::size_t index = 0; index < count; ++index) {
        if (const auto latLng = toLatLng(latitudeValues[index], longitudeValues[index])) {
            valid.push_back(*latLng);
            slots.push_back(index);
        }
    }

    auto global = jni::NewGlobal<jni::EnvAttachingDeleter>(env, callback);
    query.elevations(
        std::move(valid),
        [callback = std::make_shared<decltype(global)>(std::move(global)), slots = std::move(slots), count](
            mln::TerrainElevationQuery::Heights heights) {
            std::vector<jni::jdouble> result(count, noHeight);
            for (std::size_t index = 0; index < slots.size(); ++index) {
                if (heights[index]) {
                    result[slots[index]] = *heights[index];
                }
            }

            // Runs on the query's own thread, attached to the JVM for the call.
            android::UniqueEnv _env = android::AttachEnv();
            static auto& javaClass = jni::Class<Callback>::Singleton(*_env);
            static auto method = javaClass.GetMethod<void(jni::Array<jni::jdouble>)>(*_env, "onElevations");
            auto array = jni::Array<jni::jdouble>::New(*_env, count);
            array.SetRegion(*_env, 0, result);
            try {
                callback->Call(*_env, method, array);
            } catch (const jni::PendingJavaException&) {
                // A callback that throws must not unwind into the core thread.
                _env->ExceptionClear();
                Log::Error(Event::JNI, "TerrainElevationQuery callback threw");
            }
        });
}

jni::jdouble TerrainElevationQuery::cachedElevation(jni::JNIEnv&, jni::jdouble latitude, jni::jdouble longitude) {
    if (const auto latLng = toLatLng(latitude, longitude)) {
        if (const auto height = query.cachedElevation(*latLng)) {
            return *height;
        }
    }
    return noHeight;
}

jni::jboolean TerrainElevationQuery::failedRecently(jni::JNIEnv&, jni::jdouble latitude, jni::jdouble longitude) {
    const auto latLng = toLatLng(latitude, longitude);
    return static_cast<jni::jboolean>(latLng && query.failedRecently(*latLng));
}

void TerrainElevationQuery::registerNative(jni::JNIEnv& env) {
    // Ensure the classes are cached. If they're requested for the first time on a background
    // thread, Android's class loader heuristics will fail.
    // https://developer.android.com/training/articles/perf-jni#faq_FindClass
    jni::Class<Callback>::Singleton(env);

    static auto& javaClass = jni::Class<TerrainElevationQuery>::Singleton(env);

#define METHOD(MethodPtr, name) jni::MakeNativePeerMethod<decltype(MethodPtr), (MethodPtr)>(name)

    jni::RegisterNativePeer<TerrainElevationQuery>(
        env,
        javaClass,
        "nativePtr",
        jni::MakePeer<TerrainElevationQuery, const jni::Object<FileSource>&, const jni::String&, jni::jint, jni::jint>,
        "initialize",
        "finalize",
        METHOD(&TerrainElevationQuery::elevations, "nativeElevations"),
        METHOD(&TerrainElevationQuery::cachedElevation, "nativeCachedElevation"),
        METHOD(&TerrainElevationQuery::failedRecently, "nativeFailedRecently"));
}

} // namespace android
} // namespace mln
