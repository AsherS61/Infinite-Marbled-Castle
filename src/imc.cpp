#include "core/Frame.h"
#include "core/Geometry.h"
#include "core/PassTimer.h"
#include "core/Timer.h"
#include "utils/image.h"

#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

static constexpr float ROOM     = 8.0f;  // floor is ROOM x ROOM metres, centred on the origin
static constexpr float HEIGHT_M = 4.0f;
static constexpr float FOV_DEG  = 70.0f;
static constexpr float NEAR     = 0.05f;
static constexpr float FAR      = 100.0f;
static const glm::vec4 SKY(0.62f, 0.71f, 0.82f, 1.0f);

static constexpr float PI = 3.14159265358979f;

static constexpr std::uint32_t TIMED_PASSES  = 8;
static constexpr std::uint32_t TIMED_FRAMES  = 240;  // headless: frames measured per pass
static constexpr double        TITLE_EVERY_MS = 500.0;

// One surface of the room: a run of the room mesh's indices with its own tray uv.
struct Surface {
  const char*   name       = "";
  std::uint32_t firstIndex = 0;
  std::uint32_t indexCount = 0;
};

struct Room {
  Mesh                 mesh;
  std::vector<Surface> surfaces;
};

// A test room: floor, a flat back wall, a flat left wall and a curved right wall.
// Every surface's uv is its unrolled tray position in metres.
static Room buildRoom() {
  // A quarter cylinder whose ends meet the back corners at (ROOM/2, +-ROOM/2) bulges out
  // to x = radius, so the floor is sized to reach under it.
  float radius = ROOM / 2.0f * std::sqrt(2.0f);
  Room  room{};
  auto  add    = [&](const char* name, const Mesh& part) {
    std::uint32_t first = append(room.mesh, part);
    room.surfaces.push_back({ name, first, static_cast<std::uint32_t>(part.indices.size()) });
  };
  add("floor", plane(2.0f * radius, 2.0f * radius));

  Mesh wall = quad(ROOM, HEIGHT_M);
  for (Vertex& v : wall.vertices) v.uv *= glm::vec2(ROOM, HEIGHT_M);

  glm::mat4 back = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, HEIGHT_M / 2.0f, -ROOM / 2.0f));
  add("back wall", transformed(wall, back));

  glm::mat4 left = glm::translate(glm::mat4(1.0f), glm::vec3(-ROOM / 2.0f, HEIGHT_M / 2.0f, 0.0f)) *
                   glm::rotate(glm::mat4(1.0f), PI / 2.0f, glm::vec3(0.0f, 1.0f, 0.0f));
  add("left wall", transformed(wall, left));

  glm::mat4 right = glm::rotate(glm::mat4(1.0f), -PI / 2.0f, glm::vec3(0.0f, 1.0f, 0.0f));
  add("curved wall", transformed(arcWall(radius, PI / 2.0f, HEIGHT_M, 48), right));

  return room;
}

// What the crosshair points at: the ray through the centre of the screen.
// Returns (tray uv, surface id, AIM_HIT), or all zeros when it points at the sky.
static void printPassTable(const PassTimer& timer) {
  std::cout << label("gpu passes") << "ms per pass over the last " << timer.window << " frames\n"
            << indent() << "pass          median      p99\n";
  for (const PassStats& p : passStats(timer))
    std::cout << indent() << std::left << std::setw(12) << p.name << std::right << std::setw(8)
              << p.medianMs << " " << std::setw(8) << p.p99Ms << "\n";
  std::cout << std::flush;
}

static std::string passTitle(const PassTimer& timer) {
  std::ostringstream title;
  title << std::fixed << std::setprecision(3) << "Infinite Marbled Castle";
  for (const PassStats& p : passStats(timer))
    title << "  |  " << p.name << " " << p.medianMs << " ms (p99 " << p.p99Ms << ")";
  return title.str();
}

