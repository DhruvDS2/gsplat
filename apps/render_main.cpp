// Command-line renderer: still images and turntable frames.
//   gs_render --test-scene -o out/test.png
//   gs_render --ply scenes/truck/point_cloud/iteration_30000/point_cloud.ply --camera 0 -o out/truck.png
//   gs_render --ply scenes/truck/point_cloud/iteration_30000/point_cloud.ply --camera 0 --turntable 120 -o out/frames
#include "gs/camera.h"
#include "gs/ply_loader.h"
#include "gs/renderer.h"
#include "gs/trim.h"
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>

using namespace gs;

static std::filesystem::path findCameraFile(const std::filesystem::path& ply) {
    const auto directory = ply.parent_path();
    const auto adjacent = directory / "cameras.json";
    if (std::filesystem::is_regular_file(adjacent)) return adjacent;

    const auto pointCloud = directory.parent_path();
    if (pointCloud.filename() == "point_cloud" && directory.filename().string().rfind("iteration_", 0) == 0) {
        const auto sceneCameras = pointCloud.parent_path() / "cameras.json";
        if (std::filesystem::is_regular_file(sceneCameras)) return sceneCameras;
    }
    throw std::runtime_error("Could not find cameras.json for '" + ply.string() + "'. Pass --cameras <path>.");
}

static bool parseFloatArgument(const std::string& text, float& value) {
    char* end = nullptr;
    errno = 0;
    value = std::strtof(text.c_str(), &end);
    return end != text.c_str() && *end == '\0' && errno != ERANGE && std::isfinite(value);
}

