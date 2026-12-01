#pragma once

#include <mln/map/camera.hpp>
#include <mln/map/camera_momentum.hpp>
#include <mln/map/projection_mode.hpp>
#include <mln/map/map_observer.hpp>
#include <mln/map/mode.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/util/chrono.hpp>
#include <mln/util/geo.hpp>
#include <mln/util/noncopyable.hpp>

#include <cstdint>
#include <cmath>
#include <functional>
#include <optional>
#include <memory>
#include <vector>

namespace mln {

class TransformObserver {
public:
    virtual ~TransformObserver() = default;

    static TransformObserver& nullObserver() {
        static TransformObserver observer;
        return observer;
    }

    virtual void onCameraWillChange(MapObserver::CameraChangeMode) {}
    virtual void onCameraIsChanging() {}
    virtual void onCameraDidChange(MapObserver::CameraChangeMode) {}
};

class Transform : private util::noncopyable {
public:
    Transform(TransformObserver& = TransformObserver::nullObserver(),
              ConstrainMode = ConstrainMode::HeightOnly,
              ViewportMode = ViewportMode::Default);

    Transform(const TransformState& state_)
        : observer(TransformObserver::nullObserver()),
          state(state_) {}

    // Map view
    void resize(Size size);

    // Camera
    /** Returns the current camera options. */
    CameraOptions getCameraOptions(const std::optional<EdgeInsets>&) const;

    /** Instantaneously, synchronously applies the given camera options. */
    void jumpTo(const CameraOptions&);
    /** Asynchronously transitions all specified camera options linearly along
        an optional time curve. However, center coordinate is not transitioned
        linearly as, instead, ground speed is kept linear.*/
    void easeTo(const CameraOptions&, const AnimationOptions& = {});
    /** Asynchronously zooms out, pans, and zooms back into the given camera
        along a great circle, as though the viewer is riding a supersonic
        jetcopter.
        Parameter linearZoomInterpolation: when true, there is no additional
        zooming out as zoom is linearly interpolated from current to given
        camera zoom. This is used for easeTo.*/
    void flyTo(const CameraOptions&, const AnimationOptions& = {}, bool linearZoomInterpolation = false);

    // Position

    /** Pans the map by the given amount.
        @param offset The distance to pan the map by, measured in pixels from
            top to bottom and from left to right. */
    void moveBy(const ScreenCoordinate& offset, const AnimationOptions& = {});
    LatLng getLatLng(LatLng::WrapMode = LatLng::Wrapped) const;

    // Bounds

    void setLatLngBounds(LatLngBounds);
    void setMinZoom(double);
    void setMaxZoom(double);

    void setMinPitch(double);
    void setMaxPitch(double);

    // Zoom

    /** Returns the zoom level. */
    double getZoom() const;

    // Bearing

    void rotateBy(const ScreenCoordinate& first, const ScreenCoordinate& second, const AnimationOptions& = {});
    double getBearing() const;

    // Pitch

    double getPitch() const;
    double getRoll() const;
    double getFieldOfView() const;

    // North Orientation
    void setNorthOrientation(NorthOrientation);
    NorthOrientation getNorthOrientation() const;

    // Constrain mode
    void setConstrainMode(ConstrainMode);
    ConstrainMode getConstrainMode() const;

    // Viewport mode
    void setViewportMode(ViewportMode);
    ViewportMode getViewportMode() const;

    // Projection mode
    void setProjectionMode(const ProjectionMode&);
    ProjectionMode getProjectionMode() const;

    // Transitions
    bool inTransition() const;
    void updateTransitions(const TimePoint& now);
    // Timing of the most recently started command, even after it finishes.
    // Other commands may still be active.
    TimePoint getLatestTransitionStart() const { return latestTransitionStart; }
    Duration getLatestTransitionDuration() const { return latestTransitionDuration; }
    void cancelTransitions();
    /// The center a running ease or flight is headed for, while the center altitude it ends at may
    /// still move (retargetTransitionCenterAltitude); empty otherwise.
    std::optional<LatLng> getTransitionTargetCenter() const;
    /// Moves the center altitude a running ease or flight ends at, keeping this frame's altitude
    /// where it is, as gl-js's Camera._updateElevation does when the ground under the target
    /// becomes known. Inert without such a transition, or when its camera set the center altitude.
    void retargetTransitionCenterAltitude(double altitudeMeters);
    /// Raises the center altitude to `altitudeMeters`, keeping a running transition: the next frame's
    /// ease writes its own altitude, so the caller lifts again after each frame. Inert when the center
    /// is already that high.
    bool liftCenterAltitude(double altitudeMeters);
    /** Continues a gesture with momentum. The momentum replaces the running
        animations of the fields that it moves, as a camera command does. */
    void startMomentum(const CameraMomentum&, const AnimationOptions& = {});
    // Cancels the commands whose AnimationOptions::transitionId equals
    // `transitionId`, leaves the others running, and returns whether any
    // command ended.
    bool cancelTransitions(uint64_t transitionId);

