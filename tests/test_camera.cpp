#include "gs/camera.h"
#include "gs/math.h"
#include <cmath>
#include <cstdio>
#include <stdexcept>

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
    g.position = {5.0f, -2.75f, 5.5f}; // COLMAP camera coordinates (0.25, 0.5, 2)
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

int main() {
    test_calibrated_pose_and_projection();
    test_default_and_resized_intrinsics();
    test_invalid_calibration();
    std::printf("%d camera check failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
