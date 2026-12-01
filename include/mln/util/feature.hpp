#pragma once

#include <mln/util/string.hpp>
#include <mapbox/compatibility/value.hpp>

#include <optional>
#include <unordered_map>

namespace mln {

using mapbox::base::NullValue;
using mapbox::base::Value;
using PropertyMap = mapbox::base::ValueObject;
using FeatureIdentifier = mapbox::feature::identifier;
using GeoJSONFeature = mapbox::feature::feature<double>;
using FeatureState = mapbox::base::ValueObject;
using FeatureStates = std::unordered_map<std::string, FeatureState>;       // <featureID, FeatureState>
using LayerFeatureStates = std::unordered_map<std::string, FeatureStates>; // <sourceLayer, FeatureStates>
using GlobalStateMap = mapbox::base::ValueObject;                          // <property name, value>

class Feature : public GeoJSONFeature {
public:
    std::string source;
    /// The source layer a vector tile feature came from. Empty for sources
    /// without source layers, such as GeoJSON.
    std::string sourceLayer;
    /// The style layer a rendered-feature query matched. A feature that
    /// several layers render is returned once per layer. Empty for features
    /// from a source-feature query.
    std::string layer;
    PropertyMap state;

    using GeometryType = mapbox::geometry::geometry<double>;

    Feature() = default;
    Feature(const GeoJSONFeature& f)
        : GeoJSONFeature(f) {}
    Feature(const GeometryType& geom_)
        : GeoJSONFeature(geom_) {}
    Feature(GeometryType&& geom_)
        : GeoJSONFeature(std::move(geom_)) {}
};

template <class T>
std::optional<T> numericValue(const Value& value) {
    return value.match([](uint64_t t) { return std::optional<T>(static_cast<T>(t)); },
                       [](int64_t t) { return std::optional<T>(static_cast<T>(t)); },
                       [](double t) { return std::optional<T>(static_cast<T>(t)); },
                       [](const auto&) { return std::optional<T>(); });
}

inline std::optional<std::string> featureIDtoString(const FeatureIdentifier& id) {
    if (id.is<NullValue>()) {
        return std::nullopt;
    }

    return id.match([](const std::string& value_) { return value_; },
                    [](uint64_t value_) { return util::toString(value_); },
                    [](int64_t value_) { return util::toString(value_); },
                    [](double value_) { return util::toString(value_); },
                    [](const auto&) -> std::optional<std::string> { return std::nullopt; });
}

} // namespace mln
