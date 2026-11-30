#include "gs/camera.h"
#include "gs/math.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>

using namespace gs;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED: %s (line %d)\n", #cond, __LINE__); ++failures; } } while (0)

static bool near(float a, float b) { return std::abs(a - b) < 1e-4f; }

static void test_calibrated_pose_and_projection() {
    const glm::vec3 center(3.0f, -3.0f, 5.0f);
    const glm::mat3 rotation(glm::vec3(0, 1, 0), glm::vec3(0, 0, 1), glm::vec3(1, 0, 0));
    const Camera cam = Camera::fromCalibratedPose(center, rotation, 640, 480, 800.0f, 600.0f);
    const glm::mat4 view = cam.view();
    const glm::vec4 viewCenter = view * glm::vec4(center, 1.0f);
    CHECK(near(viewCenter.x, 0.0f) && near(viewCenter.y, 0.0f) && near(viewCenter.z, 0.0f));

    CHECK(cam.width == 640 && cam.height == 480);
    CHECK(near(cam.focalX(), 800.0f) && near(cam.focalY(), 600.0f));
    CHECK(near(cam.fovY, 2.0f * std::atan(0.4f)));

    Gaussian g;
    g.scale = glm::vec3(0.01f);
    g.position = {5.0f, -2.75f, 5.5f}; // colmap camera coordinates (1/4, 1/2, 2)
    const glm::vec4 viewPoint = view * glm::vec4(g.position, 1.0f);
    CHECK(near(viewPoint.x, 0.25f) && near(viewPoint.y, -0.5f) && near(viewPoint.z, -2.0f));

    const Splat2D splat = projectGaussian(g, cam, view);
    CHECK(splat.visible && near(splat.depth, 2.0f));
    CHECK(near(splat.center.x, 420.0f) && near(splat.center.y, 390.0f));

    const glm::vec4 clip = cam.projection() * viewPoint;
    CHECK(near((1.0f + clip.x / clip.w) * 320.0f, 420.0f));
    CHECK(near((1.0f - clip.y / clip.w) * 240.0f, 390.0f));

    g.position.x = 1.0f;
    CHECK(!projectGaussian(g, cam, view).visible);
}

static void test_default_and_resized_intrinsics() {
    const Camera defaults;
    CHECK(near(defaults.focalX(), defaults.focalY()));
    CHECK(near(defaults.focalY(), 360.0f / std::tan(defaults.fovY * 0.5f)));

    Camera cam = Camera::fromCalibratedPose(glm::vec3(0.0f), glm::mat3(1.0f), 640, 480, 960.0f, 600.0f);
    cam.width = 320;
    cam.height = 120;
    CHECK(near(cam.focalX(), 480.0f) && near(cam.focalY(), 150.0f));
    CHECK(near(cam.fovY, 2.0f * std::atan(0.4f)));
    const glm::mat4 projection = cam.projection();
    CHECK(near(projection[0][0], 3.0f) && near(projection[1][1], 2.5f));
}

static void test_invalid_calibration() {
    const glm::vec3 center(0.0f);
    const glm::mat3 identity(1.0f);
    try {
        Camera::fromCalibratedPose(center, identity, 640, 480, 800.0f, 0.0f);
        CHECK(false && "zero focal length must be rejected");
    } catch (const std::invalid_argument&) {
    }

    glm::mat3 reflection = identity;
    reflection[0][0] = -1.0f;
    try {
        Camera::fromCalibratedPose(center, reflection, 640, 480, 800.0f, 600.0f);
        CHECK(false && "reflected camera rotation must be rejected");
    } catch (const std::invalid_argument&) {
    }
}