static glm::vec4 aimAt(const Room& room, const FlyCamera& cam) {
  RayHit hit{};
  if (!raycast(room.mesh, cam.eye(), cam.forward(), hit)) return glm::vec4(0.0f);
  std::uint32_t first = hit.triangle * 3;
  for (std::size_t s = 0; s < room.surfaces.size(); ++s)
    if (first >= room.surfaces[s].firstIndex &&
        first < room.surfaces[s].firstIndex + room.surfaces[s].indexCount)
      return glm::vec4(hit.uv, static_cast<float>(s), AIM_HIT);
  return glm::vec4(0.0f);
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
    VkPipelineLayout layout = createPipelineLayout(dev, descs, sizeof(std::uint32_t));

    PipelineState state{};
    state.depthCompare = VK_COMPARE_OP_GREATER;
    state.depthWrite   = true;
    Program roomProg   = createProgram(dev, pass, layout, "room.vert", "room.frag", meshLayout(), state);

    PipelineState overlay{};
    overlay.blend[0]   = BlendMode::Over;
    Program crossProg  = createProgram(dev, pass, layout, "fullscreen.vert", "crosshair.frag",
                                       VertexLayout{}, overlay);

    Room    roomData = buildRoom();
    GpuMesh room     = uploadMesh(dev, roomData.mesh);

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

    // The aim ring and drag line are a debug overlay, off until F3. Picking and drag
    // reporting run either way; only what reaches the GPU changes.
    bool      showAim  = false;
    glm::vec4 startAim = aimAt(roomData, cam);
    params.aim         = showAim ? startAim : glm::vec4(0.0f);

    // Every pass gets a GPU timestamp pair; "frame" spans all of them.
    PassTimer timer  = createPassTimer(dev, TIMED_PASSES);
    auto      record = [&](VkCommandBuffer cmd, const Params&) {
      resetPassTimer(cmd, timer);
      std::uint32_t frame = beginTimed(cmd, timer, "frame");
      beginPass(cmd, pass);

      std::uint32_t t = beginTimed(cmd, timer, "room");
      bindProgram(cmd, roomProg, descs.set);
      for (std::uint32_t s = 0; s < roomData.surfaces.size(); ++s) {
        vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(s), &s);
        drawMeshRange(cmd, room, roomData.surfaces[s].firstIndex, roomData.surfaces[s].indexCount);
      }
      endTimed(cmd, timer, t);

      t = beginTimed(cmd, timer, "overlay");
      bindProgram(cmd, crossProg, descs.set);
      drawFullscreen(cmd);
      endTimed(cmd, timer, t);

      endPass(cmd);
      endTimed(cmd, timer, frame);
    };

    std::vector<std::uint8_t> rgba = renderOnce(dev, target, uniform, params, record);
    readPassTimer(dev, timer);
    timePass(dev, WARMUP_FRAMES, 1, [&](VkCommandBuffer cmd) { record(cmd, params); }, 1);
    timer.history.clear();
    timer.historyNames.clear();
    timer.pending = false;
    for (std::uint32_t i = 0; i < TIMED_FRAMES; ++i) {
      timePass(dev, 0, 1, [&](VkCommandBuffer cmd) { record(cmd, params); }, 1);
      readPassTimer(dev, timer);
    }

    std::cout << std::fixed << std::setprecision(3);
    std::cout << label("gpu") << dev.props.deviceName << "\n";
    std::cout << label("room") << roomData.surfaces.size() << " surfaces, "
              << roomData.mesh.vertices.size() << " vertices, " << roomData.mesh.indices.size() / 3
              << " triangles\n";
    if (startAim.w >= AIM_HIT)
      std::cout << label("aim") << roomData.surfaces[static_cast<std::size_t>(startAim.z)].name
                << " at tray (" << startAim.x << ", " << startAim.y << ") m\n";
    std::cout << label("resolution") << WIDTH << "x" << HEIGHT << ", vsync off (offscreen)\n";
    printPassTable(timer);

    if (!args.save.empty()) {
      writePng(args.save, rgba, target.width, target.height);
      std::cout << label("saved") << args.save << std::endl;
    }

    if (!args.headless) {
      Window win = createSwapchain(dev, handle);

      FrameHooks hooks{};
      hooks.record    = record;
      hooks.shaders   = { "room.vert", "room.frag", "crosshair.frag" };
      hooks.savePath  = std::string(REPORT_DIR) + "/room.png";
      hooks.fly       = &cam;
      hooks.extraKeys = "mode 0 marble, 1 tray uv, 2 pixel footprint, 3 normals\n"
                        "left-drag on a surface records a drag, printed on release\n"
                        "F3 shows the aim ring and drag line";
      hooks.onReload  = [&](const std::vector<std::string>&) {
        reloadProgram(dev, roomProg);
        reloadProgram(dev, crossProg);
      };

      hooks.onKey = [&](int key, Params&) {
        if (key != GLFW_KEY_F3) return;
        showAim = !showAim;
        std::cout << label("aim overlay") << (showAim ? "on" : "off") << std::endl;
      };

      // Left button: press starts a drag at the aimed point, release reports it.
      // This is where Mixwell strokes will be recorded.
      bool      wasDown  = false;
      bool      dragging = false;
      Stopwatch sinceTitle;
      hooks.onFrame = [&](Params& live) {
        // runWindow waits for each frame's submit, so last frame's timestamps are ready.
        readPassTimer(dev, timer);
        if (sinceTitle.ms() >= TITLE_EVERY_MS) {
          sinceTitle.restart();
          glfwSetWindowTitle(handle, passTitle(timer).c_str());
        }

        bool      down = glfwGetMouseButton(handle, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
        glm::vec4 aim  = aimAt(roomData, cam);
        bool      hit  = aim.w == AIM_HIT;

        if (down && !wasDown && hit) {
          dragging      = true;
          live.dragFrom = glm::vec4(aim.x, aim.y, aim.z, 0.0f);
        }
        if (!down && dragging) {
          dragging = false;
          std::cout << label("drag") << roomData.surfaces[static_cast<std::size_t>(live.dragFrom.z)].name
                    << " from (" << live.dragFrom.x << ", " << live.dragFrom.y << ")";
          if (hit && aim.z == live.dragFrom.z)
            std::cout << " to (" << aim.x << ", " << aim.y << "), "
                      << glm::length(glm::vec2(aim) - glm::vec2(live.dragFrom)) << " m";
          else
            std::cout << ", released off that surface";
          std::cout << std::endl;
        }
        wasDown = down;

        if (dragging) aim.w += AIM_HELD;
        live.aim = showAim ? aim : glm::vec4(0.0f);
      };

      runWindow(dev, win, target, uniform, params, args, hooks);
      destroySwapchain(dev, win);
      printPassTable(timer);
    }

    destroyPassTimer(dev, timer);
    destroyMesh(dev, room);
    destroyProgram(dev, crossProg);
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
