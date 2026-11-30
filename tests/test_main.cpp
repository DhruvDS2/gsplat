// Minimal test runner (no framework needed). Run: ctest --test-dir build  or  ./build/gs_tests
// Tests marked [TODO] are expected to fail until that part is implemented.
#include "gs/math.h"
#include "gs/ply_loader.h"
#include "gs/renderer.h"
#include "gs/sh.h"
#include "gs/trim.h"
#include <happly.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace gs;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("    FAILED: %s (line %d)\n", #cond, __LINE__); ++failures; return; } } while (0)
static bool near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) < eps; }

// ---- Dhruv ----
static void test_cov3d_identity_rotation() {
    glm::mat3 c = covariance3D({2.0f, 3.0f, 4.0f}, glm::quat(1, 0, 0, 0));
    // With no rotation, Sigma = diag(scale^2).
    CHECK(near(c[0][0], 4.0f) && near(c[1][1], 9.0f) && near(c[2][2], 16.0f));
    CHECK(near(c[0][1], 0.0f) && near(c[1][2], 0.0f));
}

static void test_projection_center_visible() {
    Camera cam;
    Gaussian g;               // at origin; default camera looks at origin
    g.scale = glm::vec3(0.1f);
    Splat2D s = projectGaussian(g, cam, cam.view());
    CHECK(s.visible);
    CHECK(near(s.center.x, cam.width * 0.5f, 0.5f) && near(s.center.y, cam.height * 0.5f, 0.5f));
}

// ---- Rishabh ----
static void test_sh_degree0_color() {
    Gaussian g;
    const float C0 = 0.28209479177387814f;
    g.sh[0] = (glm::vec3(0.8f, 0.4f, 0.1f) - 0.5f) / C0;
    glm::vec3 c = evalSH(g, {0, 0, 1}, 0);
    CHECK(near(c.r, 0.8f) && near(c.g, 0.4f) && near(c.b, 0.1f));
}

static void test_sh_higher_degrees() {
    const float C1 = 0.4886025119029199f;
    Gaussian g;                       // sh[0] = 0, so color = 0.5 + higher-order terms
    g.sh[2] = glm::vec3(1.0f);        // degree-1 "z" lobe
    CHECK(near(evalSH(g, {0, 0, 1}, 0).r, 0.5f));           // degree 0 ignores sh[1..]
    CHECK(near(evalSH(g, {0, 0, 1}, 1).r, 0.5f + C1));      // +C1 * z
    CHECK(near(evalSH(g, {0, 0, -1}, 1).r, 0.5f - C1));     // flips with direction
    g = Gaussian{};
    g.sh[3] = glm::vec3(1.0f);        // degree-1 "x" lobe has a minus sign
    CHECK(near(evalSH(g, {1, 0, 0}, 1).r, 0.5f - C1));
    g = Gaussian{};
    g.sh[6] = glm::vec3(1.0f);        // degree-2 lobe C2[2] * (2z^2 - x^2 - y^2)
    CHECK(near(evalSH(g, {0, 0, 1}, 2).r, 0.5f + 2.0f * 0.31539156525252005f));
    g = Gaussian{};
    g.sh[12] = glm::vec3(1.0f);       // degree-3 lobe C3[3] * z * (2z^2 - 3x^2 - 3y^2)
    CHECK(near(evalSH(g, {0, 0, 1}, 3).r, 0.5f + 2.0f * 0.3731763325901154f));
    CHECK(near(evalSH(g, {0, 0, 1}, 2).r, 0.5f));           // degree 2 ignores sh[9..]
}