    // Gesture
    void setGestureInProgress(bool);
    bool isGestureInProgress() const { return state.isGestureInProgress(); }

    // Transform state
    const TransformState& getState() const { return state; }
    bool isRotating() const { return state.isRotating(); }
    bool isScaling() const { return state.isScaling(); }
    bool isPanning() const { return state.isPanning(); }

    // Conversion and projection
    ScreenCoordinate latLngToScreenCoordinate(const LatLng&) const;
    /// As above, for a point `elevationMeters` above sea level (draped 3D terrain).
    ScreenCoordinate latLngToScreenCoordinate(const LatLng&, double elevationMeters) const;
    LatLng screenCoordinateToLatLng(const ScreenCoordinate&, LatLng::WrapMode = LatLng::Wrapped) const;
    /// As above, unprojecting onto the plane `elevationMeters` above sea level.
    LatLng screenCoordinateToLatLng(const ScreenCoordinate&,
                                    double elevationMeters,
                                    LatLng::WrapMode = LatLng::Wrapped) const;

    FreeCameraOptions getFreeCameraOptions() const;
    void setFreeCameraOptions(const FreeCameraOptions& options);

    // Frustum
    void setFrustumOffset(const EdgeInsets&);
    EdgeInsets getFrustumOffset();

private:
    TransformObserver& observer;
    TransformState state;

    /// The center altitude a running ease or flight interpolates, kept here so it can be retargeted
    /// mid-flight: from `start` to `target` by the frame's `progress`, headed for `center`.
    struct CenterAltitudeEase {
        double start;
        double target;
        double progress;
        LatLng center;
    };

    void startTransition(const CameraOptions&,
                         const AnimationOptions&,
                         const std::function<CameraOptions(double)>&,
                         const Duration&,
                         bool flight = false,
                         std::shared_ptr<CenterAltitudeEase> altitudeEase = nullptr);

    enum CameraField : uint16_t {
        Center = 1 << 0,
        Zoom = 1 << 1,
        Bearing = 1 << 2,
        Pitch = 1 << 3,
        Padding = 1 << 4,
        Altitude = 1 << 5,
        Roll = 1 << 6,
        Fov = 1 << 7
    };
    struct MomentumState;
    struct Transition {
        explicit Transition(const AnimationOptions& options)
            : animation(options) {}
        // Remaining property ownership; replacement removes fields from this mask.
        uint16_t fields;
        // Replacing any coupled field relinquishes all coupled fields together.
        uint16_t coupledFields;
        // Properties classified as moving at command start; intersect with fields
        // when reporting movement so replaced properties no longer contribute.
        uint16_t movingFields;
        TimePoint start;
        Duration duration;
        AnimationOptions animation;
        std::function<CameraOptions(double)> frame;
        std::optional<ScreenCoordinate> anchor;
        LatLng anchorLatLng;
        // Set while this command animates the center altitude itself, so it can be retargeted.
        std::shared_ptr<CenterAltitudeEase> altitudeEase;
        // Set for a momentum, which moves the camera relative to where it
        // stands instead of through `frame`.
        std::shared_ptr<MomentumState> momentum;
    };
    const Transition* altitudeEaseTransition() const;
    static double advanceCenterAltitudeEase(CenterAltitudeEase&, double progress);
    static uint16_t cameraFields(const CameraOptions&);
    // Takes `fields` from the running transitions, and returns the ones left
    // with no fields, which the caller finishes.
    std::vector<std::shared_ptr<Transition>> releaseFields(uint16_t fields);
    void applyTransitions(const std::vector<std::shared_ptr<Transition>>&, const TimePoint&);
    void advanceMomentum(Transition&, const TimePoint&);
    // Momentum steps, applied to the state as it stands. Each returns whether
    // it moved the camera, which bounds and limits can prevent.
    bool stepPan(const ScreenCoordinate& offset);
    bool stepZoom(double zoom, const std::optional<ScreenCoordinate>& anchor);
    void stepBearing(double bearing, const std::optional<ScreenCoordinate>& anchor);
    bool stepPitch(double pitch, const std::optional<ScreenCoordinate>& anchor);
    // Steps the zoom (1), bearing (2), or pitch (3) part of a momentum.
    bool stepScalar(size_t part, double amount, const std::optional<ScreenCoordinate>& anchor);
    void updateMovementFlags();
    void finishTransitions(const std::vector<std::shared_ptr<Transition>>&);

    // We don't want to show horizon: limit max pitch based on edge insets.
    double getMaxPitchForEdgeInsets(const EdgeInsets& insets) const;

    TimePoint latestTransitionStart;
    Duration latestTransitionDuration;
    std::vector<std::shared_ptr<Transition>> transitions;
    bool updatingTransitions = false;
};

} // namespace mln
