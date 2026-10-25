#include "core/Frame.h"
#include "core/Geometry.h"
#include "core/PassTimer.h"
#include "core/Sampler.h"
#include "core/Timer.h"
#include "utils/BakeAtlas.h"
#include "utils/Color.h"
#include "utils/Stroke.h"
#include "utils/StrokeGrid.h"
#include "utils/image.h"

#include <algorithm>
#include <cmath>
#include <cstring>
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

static constexpr std::uint32_t MAX_STROKES  = 4096;
static constexpr float         TINE_RADIUS  = 0.03f;  // metres, for strokes from the mouse
static constexpr float         MIN_STROKE   = 0.01f;  // metres: shorter drags are clicks, not strokes
static constexpr float         CELL_SIZE    = 0.25f;  // metres: stroke grid cell edge (--opt cell=)

static constexpr float         BAKE_RES      = 256.0f;  // bake texels per metre (--opt bakeres=)
static constexpr float         BAKE_MARGIN   = 0.5f;    // metres baked around each tray
static constexpr std::uint32_t BAKE_MAX_SIDE = 8192;    // atlas width limit, texels
static constexpr std::uint32_t HYBRID_RECENT = 8;       // hybrid: strokes kept direct (--opt recent=)

static const char* METHOD_NAMES[METHOD_COUNT] = { "direct", "baked", "hybrid", "select" };

static constexpr std::uint32_t MARBLE_DEFAULT_GRID    = 2;  // marble()'s n x n grid when knob = 0
static constexpr std::uint32_t MARBLE_HYBRID_MAX_GRID = 4;  // MW_HYBRID_MAX_GRID: hybrid/select cap

static constexpr std::uint32_t TIMED_PASSES  = 8;
static constexpr std::uint32_t TIMED_FRAMES  = 240;  // headless: frames measured per pass (--opt frames=)
static constexpr double        TITLE_EVERY_MS = 500.0;

// One surface of the room: a run of the room mesh's indices with its own tray uv.
struct Surface {
  const char*   name       = "";
  std::uint32_t firstIndex = 0;
  std::uint32_t indexCount = 0;
  glm::vec2     traySize{0.0f};  // metres: the tray spans [0, traySize]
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
    glm::vec2     tray(0.0f);
    for (const Vertex& v : part.vertices) tray = glm::max(tray, v.uv);
    room.surfaces.push_back({ name, first, static_cast<std::uint32_t>(part.indices.size()), tray });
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

    std::uint32_t width  = args.width ? args.width : WIDTH;
    std::uint32_t height = args.height ? args.height : HEIGHT;

    GLFWwindow* handle =
      args.headless ? nullptr : createHiddenWindow("Infinite Marbled Castle", width, height);

    Device dev    = createDevice(handle);
    Target target = createTarget(dev, width, height, true);
    Pass   pass   = createTargetPass(dev, target, Load::Clear, SKY);