// Writes a 2-vertex 3DGS-style .ply with known raw values, loads it, checks the decoding.
static void test_load_ply_decoding() {
    auto path = (std::filesystem::temp_directory_path() / "gs_test_scene.ply").string();
    {
        happly::PLYData ply;
        ply.addElement("vertex", 2);
        auto& v = ply.getElement("vertex");
        auto col = [&](const std::string& name, float a, float b) {
            v.addProperty<float>(name, std::vector<float>{a, b});
        };
        col("x", 1, -1); col("y", 2, -2); col("z", 3, -3);
        col("f_dc_0", 0.1f, 0); col("f_dc_1", 0.2f, 0); col("f_dc_2", 0.3f, 0);
        for (int i = 0; i < 45; ++i) col("f_rest_" + std::to_string(i), float(i), 0);
        col("opacity", 0.0f, 100.0f);                       // sigmoid -> 0.5, ~1
        col("scale_0", std::log(2.0f), 0); col("scale_1", 0, 0); col("scale_2", std::log(0.5f), 0);
        col("rot_0", 2, 0); col("rot_1", 0, 0); col("rot_2", 0, 3); col("rot_3", 0, 4);
        ply.write(path, happly::DataFormat::Binary);
    }
    Scene s = loadPly(path);
    std::filesystem::remove(path);
    CHECK(s.gaussians.size() == 2 && s.shDegree == 3);
    const Gaussian& g = s.gaussians[0];
    CHECK(near(g.position.x, 1) && near(g.position.y, 2) && near(g.position.z, 3));
    CHECK(near(g.scale.x, 2) && near(g.scale.y, 1) && near(g.scale.z, 0.5f));
    CHECK(near(g.opacity, 0.5f) && near(s.gaussians[1].opacity, 1.0f));
    CHECK(near(g.rotation.w, 1) && near(g.rotation.x, 0));  // (2,0,0,0) normalized; rot_0 is w
    const glm::quat& q = s.gaussians[1].rotation;           // (0,0,3,4) -> (0,0,0.6,0.8)
    CHECK(near(q.w, 0) && near(q.y, 0.6f) && near(q.z, 0.8f));
    CHECK(near(g.sh[0].r, 0.1f) && near(g.sh[0].g, 0.2f) && near(g.sh[0].b, 0.3f));
    // f_rest is channel-major: sh[k][c] = f_rest[c*15 + k-1], and we stored f_rest_i = i.
    CHECK(near(g.sh[1].r, 0) && near(g.sh[1].g, 15) && near(g.sh[1].b, 30));
    CHECK(near(g.sh[15].r, 14) && near(g.sh[15].g, 29) && near(g.sh[15].b, 44));
}

static void test_trim_top_n() {
    Scene s;
    s.shDegree = 3;
    for (float op : {0.001f, 0.2f, 0.9f, 0.5f, 0.7f}) {
        Gaussian g; g.opacity = op; g.scale = glm::vec3(1.0f);
        s.gaussians.push_back(g);
    }
    Scene t = trimScene(s, TrimOptions{0.005f, 0});         // drops only the 0.001 one
    CHECK(t.gaussians.size() == 4 && t.shDegree == 3);
    t = trimScene(s, TrimOptions{0.005f, 2});               // keep the 2 most important
    CHECK(t.gaussians.size() == 2);
    float lo = std::min(t.gaussians[0].opacity, t.gaussians[1].opacity);
    float hi = std::max(t.gaussians[0].opacity, t.gaussians[1].opacity);
    CHECK(near(lo, 0.7f) && near(hi, 0.9f));
    t = trimScene(s, TrimOptions{0.005f, 100});             // cap above size: no-op
    CHECK(t.gaussians.size() == 4);
}

// ---- Integration ----
static void test_render_test_scene_not_black() {
    Camera cam; cam.width = 160; cam.height = 90;
    Image img = render(makeTestScene(), cam, RenderOptions{});
    float sum = 0.0f;
    for (auto& p : img.pixels) sum += p.r + p.g + p.b;
    CHECK(sum > 1.0f);
}

int main() {
    std::vector<std::pair<std::string, std::function<void()>>> tests = {
        {"cov3d identity rotation [TODO Dhruv]", test_cov3d_identity_rotation},
        {"projection center visible [TODO Dhruv]", test_projection_center_visible},
        {"sh degree 0 color", test_sh_degree0_color},
        {"sh degrees 1-3", test_sh_higher_degrees},
        {"loadPly decoding", test_load_ply_decoding},
        {"trim top-N", test_trim_top_n},
        {"render test scene not black [TODO all]", test_render_test_scene_not_black},
    };
    for (auto& [name, fn] : tests) {
        int before = failures;
        fn();
        std::printf("[%s] %s\n", failures == before ? "PASS" : "FAIL", name.c_str());
    }
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
