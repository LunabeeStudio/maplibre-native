package org.maplibre.android.terrain

import android.content.Context
import androidx.annotation.Keep
import org.maplibre.android.LibraryLoader
import org.maplibre.android.storage.FileSource
import java.util.concurrent.locks.ReentrantReadWriteLock
import kotlin.concurrent.thread
import kotlin.concurrent.write

/**
 * Ground heights read straight from raster-dem tiles, with no map and no renderer.
 *
 * [org.maplibre.android.maps.MapLibreMap.getTerrainElevation] only knows the DEM tiles the renderer
 * loaded for the current camera. This class fetches the tiles under the coordinates itself, decodes
 * them and samples them bilinearly. All heights are read at one zoom, from one tile URL template.
 *
 * Tiles are read through the same file source as a map's: pass the `tiles` entry of the relief
 * source's TileJSON, as is, and they come from, and go to, the same HTTP cache and offline database
 * as the map's relief source. [MapLibre.getInstance][org.maplibre.android.MapLibre.getInstance] must have
 * been called first, as for a map.
 *
 * Heights are in meters. A coordinate has no height ([Double.NaN]) when it is outside the tile set
 * (beyond the Web Mercator latitude limit, longitude outside [-180, 180)), when its tile could not
 * be fetched (the network gave an error or nothing within 10 seconds, no such tile, not a valid
 * image), or when it is not a coordinate (NaN, infinite, latitude beyond the poles). Nothing here
 * throws for a bad coordinate.
 *
 * Threads: every method may be called from any thread. [elevations] returns at once, and its
 * callback runs on a thread of the query's own, not the caller's and not the main thread: keep it
 * short, or hand over to another thread. [cachedElevation] and [failedRecently] read only memory
 * under a short lock, so they are cheap enough to call on every frame.
 *
 * Call [release] when done. It stops the query's thread. Calls still waiting are answered with no
 * height first, so none is left hanging, and the query then answers every call with no height.
 * [release] may be called from the callback of [elevations] too: the native query is then freed on
 * another thread, since a thread cannot wait for itself to stop.
 *
 * One exception to the thread rule above: once [release] has run, [elevations] has nothing left to
 * fetch with and calls its callback at once, on the caller's thread.
 */
class TerrainElevationQuery(
    context: Context,
    urlTemplate: String,
    encoding: Encoding = Encoding.TERRARIUM,
    zoom: Int = DEFAULT_ZOOM,
) {
    /** How a tile pixel encodes a height. */
    enum class Encoding { MAPBOX, TERRARIUM }

    /** Receives the heights of one call to [elevations]. */
    @Keep
    fun interface Callback {
        /**
         * @param heights one height in meters per coordinate asked, in order; [Double.NaN] where
         * there is none.
         */
        fun onElevations(heights: DoubleArray)
    }

    // Native peer pointer
    @Keep
    private var nativePtr: Long = 0

    // Reference to the file source to keep it alive for the lifetime of this object
    private val fileSource: FileSource

    // The native peer goes away in release(): calls hold the read lock while they use it
    private val lock = ReentrantReadWriteLock()
    private var released = false

    // Set while a callback of this query runs, on the query's thread
    private val inCallback = ThreadLocal<Boolean>()

    init {
        require(zoom in 0..MAX_ZOOM) { "zoom must be between 0 and $MAX_ZOOM" }
        fileSource = FileSource.getInstance(context.applicationContext)
        initialize(fileSource, urlTemplate, encoding.ordinal, zoom)
    }

    /**
     * Asks for the ground height under each coordinate, fetching the tiles that are neither decoded
     * in memory nor failed lately. [callback] gets one height per coordinate, once.
     *
     * @param latitudes latitudes in degrees
     * @param longitudes longitudes in degrees, as many as the latitudes
     */
    fun elevations(latitudes: DoubleArray, longitudes: DoubleArray, callback: Callback) {
        require(latitudes.size == longitudes.size) { "latitudes and longitudes must have the same length" }
        val asked = readOr(false) {
            nativeElevations(latitudes, longitudes, callbackOnQueryThread(callback))
            true
        }
        if (!asked) callback.onElevations(DoubleArray(latitudes.size) { Double.NaN })
    }

    /**
     * The ground height under a coordinate from a tile already decoded in memory, `null` when there
     * is none. Reads no file, starts no request, waits for nothing: tiles come in through [elevations].
     */
    fun cachedElevation(latitude: Double, longitude: Double): Double? =
        readOr(Double.NaN) { nativeCachedElevation(latitude, longitude) }.takeUnless { it.isNaN() }

    /**
     * Whether the tile under a coordinate failed or timed out less than 30 seconds ago, so asking
     * for it again would only wait for nothing.
     */
    fun failedRecently(latitude: Double, longitude: Double): Boolean =
        readOr(false) { nativeFailedRecently(latitude, longitude) }

    /**
     * Stops the query's thread and frees its tiles. Safe to call more than once. The query answers
     * every call afterwards with no height.
     */
    fun release() {
        val onQueryThread = inCallback.get() == true
        lock.write {
            if (!released) {
                released = true
                if (onQueryThread) {
                    thread(name = "TerrainElevationQuery-release") { finalize() }
                } else {
                    finalize()
                }
            }
        }
    }

    private fun callbackOnQueryThread(callback: Callback): Callback = Callback { heights ->
        inCallback.set(true)
        try {
            callback.onElevations(heights)
        } finally {
            inCallback.set(false)
        }
    }

    // A callback that calls back in while release() waits for the thread must not deadlock on the
    // lock: it gets the answer of a released query.
    private inline fun <T> readOr(fallback: T, block: () -> T): T {
        val readLock = lock.readLock()
        if (!readLock.tryLock()) return fallback
        return try {
            if (released) fallback else block()
        } finally {
            readLock.unlock()
        }
    }

    @Keep
    private external fun initialize(fileSource: FileSource, urlTemplate: String, encoding: Int, zoom: Int)

    @Keep
    @Throws(Throwable::class)
    protected external fun finalize()

    @Keep
    private external fun nativeElevations(latitudes: DoubleArray, longitudes: DoubleArray, callback: Callback)

    @Keep
    private external fun nativeCachedElevation(latitude: Double, longitude: Double): Double

    @Keep
    private external fun nativeFailedRecently(latitude: Double, longitude: Double): Boolean

    companion object {
        private const val DEFAULT_ZOOM = 12
        private const val MAX_ZOOM = 22

        init {
            LibraryLoader.load()
        }
    }
}
