// Pinhole camera. Owner: Dhruv (math), Orvin (controls / paths).
#pragma once
#include <filesystem>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>

namespace gs {

struct Camera {
    int width = 1280;
    int height = 720;
    float fovY = glm::radians(50.0f); // vertical field of view, radians
    float znear = 0.01f;
    float zfar = 100.0f;

    glm::vec3 position{0.0f, 0.0f, 5.0f};
    glm::vec3 target{0.0f, 0.0f, 0.0f};
    glm::vec3 up{0.0f, -1.0f, 0.0f}; // 3DGS/COLMAP scenes are usually y-down
    std::optional<glm::vec2> normalizedFocal; // normalized focal lengths (fx / width, fy / height)

    // colmap camera center and camera-to-world rotation with focal lengths in pixels
    static Camera fromCalibratedPose(const glm::vec3& center, const glm::mat3& cameraToWorld,
                                     int width, int height, float fx, float fy);

    glm::mat4 view() const;        // world -> camera
    glm::mat4 projection() const;  // camera -> clip
    float focalX() const;          // focal length in pixels
    float focalY() const;
};

struct CameraEntry {
    int id;
    std::string imageName;
    Camera camera;
};

// load calibrated cameras in file order
std::vector<CameraEntry> loadCameras(const std::filesystem::path& path);

// build a circular orbit with a signed height offset in the direction opposite up
std::vector<Camera> turntablePath(const Camera& base, glm::vec3 center,
                                  float radius, float height, int frames,
                                  glm::vec3 up = {0.0f, -1.0f, 0.0f});

} // namespace gs
