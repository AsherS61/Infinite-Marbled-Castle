#include "core/Frame.h"
#include "core/Geometry.h"
#include "core/Timer.h"
#include "utils/image.h"

#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <stdexcept>

static constexpr float ROOM     = 8.0f;  // floor is ROOM x ROOM metres, centred on the origin
static constexpr float HEIGHT_M = 4.0f;
static constexpr float FOV_DEG  = 70.0f;
static constexpr float NEAR     = 0.05f;
static constexpr float FAR      = 100.0f;
static const glm::vec4 SKY(0.62f, 0.71f, 0.82f, 1.0f);

static constexpr float PI = 3.14159265358979f;

// A test room: floor, a flat back wall, a flat left wall and a curved right wall.
// Every surface's uv is its unrolled tray position in metres.
static Mesh buildRoom() {
  // A quarter cylinder whose ends meet the back corners at (ROOM/2, +-ROOM/2) bulges out
  // to x = radius, so the floor is sized to reach under it.
  float radius = ROOM / 2.0f * std::sqrt(2.0f);
  Mesh  room   = plane(2.0f * radius, 2.0f * radius);

  Mesh wall = quad(ROOM, HEIGHT_M);
  for (Vertex& v : wall.vertices) v.uv *= glm::vec2(ROOM, HEIGHT_M);

  glm::mat4 back = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, HEIGHT_M / 2.0f, -ROOM / 2.0f));
  append(room, transformed(wall, back));

  glm::mat4 left = glm::translate(glm::mat4(1.0f), glm::vec3(-ROOM / 2.0f, HEIGHT_M / 2.0f, 0.0f)) *
                   glm::rotate(glm::mat4(1.0f), PI / 2.0f, glm::vec3(0.0f, 1.0f, 0.0f));
  append(room, transformed(wall, left));

  glm::mat4 right = glm::rotate(glm::mat4(1.0f), -PI / 2.0f, glm::vec3(0.0f, 1.0f, 0.0f));
  append(room, transformed(arcWall(radius, PI / 2.0f, HEIGHT_M, 48), right));

  return room;
}

int main(int argc, char** argv) {
  try {
    Args args = parseArgs(argc, argv);

    GLFWwindow* handle =
      args.headless ? nullptr : createHiddenWindow("Infinite Marbled Castle", WIDTH, HEIGHT);

    Device dev    = createDevice(handle);
    Target target = createTarget(dev, WIDTH, HEIGHT, true);
    Pass   pass   = createTargetPass(dev, target, Load::Clear, SKY);

    Buffer uniform = createBuffer(dev, sizeof(Params), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    Descriptors      descs  = createDescriptors(dev, uniform);
    VkPipelineLayout layout = createPipelineLayout(dev, descs);

    PipelineState state{};
    state.depthCompare = VK_COMPARE_OP_GREATER;
    state.depthWrite   = true;
    Program roomProg   = createProgram(dev, pass, layout, "room.vert", "room.frag", meshLayout(), state);

    Mesh    roomMesh = buildRoom();
    GpuMesh room     = uploadMesh(dev, roomMesh);

    FlyCamera cam = FlyCamera::looking(glm::vec3(0.0f, 1.6f, 3.5f), glm::vec3(0.0f, 1.4f, -ROOM / 2.0f));

    Params params{};
    params.resolution = glm::vec2(WIDTH, HEIGHT);
    params.time       = args.time;
    params.mode       = args.mode;
    params.knob       = args.knob;
    params.knobf      = args.knobf;
    params.light      = glm::vec4(glm::normalize(glm::vec3(0.4f, 0.8f, 0.5f)), 0.0f);
    params.eye        = glm::vec4(cam.eye(), 1.0f);
    params.view       = cam.view();
    params.proj       = perspectiveReversedZ(glm::radians(FOV_DEG),
                                             static_cast<float>(WIDTH) / static_cast<float>(HEIGHT),
                                             NEAR, FAR);

    auto record = [&](VkCommandBuffer cmd, const Params&) {
      beginPass(cmd, pass);
      bindProgram(cmd, roomProg, descs.set);
      drawMesh(cmd, room);
      endPass(cmd);
    };

    std::vector<std::uint8_t> rgba = renderOnce(dev, target, uniform, params, record);
    Timing timing = timePass(dev, WARMUP_FRAMES, MEASURED_FRAMES,
                             [&](VkCommandBuffer cmd) { record(cmd, params); });

    std::cout << std::fixed << std::setprecision(3);
    std::cout << label("gpu") << dev.props.deviceName << "\n";
    std::cout << label("room") << roomMesh.vertices.size() << " vertices, "
              << roomMesh.indices.size() / 3 << " triangles\n";
    std::cout << label("gpu time") << timing.medianMs << " ms median, " << timing.p95Ms
              << " ms p95 at " << WIDTH << "x" << HEIGHT << std::endl;

    if (!args.save.empty()) {
      writePng(args.save, rgba, target.width, target.height);
      std::cout << label("saved") << args.save << std::endl;
    }

    if (!args.headless) {
      Window win = createSwapchain(dev, handle);

      FrameHooks hooks{};
      hooks.record    = record;
      hooks.shaders   = { "room.vert", "room.frag" };
      hooks.savePath  = std::string(REPORT_DIR) + "/room.png";
      hooks.fly       = &cam;
      hooks.extraKeys = "mode 0 marble, 1 tray uv, 2 pixel footprint, 3 normals";
      hooks.onReload  = [&](const std::vector<std::string>&) { reloadProgram(dev, roomProg); };

      runWindow(dev, win, target, uniform, params, args, hooks);
      destroySwapchain(dev, win);
    }

    destroyMesh(dev, room);
    destroyProgram(dev, roomProg);
    vkDestroyPipelineLayout(dev.device, layout, nullptr);
    destroyDescriptors(dev, descs);
    destroyBuffer(dev, uniform);
    destroyPass(dev, pass);
    destroyTarget(dev, target);
    destroyDevice(dev);
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