    Buffer uniform = createBuffer(dev, sizeof(Params), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    // Set 0 draws the room (tex0 = the bake atlas); set 1 draws the bake itself, which must not
    // see the atlas it renders into, so its tex0 stays the dummy.
    Descriptors      descs  = createDescriptors(dev, uniform, 2);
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

    // --opt eye=x,y,z / look=x,y,z place the camera (metres), e.g. for close-up comparisons.
    auto vec3Option = [&](const char* name, glm::vec3 fallback) {
      if (!args.options.count(name)) return fallback;
      glm::vec3          v{};
      std::istringstream in(args.options.at(name));
      char               c1 = 0, c2 = 0;
      if (!(in >> v.x >> c1 >> v.y >> c2 >> v.z) || c1 != ',' || c2 != ',')
        throw std::runtime_error(std::string("--opt ") + name + "= wants x,y,z");
      return v;
    };
    glm::vec3 eye  = vec3Option("eye", glm::vec3(0.0f, 1.6f, 3.5f));
    glm::vec3 look = vec3Option("look", glm::vec3(0.0f, 1.4f, -ROOM / 2.0f));
    if (glm::length(look - eye) < 1e-6f) throw std::runtime_error("--opt look= must differ from eye");
    FlyCamera cam = FlyCamera::looking(eye, look);

    Params params{};
    params.resolution = glm::vec2(width, height);
    params.time       = args.time;
    params.mode       = args.mode;
    params.knob       = args.knob;
    params.knobf      = args.knobf;
    params.light      = glm::vec4(glm::normalize(glm::vec3(0.4f, 0.8f, 0.5f)), 0.0f);
    params.eye        = glm::vec4(cam.eye(), 1.0f);
    params.view       = cam.view();
    params.proj       = perspectiveReversedZ(glm::radians(FOV_DEG),
                                             static_cast<float>(width) / static_cast<float>(height),
                                             NEAR, FAR);

    // The aim ring, drag line and stroke lines are a debug overlay, off until F3
    // (or --opt overlay=1). Picking and stroke recording run either way.
    bool      showAim  = args.options.count("overlay") > 0 && args.options.at("overlay") != "0";
    glm::vec4 startAim = aimAt(roomData, cam);
    params.aim         = startAim + glm::vec4(0.0f, 0.0f, 0.0f, showAim ? AIM_SHOW : 0.0f);

    // Strokes, oldest first, mirrored into a storage buffer that strokes.glsl reads.
    std::vector<Stroke> strokes;
    if (args.options.count("strokes")) strokes = loadStrokes(args.options.at("strokes"));
    if (strokes.size() > MAX_STROKES)
      throw std::runtime_error("more than " + std::to_string(MAX_STROKES) + " strokes");
    Buffer strokeBuffer = createBuffer(dev, sizeof(StrokeHeader) + MAX_STROKES * sizeof(Stroke),
                                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    for (VkDescriptorSet set : descs.sets) bindStorage(dev, set, 0, strokeBuffer);

    // The stroke grid (strokes.glsl's binned walk), rebuilt on the CPU whenever the strokes
    // change. --opt binning=0 keeps the header only, so the shader walks every stroke.
    bool  binning  = !(args.options.count("binning") && args.options.at("binning") == "0");
    float cellSize = args.options.count("cell") ? std::stof(args.options.at("cell")) : CELL_SIZE;
    std::vector<glm::vec2> traySizes;
    for (const Surface& s : roomData.surfaces) traySizes.push_back(s.traySize);
    Buffer    gridBuffer = createBuffer(dev, 1 << 20, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    GridStats gridStats{};
    for (VkDescriptorSet set : descs.sets) bindStorage(dev, set, 1, gridBuffer);

    // The bake: strokes [0, baked) rendered into one mipmapped sRGB atlas, a region per surface.
    // Moving `baked` re-bakes only the tiles the strokes it crosses can reach (exact).
    float         bakeRes = args.options.count("bakeres") ? std::stof(args.options.at("bakeres")) : BAKE_RES;
    std::uint32_t maxSide = std::min(BAKE_MAX_SIDE, dev.props.limits.maxImageDimension2D);
    BakeAtlas     atlasLayout = packBakeAtlas(traySizes, bakeRes, BAKE_MARGIN, maxSide);
    if (atlasLayout.height > maxSide)
      throw std::runtime_error("the bake atlas is taller than " + std::to_string(maxSide) +
                               " texels; lower --opt bakeres");
    Texture  atlas    = createRenderTexture(dev, atlasLayout.width, atlasLayout.height,
                                            VK_FORMAT_R8G8B8A8_SRGB,
                                            fullMipCount(atlasLayout.width, atlasLayout.height));
    Pass     bakePass = createPass(dev, { { &atlas, Load::Keep } });
    Samplers samplers = createSamplers(dev);
    bindTexture(dev, descs.sets[0], 0, atlas.view, samplers.get(Filter::Aniso16, Wrap::Clamp));

    VertexLayout rectLayout{};
    rectLayout.binding(0, sizeof(glm::uvec4), VK_VERTEX_INPUT_RATE_INSTANCE)
              .attr(0, 0, VK_FORMAT_R32G32B32A32_UINT, 0);
    Program   bakeProg   = createProgram(dev, bakePass, layout, "bake.vert", "bake.frag", rectLayout);
    BakeTiles tiles      = bakeTiles(atlasLayout);
    Buffer    rectBuffer = createBuffer(dev, std::max<std::size_t>(tiles.dirty.size(), 1) * sizeof(glm::uvec4),
                                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);

    std::uint32_t method = METHOD_DIRECT;
    if (args.options.count("method")) {
      std::string name = args.options.at("method");
      while (method < METHOD_COUNT && name != METHOD_NAMES[method]) ++method;
      if (method == METHOD_COUNT)
        throw std::runtime_error("--opt method= takes direct, baked, hybrid or select, not " + name);
    }
    std::uint32_t recent = args.options.count("recent") ? std::stoul(args.options.at("recent")) : HYBRID_RECENT;
    bool          rebakeAll  = args.options.count("rebake") && args.options.at("rebake") == "all";
    std::uint32_t baked      = 0;  // strokes in the atlas once the pending tiles are baked
    std::uint32_t lastTiles  = 0;  // tiles drawn by the last bake
    for (std::uint32_t s = 0; s < traySizes.size(); ++s) markSurface(atlasLayout, s, tiles);  // base paint

    auto reach = [](const Stroke& s) { return MIXWELL_MASK_R_FACTOR * s.r + GRID_PAD; };
    // Moves the bake boundary to `target`, marking the tiles of every stroke it crosses.
    auto setBaked = [&](std::uint32_t target) {
      target = std::min<std::uint32_t>(target, static_cast<std::uint32_t>(strokes.size()));
      for (std::uint32_t i = std::min(target, baked); i < std::max(target, baked); ++i)
        markStroke(atlasLayout, strokes[i], reach(strokes[i]), tiles);
      baked = target;
    };
    // Before a stroke leaves the list: if it is in the bake, the bake has to lose it.
    auto removing = [&](std::uint32_t index) {
      if (index >= baked) return;
      for (std::uint32_t i = index; i < baked; ++i) markStroke(atlasLayout, strokes[i], reach(strokes[i]), tiles);
      baked = index;
    };
    // After the strokes change: baked shows everything; hybrid and select re-bake once more
    // than `recent` strokes are waiting; direct leaves the bake alone.
    auto usesRecent = [&] { return method == METHOD_HYBRID || method == METHOD_SELECT; };
    auto bakePolicy = [&] {
      auto count = static_cast<std::uint32_t>(strokes.size());
      if (method == METHOD_BAKED) setBaked(count);
      if (usesRecent() && count - baked > recent) setBaked(count);
    };
    if (method == METHOD_BAKED) setBaked(static_cast<std::uint32_t>(strokes.size()));
    if (usesRecent())
      setBaked(static_cast<std::uint32_t>(strokes.size()) - std::min<std::uint32_t>(recent, strokes.size()));

    // Frames are submitted and waited for one at a time, so neither buffer is in use here.
    auto uploadStrokes = [&] {
      StrokeHeader header{};
      header.count     = static_cast<std::uint32_t>(strokes.size());
      header.baked     = baked;
      header.method    = method;
      header.atlasSize = glm::vec2(atlasLayout.width, atlasLayout.height);
      for (std::size_t s = 0; s < atlasLayout.regions.size(); ++s) {
        const BakeRegion& r    = atlasLayout.regions[s];
        glm::vec2         size = header.atlasSize;
        float             tpm  = atlasLayout.texelsPerMetre;
        header.bake[s].map     = glm::vec4(glm::vec2(tpm) / size, (glm::vec2(r.origin) - r.trayMin * tpm) / size);
        header.bake[s].covers  = glm::vec4(r.trayMin, r.trayMax);
      }
      auto* bytes  = static_cast<std::uint8_t*>(strokeBuffer.mapped);
      std::memcpy(bytes, &header, sizeof(header));
      if (!strokes.empty())
        std::memcpy(bytes + sizeof(header), strokes.data(), strokes.size() * sizeof(Stroke));

      std::vector<std::uint32_t> grid = buildStrokeGrid(strokes, traySizes, cellSize, binning, &gridStats);
      VkDeviceSize               need = grid.size() * sizeof(std::uint32_t);
      if (need > gridBuffer.size) {
        vkDeviceWaitIdle(dev.device);
        destroyBuffer(dev, gridBuffer);
        gridBuffer = createBuffer(dev, std::max(need, 2 * gridBuffer.size), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        for (VkDescriptorSet set : descs.sets) bindStorage(dev, set, 1, gridBuffer);
      }
      std::memcpy(gridBuffer.mapped, grid.data(), need);
    };
    uploadStrokes();

    // Every pass gets a GPU timestamp pair; "frame" spans all of them.
    PassTimer timer  = createPassTimer(dev, TIMED_PASSES);
    auto      record = [&](VkCommandBuffer cmd, const Params&) {
      resetPassTimer(cmd, timer);
      std::uint32_t frame = beginTimed(cmd, timer, "frame");

      if (rebakeAll)
        for (std::uint32_t s = 0; s < traySizes.size(); ++s) markSurface(atlasLayout, s, tiles);
      if (std::find(tiles.dirty.begin(), tiles.dirty.end(), true) != tiles.dirty.end()) {
        std::uint32_t t = beginTimed(cmd, timer, "bake");
        beginPass(cmd, bakePass);
        bindProgram(cmd, bakeProg, descs.sets[1]);
        VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &rectBuffer.handle, &zero);
        auto*         rects = static_cast<glm::uvec4*>(rectBuffer.mapped);
        std::uint32_t drawn = 0;
        for (std::uint32_t s = 0; s < traySizes.size(); ++s) {
          std::vector<glm::uvec4> mine = dirtyRects(atlasLayout, tiles, s);
          if (mine.empty()) continue;
          std::copy(mine.begin(), mine.end(), rects + drawn);
          vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                             sizeof(s), &s);
          vkCmdDraw(cmd, 6, static_cast<std::uint32_t>(mine.size()), 0, drawn);
          drawn += static_cast<std::uint32_t>(mine.size());
        }
        endPass(cmd);
        generateMips(cmd, atlas);
        endTimed(cmd, timer, t);
        std::fill(tiles.dirty.begin(), tiles.dirty.end(), false);
        lastTiles = drawn;
      }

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

    // --opt accumulate=N: a reference image from N short frames instead of one long one (a
    // single many-sample frame can run long enough for the driver to reset the GPU). Each
    // frame shifts the whole image by a sub-stratum offset, so marble()'s n x n grid lands on
    // jittered points inside its strata; the average is a jittered stratified box filter over
    // each pixel with N * n * n samples. Averaged in linear light.
    if (args.options.count("accumulate")) {
      std::uint32_t frames = std::stoul(args.options.at("accumulate"));
      std::uint32_t grid   = args.knob ? args.knob : MARBLE_DEFAULT_GRID;
      if (usesRecent()) grid = std::min(grid, MARBLE_HYBRID_MAX_GRID);
      Stopwatch     watch;
      std::vector<double> sum(std::size_t(width) * height * 3, 0.0);
      glm::mat4           proj = params.proj;
      for (std::uint32_t i = 0; i < frames; ++i) {
        // R2 low-discrepancy sequence in [0, 1)^2, centred on the stratum.
        glm::dvec2 r = glm::fract(glm::dvec2(0.5) + double(i) * glm::dvec2(0.7548776662466927, 0.5698402909980532));
        glm::dvec2 o = (r - 0.5) / double(grid);  // pixels
        Params     p = params;
        p.proj[2][0] = proj[2][0] - static_cast<float>(2.0 * o.x / width);
        p.proj[2][1] = proj[2][1] - static_cast<float>(2.0 * o.y / height);
        std::vector<std::uint8_t> frame = renderOnce(dev, target, uniform, p, record);
        for (std::size_t px = 0; px < std::size_t(width) * height; ++px)
          for (int c = 0; c < 3; ++c) sum[3 * px + c] += byteToLinear(frame[4 * px + c]);
      }
      for (std::size_t px = 0; px < std::size_t(width) * height; ++px)
        for (int c = 0; c < 3; ++c)
          rgba[4 * px + c] = static_cast<std::uint8_t>(toByte(linearToSrgb(sum[3 * px + c] / frames)));
      std::cout << label("accumulated") << frames << " frames x " << grid * grid << " samples = "
                << frames * grid * grid << " samples a pixel in " << std::fixed << std::setprecision(1)
                << watch.ms() / 1000.0 << " s" << std::endl;
    }

    // --opt bakecheck=1: move the bake boundary over the strokes not yet baked, re-baking only
    // their tiles, then re-bake everything, and compare the two atlases byte for byte.
    if (args.options.count("bakecheck")) {
      std::uint32_t from = baked;
      setBaked(static_cast<std::uint32_t>(strokes.size()));
      uploadStrokes();
      renderOnce(dev, target, uniform, params, record);
      std::uint32_t             partial = lastTiles;
      std::vector<std::uint8_t> stepped = readTextureBytes(dev, atlas, 0);
      for (std::uint32_t s = 0; s < traySizes.size(); ++s) markSurface(atlasLayout, s, tiles);
      renderOnce(dev, target, uniform, params, record);
      std::vector<std::uint8_t> full = readTextureBytes(dev, atlas, 0);
      std::size_t               differ = 0;
      for (std::size_t i = 0; i < full.size(); ++i) differ += full[i] != stepped[i];
      std::cout << label("bake check") << "baked " << from << " -> " << baked << " re-baked "
                << partial << " of " << lastTiles << " tiles; " << differ
                << " atlas bytes differ from a full bake " << (differ ? "FAIL" : "PASS") << std::endl;
    }
    timePass(dev, WARMUP_FRAMES, 1, [&](VkCommandBuffer cmd) { record(cmd, params); }, 1);
    timer.history.clear();
    timer.historyNames.clear();
    timer.pending = false;
    std::uint32_t timedFrames = args.options.count("frames") ? std::stoul(args.options.at("frames")) : TIMED_FRAMES;
    for (std::uint32_t i = 0; i < timedFrames; ++i) {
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
    std::cout << label("strokes") << strokes.size() << " loaded"
              << (showAim ? ", overlay on" : "") << "\n";
    if (binning)
      std::cout << label("stroke grid") << cellSize << " m cells: " << gridStats.cells << " cells, "
                << std::setprecision(1) << gridStats.meanPerCell << " strokes a cell on average, "
                << gridStats.maxPerCell << " at most\n" << std::setprecision(3);
    else
      std::cout << label("stroke grid") << "off: every pixel walks every stroke on its surface\n";
    std::cout << label("bake") << METHOD_NAMES[method] << ", atlas " << atlasLayout.width << "x"
              << atlasLayout.height << " (" << std::setprecision(0)
              << atlasLayout.texelsPerMetre << " texels/m, "
              << atlasLayout.width * double(atlasLayout.height) * 4.0 * 4.0 / 3.0 / (1 << 20)
              << " MB with mips), " << baked << " of " << strokes.size() << " strokes baked"
              << (usesRecent() ? ", " + std::to_string(recent) + " kept direct" : "")
              << "\n" << std::setprecision(3);
    std::cout << label("resolution") << width << "x" << height << ", vsync off (offscreen)\n";
    printPassTable(timer);

    if (!args.save.empty()) {
      writePng(args.save, rgba, target.width, target.height);
      std::cout << label("saved") << args.save << std::endl;
    }

    if (!args.headless) {
      Window win = createSwapchain(dev, handle);

      FrameHooks hooks{};
      hooks.record    = record;
      hooks.shaders   = { "room.vert", "room.frag", "crosshair.frag", "bake.vert", "bake.frag" };
      hooks.savePath  = std::string(REPORT_DIR) + "/room.png";
      hooks.fly       = &cam;
      hooks.extraKeys = "mode 0 marble, 1 tray uv, 2 pixel footprint, 3 normals\n"
                        "left-drag on a surface adds a stroke; Backspace undoes, Delete clears,\n"
                        "F5 saves them to report/strokes.txt\n"
                        "F3 shows the aim ring, the drag and the strokes\n"
                        "M cycles direct / baked / hybrid / select, B bakes every stroke now";
      hooks.onReload  = [&](const std::vector<std::string>&) {
        reloadProgram(dev, roomProg);
        reloadProgram(dev, crossProg);
        reloadProgram(dev, bakeProg);
        // The marbling code may have changed: bake everything again.
        for (std::uint32_t s = 0; s < traySizes.size(); ++s) markSurface(atlasLayout, s, tiles);
      };

      hooks.onKey = [&](int key, Params&) {
        if (key == GLFW_KEY_F3) {
          showAim = !showAim;
          std::cout << label("overlay") << (showAim ? "on" : "off") << std::endl;
        } else if (key == GLFW_KEY_M) {
          method = (method + 1) % METHOD_COUNT;
          bakePolicy();
          uploadStrokes();
          std::cout << label("method") << METHOD_NAMES[method] << ", " << baked << " of "
                    << strokes.size() << " strokes baked" << std::endl;
        } else if (key == GLFW_KEY_B) {
          setBaked(static_cast<std::uint32_t>(strokes.size()));
          uploadStrokes();
          std::cout << label("bake") << baked << " strokes" << std::endl;
        } else if (key == GLFW_KEY_BACKSPACE && !strokes.empty()) {
          removing(static_cast<std::uint32_t>(strokes.size() - 1));
          strokes.pop_back();
          bakePolicy();
          uploadStrokes();
          std::cout << label("undo") << strokes.size() << " strokes left" << std::endl;
        } else if (key == GLFW_KEY_DELETE) {
          removing(0);
          strokes.clear();
          uploadStrokes();
          std::cout << label("cleared") << "all strokes" << std::endl;
        } else if (key == GLFW_KEY_F5) {
          std::string path = std::string(REPORT_DIR) + "/strokes.txt";
          saveStrokes(path, strokes);
          std::cout << label("saved") << strokes.size() << " strokes to " << path << std::endl;
        }
      };

      // Left button: press starts a drag at the aimed point; release on the same surface
      // turns it into a segment stroke (a tine dragged from a to b).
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
          Stroke stroke{};
          stroke.a       = glm::vec2(live.dragFrom);
          stroke.b       = glm::vec2(aim);
          stroke.r       = TINE_RADIUS;
          stroke.surface = static_cast<std::uint32_t>(live.dragFrom.z);
          stroke.brush   = BRUSH_SEGMENT;
          float length   = glm::length(stroke.b - stroke.a);
          std::cout << label("stroke") << roomData.surfaces[stroke.surface].name << " from ("
                    << stroke.a.x << ", " << stroke.a.y << ")";
          if (!hit || aim.z != live.dragFrom.z) {
            std::cout << ": released off that surface, dropped";
          } else if (length < MIN_STROKE) {
            std::cout << ": too short, dropped";
          } else if (strokes.size() >= MAX_STROKES) {
            std::cout << ": buffer full (" << MAX_STROKES << "), dropped";
          } else {
            strokes.push_back(stroke);
            bakePolicy();
            uploadStrokes();
            std::cout << " to (" << stroke.b.x << ", " << stroke.b.y << "), " << length << " m, #"
                      << strokes.size();
          }
          std::cout << std::endl;
        }
        wasDown = down;

        if (dragging) aim.w += AIM_HELD;
        if (showAim) aim.w += AIM_SHOW;
        live.aim = aim;
      };

      runWindow(dev, win, target, uniform, params, args, hooks);
      destroySwapchain(dev, win);
      printPassTable(timer);
    }

    destroyBuffer(dev, rectBuffer);
    destroyProgram(dev, bakeProg);
    destroySamplers(dev, samplers);
    destroyPass(dev, bakePass);
    destroyTexture(dev, atlas);
    destroyBuffer(dev, gridBuffer);
    destroyBuffer(dev, strokeBuffer);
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
