// Owner: Dhruv. Reference: Kerbl et al. 2023, Sec. 4, and Zwicker et al. 2001 (EWA splatting).
#include "gs/math.h"
#include <algorithm>
#include <cmath>

namespace gs {

glm::mat3 covariance3D(const glm::vec3& scale, const glm::quat& rotation) {
    // Sigma = R S S^T R^T
    const glm::mat3 M = glm::mat3_cast(rotation) * glm::mat3(scale.x, 0, 0, 0, scale.y, 0, 0, 0, scale.z);
    return M * glm::transpose(M);
}

glm::mat2 covariance2D(const glm::mat3& cov3D, const glm::vec3& viewPos,
                       const glm::mat3& viewRot, float focalX, float focalY) {
    // EWA: Sigma' = (J W) Sigma (J W)^T, top-left 2x2, plus 0.3 low-pass
    const float x = viewPos.x, y = viewPos.y, z = viewPos.z;
    glm::mat3 J(0.0f);
    J[0][0] = focalX / z;
    J[1][1] = focalY / z;
    J[2][0] = -focalX * x / (z * z);
    J[2][1] = -focalY * y / (z * z);
    const glm::mat3 T = J * viewRot;
    const glm::mat3 cov = T * cov3D * glm::transpose(T);
    return glm::mat2(cov[0][0] + 0.3f, cov[0][1], cov[1][0], cov[1][1] + 0.3f);
}

Splat2D projectGaussian(const Gaussian& g, const Camera& cam, const glm::mat4& view) {
    // t = F (V p), F = diag(1,-1,-1): OpenGL camera space -> COLMAP (y down, z forward)
    Splat2D s;
    const glm::mat3 F(1, 0, 0, 0, -1, 0, 0, 0, -1);
    const glm::vec3 t = F * glm::vec3(view * glm::vec4(g.position, 1.0f));
    const glm::mat3 W = F * glm::mat3(view);
    if (t.z < cam.znear) return s;

    const float fx = cam.focalX(), fy = cam.focalY();
    const float w = static_cast<float>(cam.width), h = static_cast<float>(cam.height);
    const float limx = 1.3f * w / (2.0f * fx), limy = 1.3f * h / (2.0f * fy);
    const glm::vec3 tc(std::clamp(t.x / t.z, -limx, limx) * t.z,
                       std::clamp(t.y / t.z, -limy, limy) * t.z, t.z);

    const glm::mat2 cov = covariance2D(covariance3D(g.scale, g.rotation), tc, W, fx, fy);
    const float a = cov[0][0], b = cov[0][1], c = cov[1][1];
    const float det = a * c - b * b;
    if (det <= 0.0f) return s;

    const float mid = 0.5f * (a + c);
    const float lambda1 = mid + std::sqrt(std::max(0.1f, mid * mid - det));
    const float radius = std::ceil(3.0f * std::sqrt(lambda1));
    const glm::vec2 center(fx * t.x / t.z + 0.5f * w, fy * t.y / t.z + 0.5f * h);
    if (center.x + radius < 0.0f || center.x - radius > w ||
        center.y + radius < 0.0f || center.y - radius > h) return s;

    s.conic = glm::vec3(c / det, -b / det, a / det);
    s.radius = radius;
    s.center = center;
    s.depth = t.z;
    s.visible = true;
    return s;
}

} // namespace gs