static void test_load_cameras(const std::filesystem::path& fixtures) {
    const auto cameras = loadCameras(fixtures / "cameras.json");
    CHECK(cameras.size() == 2);
    if (cameras.size() != 2) return;
    CHECK(cameras[0].id == 51 && cameras[0].imageName == "straight");
    CHECK(cameras[0].camera.width == 320 && cameras[0].camera.height == 180);
    CHECK(cameras[1].id == 12 && cameras[1].imageName == "rotated");
    const Camera& cam = cameras[1].camera;
    CHECK(cam.width == 640 && cam.height == 480);
    CHECK(near(cam.position.x, 3.0f) && near(cam.position.y, -3.0f) && near(cam.position.z, 5.0f));
    CHECK(near(cam.focalX(), 800.0f) && near(cam.focalY(), 600.0f));
    CHECK(near(cam.fovY, 2.0f * std::atan(0.4f)));

    Gaussian g;
    g.scale = glm::vec3(0.01f);
    g.position = {5.0f, -2.75f, 5.5f};
    const Splat2D splat = projectGaussian(g, cam, cam.view());
    CHECK(splat.visible && near(splat.depth, 2.0f));
    CHECK(near(splat.center.x, 420.0f) && near(splat.center.y, 390.0f));
}

static void test_load_errors(const std::filesystem::path& fixtures) {
    for (const char* name : {"cameras-malformed.json", "cameras-missing.json"}) {
        try {
            loadCameras(fixtures / name);
            CHECK(false && "invalid camera file must be rejected");
        } catch (const std::runtime_error& e) {
            CHECK(std::string(e.what()).find(name) != std::string::npos);
        }
    }
}

static void test_turntable_path(const std::filesystem::path& fixtures) {
    const auto cameras = loadCameras(fixtures / "cameras.json");
    const Camera& base = cameras.at(1).camera;
    const glm::vec3 center(2.0f, 3.0f, 1.0f);
    constexpr float radius = 4.0f;

    for (const float height : {0.0f, -1.5f}) {
        const auto path = turntablePath(base, center, radius, height, 4);
        CHECK(path.size() == 4);
        if (path.size() != 4) return;
        CHECK(near(path.front().position.x, center.x + radius));
        CHECK(near(path[1].position.z, center.z + radius));
        CHECK(near(path.back().position.z, center.z - radius));

        Gaussian target;
        target.position = center;
        target.scale = glm::vec3(0.01f);
        for (const Camera& cam : path) {
            const glm::vec3 offset = cam.position - center;
            CHECK(near(glm::length(glm::vec2(offset.x, offset.z)), radius));
            CHECK(near(offset.y, height));
            CHECK(cam.width == base.width && cam.height == base.height);
            CHECK(near(cam.focalX(), base.focalX()) && near(cam.focalY(), base.focalY()));
            const Splat2D splat = projectGaussian(target, cam, cam.view());
            CHECK(splat.visible && near(splat.depth, glm::length(offset)));
            CHECK(near(splat.center.x, 320.0f) && near(splat.center.y, 240.0f));
        }
    }
}

static void test_aligned_turntable() {
    const Camera base;
    Gaussian target;
    target.position = {0.5f, 1.0f, 2.0f};
    target.scale = glm::vec3(0.01f);
    constexpr float radius = 3.0f;
    constexpr float height = -1.5f;

    for (const glm::vec3 axis : {glm::vec3(0.0f, -2.0f, -1.0f), glm::vec3(2.0f, 0.0f, 0.0f)}) {
        const glm::vec3 up = glm::normalize(axis);
        const auto path = turntablePath(base, target.position, radius, height, 4, axis);
        CHECK(path.size() == 4);
        for (const Camera& cam : path) {
            const glm::vec3 offset = cam.position - target.position;
            CHECK(near(glm::dot(offset, up), -height));
            CHECK(near(glm::length(offset + height * up), radius));
            CHECK(near(glm::dot(cam.up, up), 1.0f));
            const Splat2D splat = projectGaussian(target, cam, cam.view());
            CHECK(splat.visible);
            CHECK(near(splat.center.x, 640.0f) && near(splat.center.y, 360.0f));
        }
    }
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "Usage: gs_camera_tests <fixture-directory>\n");
        return 1;
    }
    test_calibrated_pose_and_projection();
    test_default_and_resized_intrinsics();
    test_invalid_calibration();
    test_load_cameras(argv[1]);
    test_load_errors(argv[1]);
    test_turntable_path(argv[1]);
    test_aligned_turntable();
    std::printf("%d camera check failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
