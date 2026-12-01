#include "gs/camera.h"
#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>
#include <cmath>
#include <fstream>
#include <limits>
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

    // A proper rotation has orthonormal columns and preserves handedness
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
    // In COLMAP coordinates positive z points forward and positive y points down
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
    return focalY(); // Square pixels
}

namespace {

using Json = nlohmann::json;

int readInteger(const Json& entry, const char* field) {
    const auto& value = entry.at(field);
    if (!value.is_number_integer()) {
        throw std::invalid_argument(std::string(field) + " must be an integer");
    }
    const double number = value.get<double>();
    if (number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max()) {
        throw std::invalid_argument(std::string(field) + " is outside the supported integer range");
    }
    return static_cast<int>(number);
}

float readFloat(const Json& value, const char* field) {
    if (!value.is_number()) {
        throw std::invalid_argument(std::string(field) + " must contain numeric values");
    }
    const double number = value.get<double>();
    if (!std::isfinite(number) || std::abs(number) > std::numeric_limits<float>::max()) {
        throw std::invalid_argument(std::string(field) + " is outside the supported numeric range");
    }
    return static_cast<float>(number);
}

glm::vec3 readVector3(const Json& value, const char* field) {
    if (!value.is_array() || value.size() != 3) {
        throw std::invalid_argument(std::string(field) + " must contain exactly three values");
    }
    return {readFloat(value[0], field), readFloat(value[1], field), readFloat(value[2], field)};
}

CameraEntry readCamera(const Json& entry) {
    const glm::vec3 center = readVector3(entry.at("position"), "position");
    const auto& rows = entry.at("rotation");
    if (!rows.is_array() || rows.size() != 3) {
        throw std::invalid_argument("rotation must contain exactly three rows");
    }
    glm::mat3 rotation;
    for (int row = 0; row < 3; ++row) {
        const glm::vec3 values = readVector3(rows[row], "rotation row");
        for (int col = 0; col < 3; ++col) {
            rotation[col][row] = values[col]; // GLM indexes columns before rows
        }
    }

    const int width = readInteger(entry, "width");
    const int height = readInteger(entry, "height");
    const float fx = readFloat(entry.at("fx"), "fx");
    const float fy = readFloat(entry.at("fy"), "fy");
    return {readInteger(entry, "id"), entry.at("img_name").get<std::string>(),
            Camera::fromCalibratedPose(center, rotation, width, height, fx, fy)};
}

} // namespace

std::vector<CameraEntry> loadCameras(const std::filesystem::path& path) {
    const std::string file = "Camera file '" + path.string() + "'";
    std::ifstream input(path);
    if (!input) throw std::runtime_error(file + " could not be opened");

    Json document;
    try {
        document = Json::parse(input);
    } catch (const Json::exception& e) {
        throw std::runtime_error(file + ": " + e.what());
    }
    if (!document.is_array() || document.empty()) {
        throw std::runtime_error(file + " must contain a non-empty array of cameras");
    }

    std::vector<CameraEntry> cameras;
    cameras.reserve(document.size());
    for (const auto& entry : document) {
        try {
            cameras.push_back(readCamera(entry));
        } catch (const std::exception& e) {
            throw std::runtime_error(file + ", camera index " + std::to_string(cameras.size()) + ": " + e.what());
        }
    }
    return cameras;
}

std::vector<Camera> turntablePath(const Camera& base, glm::vec3 center,
                                  float radius, float height, int frames, glm::vec3 up) {
    if (frames <= 0) return {};
    const float upLength = glm::length(up);
    if (!std::isfinite(upLength) || upLength <= 0.0f) {
        throw std::invalid_argument("--orbit-up requires a nonzero direction of finite length");
    }
    up /= upLength;

    // Project a reference axis onto the orbit plane to pick the starting direction
    const glm::vec3 reference = std::abs(up.x) < 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
    const glm::vec3 orbitX = glm::normalize(reference - glm::dot(reference, up) * up);
    const glm::vec3 orbitZ = glm::cross(up, orbitX);
    const glm::vec3 ringCenter = center - height * up;

    std::vector<Camera> path;
    path.reserve(frames);
    Camera camera = base;
    camera.target = center;
    camera.up = up;
    for (int i = 0; i < frames; ++i) {
        float t = 2.0f * 3.14159265f * float(i) / float(frames);
        camera.position = ringCenter + (radius * std::cos(t)) * orbitX + (radius * std::sin(t)) * orbitZ;
        path.push_back(camera);
    }
    return path;
}

} // namespace gs