int main(int argc, char** argv) {
    std::string plyPath, outPath = "out/render.png";
    bool testScene = false;
    int turntable = 0;
    RenderOptions opt;
    Camera cam;
    std::filesystem::path camerasPath;
    std::optional<int> cameraIndex, width, height;
    std::optional<glm::vec3> orbitCenter;
    glm::vec3 orbitUp{0.0f, -1.0f, 0.0f};
    float orbitRadius = 5.0f;
    float orbitHeight = 0.0f;
    float minOpacity = 0.0f;
    int maxGaussians = 0;
    float scaleMult = 1.0f;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() { return (i + 1 < argc) ? std::string(argv[++i]) : std::string(); };
        if (a == "--ply") plyPath = next();
        else if (a == "--test-scene") testScene = true;
        else if (a == "-o") outPath = next();
        else if (a == "--sh") opt.shDegree = std::atoi(next().c_str());
        else if (a == "--threads") opt.numThreads = std::atoi(next().c_str());
        else if (a == "--cameras") {
            camerasPath = next();
            if (camerasPath.empty()) {
                std::fprintf(stderr, "Error: --cameras requires a path\n");
                return 1;
            }
        }
        else if (a == "--camera" || a == "--width" || a == "--height" || a == "--turntable") {
            const std::string value = next();
            int parsed = 0;
            const auto end = value.data() + value.size();
            const auto [ptr, ec] = std::from_chars(value.data(), end, parsed);
            const bool allowZero = a == "--camera" || a == "--turntable";
            if (ec != std::errc{} || ptr != end || parsed < (allowZero ? 0 : 1)) {
                std::fprintf(stderr, "Error: %s requires a %s integer\n",
                             a.c_str(), allowZero ? "non-negative" : "positive");
                return 1;
            }
            if (a == "--camera") cameraIndex = parsed;
            else if (a == "--turntable") turntable = parsed;
            else if (a == "--width") width = parsed;
            else height = parsed;
        }
        else if (a == "--orbit-center" || a == "--orbit-up") {
            glm::vec3 value;
            if (!parseFloatArgument(next(), value.x) ||
                !parseFloatArgument(next(), value.y) ||
                !parseFloatArgument(next(), value.z)) {
                std::fprintf(stderr, "Error: %s requires three finite numbers (X Y Z)\n", a.c_str());
                return 1;
            }
            if (a == "--orbit-center") orbitCenter = value;
            else orbitUp = value;
        }
        else if (a == "--orbit-radius") {
            if (!parseFloatArgument(next(), orbitRadius) || orbitRadius <= 0.0f) {
                std::fprintf(stderr, "Error: --orbit-radius requires a positive finite number\n");
                return 1;
            }
        }
        else if (a == "--orbit-height") {
            if (!parseFloatArgument(next(), orbitHeight)) {
                std::fprintf(stderr, "Error: --orbit-height requires a finite number\n");
                return 1;
            }
        }
        else if (a == "--trim") minOpacity = std::atof(next().c_str());
        else if (a == "--max-gaussians") maxGaussians = std::atoi(next().c_str());
        else if (a == "--scale-mult") scaleMult = std::atof(next().c_str());
        else { std::fprintf(stderr, "Unknown argument: %s\n", a.c_str()); return 1; }
    }

    Scene scene;
    std::vector<Camera> orbitPath;
    glm::vec3 center{0.0f};
    try {
        const bool useTestScene = testScene || plyPath.empty();
        if (cameraIndex || !camerasPath.empty()) {
            if (camerasPath.empty()) {
                if (useTestScene) throw std::runtime_error("--camera requires --cameras or a PLY scene");
                camerasPath = findCameraFile(plyPath);
            }
            const auto entries = loadCameras(camerasPath);
            const auto index = static_cast<std::size_t>(cameraIndex.value_or(0));
            if (index >= entries.size()) {
                throw std::runtime_error("Camera index " + std::to_string(index) + " is out of range (file has " +
                                         std::to_string(entries.size()) + " cameras)");
            }
            const auto& selected = entries[index];
            cam = selected.camera;
            std::printf("Camera %zu (id %d): %s\n", index, selected.id, selected.imageName.c_str());
        }
        cam.width = width.value_or(cam.width);
        cam.height = height.value_or(cam.height);
        if (turntable > 0) {
            center = orbitCenter.value_or(cam.target);
            orbitPath = turntablePath(cam, center, orbitRadius, orbitHeight, turntable, orbitUp);
        }
        scene = useTestScene ? makeTestScene() : loadPly(plyPath);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Error: %s\n", e.what());
        return 1;
    }
    if (minOpacity > 0.0f || maxGaussians > 0) scene = trimScene(scene, TrimOptions{minOpacity, maxGaussians});
    if (scaleMult != 1.0f)
        for (auto& g : scene.gaussians) g.scale *= scaleMult;
    std::printf("Loaded %zu Gaussians (SH degree %d)\n", scene.gaussians.size(), scene.shDegree);

    if (turntable > 0) {
        const std::filesystem::path frameDirectory(outPath);
        std::error_code directoryError;
        std::filesystem::create_directories(frameDirectory, directoryError);
        if (directoryError) {
            std::fprintf(stderr, "Failed to create frame directory '%s': %s\n",
                         outPath.c_str(), directoryError.message().c_str());
            return 1;
        }
        std::printf("Orbit center=(%g, %g, %g) radius=%g height=%g up=(%g, %g, %g)\n",
                    center.x, center.y, center.z, orbitRadius, orbitHeight, orbitUp.x, orbitUp.y, orbitUp.z);
        for (int f = 0; f < turntable; ++f) {
            Image img = render(scene, orbitPath[f], opt);
            char name[64];
            std::snprintf(name, sizeof(name), "frame_%04d.png", f);
            const auto framePath = (frameDirectory / name).string();
            if (!writePng(framePath, img)) {
                std::fprintf(stderr, "Failed to write %s\n", framePath.c_str());
                return 1;
            }
        }
        std::printf("Wrote %d frames to %s (make a video with scripts/make_video.sh)\n", turntable, outPath.c_str());
        return 0;
    }

    RenderStats stats;
    Image img = render(scene, cam, opt, &stats);
    auto parent = std::filesystem::path(outPath).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent);
    if (!writePng(outPath, img)) { std::fprintf(stderr, "Failed to write %s\n", outPath.c_str()); return 1; }

    std::printf("Wrote %s (%dx%d)\n", outPath.c_str(), img.width, img.height);
    std::printf("visible=%d  project=%.1fms  bin=%.1fms  blend=%.1fms  total=%.1fms\n",
                stats.visibleSplats, stats.msProject, stats.msBin, stats.msBlend, stats.msTotal);
    return 0;
}
