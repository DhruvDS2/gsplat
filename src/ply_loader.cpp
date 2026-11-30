// Owner: Rishabh.
#include "gs/ply_loader.h"
#include <happly.h>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace gs {

namespace {
// The 3DGS .ply stores every attribute as a float property on the "vertex" element.
std::vector<float> readProp(happly::Element& v, const std::string& name) {
    if (!v.hasProperty(name))
        throw std::runtime_error("PLY is missing property '" + name + "' (not a 3DGS scene?)");
    return v.getProperty<float>(name);
}

float sigmoid(float x) { return 1.0f / (1.0f + std::exp(-x)); }
} // namespace

Scene loadPly(const std::string& path) {
    happly::PLYData ply(path);
    happly::Element& v = ply.getElement("vertex");
    const size_t n = v.count;

    const auto x = readProp(v, "x"), y = readProp(v, "y"), z = readProp(v, "z");
    const auto op = readProp(v, "opacity");
    std::vector<float> dc[3], sc[3], rot[4];
    for (int i = 0; i < 3; ++i) {
        dc[i] = readProp(v, "f_dc_" + std::to_string(i));
        sc[i] = readProp(v, "scale_" + std::to_string(i));
    }
    for (int i = 0; i < 4; ++i) rot[i] = readProp(v, "rot_" + std::to_string(i));

    // f_rest_* holds the higher-order SH coefficients: 3 channels * ((d+1)^2 - 1) values.
    // 0 -> degree 0, 9 -> degree 1, 24 -> degree 2, 45 -> degree 3.
    int numRest = 0;
    while (v.hasProperty("f_rest_" + std::to_string(numRest))) ++numRest;
    int degree;
    switch (numRest) {
        case 0:  degree = 0; break;
        case 9:  degree = 1; break;
        case 24: degree = 2; break;
        case 45: degree = 3; break;
        default: throw std::runtime_error("Unexpected f_rest count: " + std::to_string(numRest));
    }
    const int restPerChannel = numRest / 3; // 0, 3, 8 or 15
    std::vector<std::vector<float>> rest(numRest);
    for (int i = 0; i < numRest; ++i) rest[i] = readProp(v, "f_rest_" + std::to_string(i));

    Scene scene;
    scene.shDegree = degree;
    scene.gaussians.resize(n);
    for (size_t i = 0; i < n; ++i) {
        Gaussian& g = scene.gaussians[i];
        g.position = {x[i], y[i], z[i]};
        // Stored as log-scale and pre-sigmoid logit (so the optimizer is unconstrained).
        g.scale = {std::exp(sc[0][i]), std::exp(sc[1][i]), std::exp(sc[2][i])};
        g.opacity = sigmoid(op[i]);
        // rot_0 is w. glm::quat's constructor takes (w, x, y, z).
        g.rotation = glm::normalize(glm::quat(rot[0][i], rot[1][i], rot[2][i], rot[3][i]));

        g.sh[0] = {dc[0][i], dc[1][i], dc[2][i]};
        // f_rest is channel-major: all R coeffs, then all G, then all B.
        for (int k = 1; k <= restPerChannel; ++k)
            for (int c = 0; c < 3; ++c)
                g.sh[k][c] = rest[c * restPerChannel + (k - 1)][i];
    }
    return scene;
}

Scene makeTestScene() {
    // Three colored Gaussians in front of the default camera. Good for debugging math.
    Scene scene;
    const float kC0 = 0.28209479177387814f; // SH degree-0 constant
    auto add = [&](glm::vec3 p, glm::vec3 scale, glm::vec3 rgb) {
        Gaussian g;
        g.position = p;
        g.scale = scale;
        g.opacity = 0.9f;
        g.sh[0] = (rgb - 0.5f) / kC0; // inverse of color = C0 * sh0 + 0.5
        scene.gaussians.push_back(g);
    };
    add({-1.0f, 0.0f, 0.0f}, {0.4f, 0.2f, 0.2f}, {1.0f, 0.2f, 0.2f});
    add({ 0.0f, 0.0f, 0.5f}, {0.3f, 0.3f, 0.3f}, {0.2f, 1.0f, 0.2f});
    add({ 1.0f, 0.0f, 0.0f}, {0.2f, 0.5f, 0.2f}, {0.2f, 0.4f, 1.0f});
    return scene;
}

} // namespace gs
