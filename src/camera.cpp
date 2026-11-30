#include "gs/camera.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <stdexcept>

namespace gs {

Camera Camera::fromCalibratedPose(const glm::vec3& center, const glm::mat3& cameraToWorld,
                                  int width, int height, float fx, float fy) {
    if (width <= 0 || height <= 0 || !std::isfinite(fx) || !std::isfinite(fy) ||
        fx <= 0.0f || fy <= 0.0f) {
        throw std::invalid_argument("Camera dimensions and focal lengths must be positive and finite");
    }
    if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z)) {
        throw std::invalid_argument("Camera position must be finite");
    }

    // A proper rotation has orthonormal columns and preserves handedness.
    const glm::mat3 basis = glm::transpose(cameraToWorld) * cameraToWorld;
    constexpr float rotationTolerance = 1e-3f;
    for (int col = 0; col < 3; ++col) {
        for (int row = 0; row < 3; ++row) {
            const float expected = col == row ? 1.0f : 0.0f;
            if (!(std::abs(basis[col][row] - expected) <= rotationTolerance)) {
                throw std::invalid_argument("Camera rotation must be orthonormal");
            }
        }
    }
    if (glm::determinant(cameraToWorld) <= 0.0f) {
        throw std::invalid_argument("Camera rotation must preserve handedness");
    }

    Camera cam;
    cam.width = width;
    cam.height = height;
    cam.fovY = 2.0f * std::atan(0.5f * float(height) / fy);
    cam.normalizedFocal = glm::vec2(fx / float(width), fy / float(height));
    cam.position = center;
    // COLMAP's positive Z points forward and its positive Y points down.
    cam.target = center + cameraToWorld[2];
    cam.up = -cameraToWorld[1];
    return cam;
}

glm::mat4 Camera::view() const { return glm::lookAt(position, target, up); }

glm::mat4 Camera::projection() const {
    glm::mat4 projection = glm::perspective(fovY, float(width) / float(height), znear, zfar);
    if (normalizedFocal) {
        projection[0][0] = 2.0f * normalizedFocal->x;
        projection[1][1] = 2.0f * normalizedFocal->y;
    }
    return projection;
}

float Camera::focalY() const {
    if (normalizedFocal) return normalizedFocal->y * float(height);
    return 0.5f * float(height) / std::tan(0.5f * fovY);
}

float Camera::focalX() const {
    if (normalizedFocal) return normalizedFocal->x * float(width);
    return focalY(); // square pixels
}

std::vector<Camera> turntablePath(const Camera& base, glm::vec3 center,
                                  float radius, float height, int frames) {
    // TODO(Orvin): add smoother paths (orbit + dolly), maybe load poses from cameras.json.
    std::vector<Camera> path;
    path.reserve(frames);
    for (int i = 0; i < frames; ++i) {
        float t = 2.0f * 3.14159265f * float(i) / float(frames);
        Camera c = base;
        c.position = center + glm::vec3(radius * std::cos(t), height, radius * std::sin(t));
        c.target = center;
        path.push_back(c);
    }
    return path;
}

} // namespace gs
