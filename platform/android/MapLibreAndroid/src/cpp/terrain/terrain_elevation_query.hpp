#pragma once

#include <mln/map/terrain_elevation_query.hpp>

#include <jni/jni.hpp>

#include "../file_source.hpp"

namespace mln {
namespace android {

/**
 * Peer class for the Android TerrainElevationQuery, a thin wrapper of the core query.
 */
class TerrainElevationQuery {
public:
    static constexpr auto Name() { return "org/maplibre/android/terrain/TerrainElevationQuery"; }

    struct Callback {
        static constexpr auto Name() { return "org/maplibre/android/terrain/TerrainElevationQuery$Callback"; }
    };

    TerrainElevationQuery(jni::JNIEnv&,
                          const jni::Object<FileSource>&,
                          const jni::String& urlTemplate,
                          jni::jint encoding,
                          jni::jint zoom);

    ~TerrainElevationQuery();

    void elevations(jni::JNIEnv&,
                    const jni::Array<jni::jdouble>& latitudes,
                    const jni::Array<jni::jdouble>& longitudes,
                    const jni::Object<Callback>&);

    jni::jdouble cachedElevation(jni::JNIEnv&, jni::jdouble latitude, jni::jdouble longitude);

    jni::jboolean failedRecently(jni::JNIEnv&, jni::jdouble latitude, jni::jdouble longitude);

    static void registerNative(jni::JNIEnv&);

private:
    mln::TerrainElevationQuery query;
};

} // namespace android
} // namespace mln
