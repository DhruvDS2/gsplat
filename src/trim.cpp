#include "gs/trim.h"
#include <algorithm>

namespace gs {

namespace {
// Importance = opacity * ellipsoid volume (proportional to sx * sy * sz).
float importance(const Gaussian& g) {
    return g.opacity * g.scale.x * g.scale.y * g.scale.z;
}
} // namespace

Scene trimScene(const Scene& scene, const TrimOptions& opt) {
    Scene out;
    out.shDegree = scene.shDegree;
    for (const auto& g : scene.gaussians) {
        if (g.opacity < opt.minOpacity) continue;
        out.gaussians.push_back(g);
    }
    // Keep the top N by importance; nth_element is O(n).
    if (opt.maxGaussians > 0 && out.gaussians.size() > static_cast<size_t>(opt.maxGaussians)) {
        auto& gs = out.gaussians;
        std::nth_element(gs.begin(), gs.begin() + opt.maxGaussians, gs.end(),
                         [](const Gaussian& a, const Gaussian& b) { return importance(a) > importance(b); });
        gs.resize(opt.maxGaussians);
    }
    return out;
}

} // namespace gs
