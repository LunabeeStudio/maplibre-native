#pragma once

#include <mln/renderer/sources/render_tile_source.hpp>
#include <mln/style/sources/custom_vector_source_impl.hpp>

namespace mln {

class RenderCustomVectorSource final : public RenderTileSource {
public:
    explicit RenderCustomVectorSource(Immutable<style::CustomVectorSource::Impl>, const TaggedScheduler&);

    void update(Immutable<style::Source::Impl>,
                const std::vector<Immutable<style::LayerProperties>>&,
                bool needsRendering,
                bool needsRelayout,
                const TileParameters&) override;

    void setFastPFOREnabled(bool enable) override { fastPFOREnabled = enable; }

private:
    const style::CustomVectorSource::Impl& impl() const;

    bool fastPFOREnabled = false;
};

} // namespace mln
