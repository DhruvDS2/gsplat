// Owner: Rishabh. Constants and formula from the reference 3DGS code (forward.cu, computeColorFromSH).
#include "gs/sh.h"
#include <algorithm>

namespace gs {

namespace {
// Real spherical-harmonic basis normalization constants, degrees 0..3.
constexpr float C0 = 0.28209479177387814f;
constexpr float C1 = 0.4886025119029199f;
constexpr float C2[5] = {1.0925484305920792f, -1.0925484305920792f, 0.31539156525252005f,
                         -1.0925484305920792f, 0.5462742152960396f};
constexpr float C3[7] = {-0.5900435899266435f, 2.890611442640554f, -0.4570457994644658f,
                         0.3731763325901154f, -0.4570457994644658f, 1.445305721320277f,
                         -0.5900435899266435f};
} // namespace

glm::vec3 evalSH(const Gaussian& g, const glm::vec3& dir, int degree) {
    const auto& sh = g.sh;
    glm::vec3 result = C0 * sh[0];
    if (degree > 0) {
        const float x = dir.x, y = dir.y, z = dir.z;
        // Degree 1: three linear lobes (y, z, x).
        result += -C1 * y * sh[1] + C1 * z * sh[2] - C1 * x * sh[3];
        if (degree > 1) {
            const float xx = x * x, yy = y * y, zz = z * z;
            const float xy = x * y, yz = y * z, xz = x * z;
            // Degree 2: five quadratic lobes.
            result += C2[0] * xy * sh[4] +
                      C2[1] * yz * sh[5] +
                      C2[2] * (2.0f * zz - xx - yy) * sh[6] +
                      C2[3] * xz * sh[7] +
                      C2[4] * (xx - yy) * sh[8];
            if (degree > 2) {
                // Degree 3: seven cubic lobes.
                result += C3[0] * y * (3.0f * xx - yy) * sh[9] +
                          C3[1] * xy * z * sh[10] +
                          C3[2] * y * (4.0f * zz - xx - yy) * sh[11] +
                          C3[3] * z * (2.0f * zz - 3.0f * xx - 3.0f * yy) * sh[12] +
                          C3[4] * x * (4.0f * zz - xx - yy) * sh[13] +
                          C3[5] * z * (xx - yy) * sh[14] +
                          C3[6] * x * (xx - 3.0f * yy) * sh[15];
            }
        }
    }
    result += 0.5f;
    return glm::max(result, glm::vec3(0.0f));
}

} // namespace gs
