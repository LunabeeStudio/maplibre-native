package org.maplibre.android.style.layers;

import androidx.annotation.ColorInt;
import androidx.annotation.Keep;
import androidx.annotation.NonNull;

public class TrackLayer extends CustomLayer {

  private long state;

  public TrackLayer(@NonNull String id) {
    this(id, nativeCreateState());
  }

  private TrackLayer(String id, long state) {
    super(id, nativeCreateHost(state));
    this.state = state;
  }

  /**
   * Replaces the track with the line alone, no curtain. {@code lonLatAltitudes} holds longitude, latitude and altitude
   * (meters) for each point, {@code colors} its ARGB colour.
   */
  public void setTrack(@NonNull double[] lonLatAltitudes, @NonNull int[] colors) {
    if (state != 0) {
      nativeSetTrack(state, lonLatAltitudes, null, colors);
    }
  }

  /**
   * Replaces the track, with the curtain: a translucent band from each point down to the ground under it.
   * {@code groundsMeters} holds one ground height (meters) per point, {@code NaN} where unknown: no band is drawn
   * between a point and its neighbour when either has none. The band takes the colour of the points, alpha included, so
   * fading the line fades the curtain. It is drawn with the line, so {@link #setLineVisible} hides both. Sent with every
   * track, so a stale ground never meets a track of another length.
   */
  public void setTrack(@NonNull double[] lonLatAltitudes, @NonNull double[] groundsMeters, @NonNull int[] colors) {
    if (state != 0) {
      nativeSetTrack(state, lonLatAltitudes, groundsMeters, colors);
    }
  }

  /**
   * Curtain alpha at the line and at the ground, both multiplied by the colour's alpha and linear in height between.
   * {@code sinkMeters} is how far under the ground height the band continues, so it meets a coarser relief with no gap;
   * the alpha at the ground height itself stays {@code alphaAtGround}. Meters are scaled with the altitudes.
   */
  public void setCurtainStyle(float alphaAtLine, float alphaAtGround, float sinkMeters) {
    if (state != 0) {
      nativeSetCurtainStyle(state, alphaAtLine, alphaAtGround, sinkMeters);
    }
  }

  public void setStyle(float widthPixels, float altitudeScale) {
    if (state != 0) {
      nativeSetStyle(state, widthPixels / 2f, altitudeScale);
    }
  }

  public void setLineVisible(boolean visible) {
    if (state != 0) {
      nativeSetLineVisible(state, visible);
    }
  }

  public void setCursor(double longitude, double latitude, double altitude) {
    if (state != 0) {
      nativeSetCursor(state, longitude, latitude, altitude);
    }
  }

  public void clearCursor() {
    if (state != 0) {
      nativeClearCursor(state);
    }
  }

  public void setCursorStyle(float diameterPixels, float outlineWidthPixels,
                             @ColorInt int fillColor, @ColorInt int outlineColor) {
    if (state != 0) {
      nativeSetCursorStyle(state, diameterPixels, outlineWidthPixels, fillColor, outlineColor);
    }
  }

  public void release() {
    if (state != 0) {
      nativeReleaseState(state);
      state = 0;
    }
  }

  @Keep
  private static native long nativeCreateState();

  @Keep
  private static native long nativeCreateHost(long state);

  @Keep
  private static native void nativeReleaseState(long state);

  @Keep
  private static native void nativeSetTrack(long state, double[] lonLatAltitudes, double[] groundsMeters, int[] colors);

  @Keep
  private static native void nativeSetCurtainStyle(long state, float alphaAtLine, float alphaAtGround, float sinkMeters);

  @Keep
  private static native void nativeSetStyle(long state, float halfWidth, float altitudeScale);

  @Keep
  private static native void nativeSetLineVisible(long state, boolean visible);

  @Keep
  private static native void nativeSetCursor(long state, double longitude, double latitude, double altitude);

  @Keep
  private static native void nativeClearCursor(long state);

  @Keep
  private static native void nativeSetCursorStyle(long state, float diameter, float outlineWidth,
                                                  int fillColor, int outlineColor);
}
