#include "core/Texture.h"

#include "core/Buffer.h"
#include "core/Target.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

static bool isRgba8(VkFormat format) {
  return format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_R8G8B8A8_SRGB;
}

std::uint32_t texelBytes(VkFormat format) {
  switch (format) {
    case VK_FORMAT_R8G8B8A8_UNORM:
    case VK_FORMAT_R8G8B8A8_SRGB:       return 4;
    case VK_FORMAT_R8_UNORM:            return 1;
    case VK_FORMAT_R16_SFLOAT:          return 2;
    case VK_FORMAT_R16G16B16A16_SFLOAT: return 8;
    case VK_FORMAT_R32_SFLOAT:          return 4;
    case VK_FORMAT_R32G32B32A32_SFLOAT: return 16;
    default: throw std::runtime_error("texture format not supported by this lab's core");
  }
}

std::uint32_t channelCount(VkFormat format) {
  switch (format) {
    case VK_FORMAT_R8_UNORM:
    case VK_FORMAT_R16_SFLOAT:
    case VK_FORMAT_R32_SFLOAT: return 1;
    default:                   return 4;
  }
}

const char* formatName(VkFormat format) {
  switch (format) {
    case VK_FORMAT_R8G8B8A8_UNORM:      return "R8G8B8A8_UNORM";
    case VK_FORMAT_R8G8B8A8_SRGB:       return "R8G8B8A8_SRGB";
    case VK_FORMAT_R8_UNORM:            return "R8_UNORM";
    case VK_FORMAT_R16_SFLOAT:          return "R16_SFLOAT";
    case VK_FORMAT_R16G16B16A16_SFLOAT: return "R16G16B16A16_SFLOAT";
    case VK_FORMAT_R32_SFLOAT:          return "R32_SFLOAT";
    case VK_FORMAT_R32G32B32A32_SFLOAT: return "R32G32B32A32_SFLOAT";
    case VK_FORMAT_D32_SFLOAT:          return "D32_SFLOAT";
    default:                            return "(another format)";
  }
}

std::uint32_t fullMipCount(std::uint32_t width, std::uint32_t height) {
  std::uint32_t levels = 1;
  for (std::uint32_t size = std::max(width, height); size > 1; size /= 2) ++levels;
  return levels;
}

std::uint32_t levelWidth(const Texture& texture, std::uint32_t level) {
  return std::max(texture.width >> level, 1u);
}

std::uint32_t levelHeight(const Texture& texture, std::uint32_t level) {
  return std::max(texture.height >> level, 1u);
}

static void createViews(const Device& dev, Texture& texture) {
  if (!isRgba8(texture.format)) return;
  VkFormat other = texture.format == VK_FORMAT_R8G8B8A8_SRGB ? VK_FORMAT_R8G8B8A8_UNORM
                                                             : VK_FORMAT_R8G8B8A8_SRGB;
  VkImageView second = createView(dev, texture.image, other, VK_IMAGE_ASPECT_COLOR_BIT,
                                  texture.levels);
  texture.srgbView  = texture.format == VK_FORMAT_R8G8B8A8_SRGB ? texture.view : second;
  texture.unormView = texture.format == VK_FORMAT_R8G8B8A8_SRGB ? second : texture.view;
}

static void checkLevels(const std::vector<Image>& levels, std::uint32_t width, std::uint32_t height,
                        std::uint32_t maxLevels)
{
  if (levels.empty()) throw std::runtime_error("a texture needs at least one level");
  if (levels.size() > maxLevels) throw std::runtime_error("more levels than the texture has");
  for (std::size_t i = 0; i < levels.size(); ++i) {
    std::uint32_t w = std::max(width >> i, 1u);
    std::uint32_t h = std::max(height >> i, 1u);
    if (levels[i].width != w || levels[i].height != h || levels[i].rgba.size() != std::size_t(w) * h * 4)
      throw std::runtime_error("mip level " + std::to_string(i) + " should be " + std::to_string(w) +
                               "x" + std::to_string(h) + " RGBA8");
  }
}

static void copyLevels(const Device& dev, const Texture& texture, const std::vector<Image>& levels,
                       VkImageLayout from)
{
  VkDeviceSize total = 0;
  for (const Image& level : levels) total += level.rgba.size();
  Buffer staging = createBuffer(dev, total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);

  std::vector<VkBufferImageCopy> regions;
  VkDeviceSize                   offset = 0;
  for (std::size_t i = 0; i < levels.size(); ++i) {
    std::memcpy(static_cast<std::uint8_t*>(staging.mapped) + offset, levels[i].rgba.data(),
                levels[i].rgba.size());
    VkBufferImageCopy region{};
    region.bufferOffset     = offset;
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, static_cast<std::uint32_t>(i), 0, 1 };
    region.imageExtent      = { levels[i].width, levels[i].height, 1 };
    regions.push_back(region);
    offset += levels[i].rgba.size();
  }

  std::uint32_t count = static_cast<std::uint32_t>(levels.size());
  submitNow(dev, [&](VkCommandBuffer cmd) {
    transitionImage(cmd, texture.image, VK_IMAGE_ASPECT_COLOR_BIT, from,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, count);
    vkCmdCopyBufferToImage(cmd, staging.handle, texture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           count, regions.data());
    transitionImage(cmd, texture.image, VK_IMAGE_ASPECT_COLOR_BIT,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    0, count);
  });
  destroyBuffer(dev, staging);
}

Texture createTexture(const Device& dev, const std::vector<Image>& levels, VkFormat format) {
  if (!isRgba8(format))
    throw std::runtime_error("createTexture takes R8G8B8A8_SRGB or R8G8B8A8_UNORM");
  if (levels.empty()) throw std::runtime_error("a texture needs at least one level");

  Texture texture{};
  texture.format = format;
  texture.width  = levels[0].width;
  texture.height = levels[0].height;
  texture.levels = static_cast<std::uint32_t>(levels.size());
  checkLevels(levels, texture.width, texture.height, fullMipCount(texture.width, texture.height));

  createImage(dev, texture.width, texture.height, texture.levels, format,
              VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
              VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT, texture.image,
              texture.memory, texture.view);
  createViews(dev, texture);
  copyLevels(dev, texture, levels, VK_IMAGE_LAYOUT_UNDEFINED);
  return texture;
}

Texture createRenderTexture(const Device& dev, std::uint32_t width, std::uint32_t height,
                            VkFormat format, std::uint32_t levels)
{
  if (levels == 0 || levels > fullMipCount(width, height))
    throw std::runtime_error("createRenderTexture: bad level count");
  texelBytes(format);

  VkFormatProperties support{};
  vkGetPhysicalDeviceFormatProperties(dev.gpu, format, &support);
  if (!(support.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT))
    throw std::runtime_error(std::string("this GPU cannot render to ") + formatName(format));

  Texture texture{};
  texture.format       = format;
  texture.width        = width;
  texture.height       = height;
  texture.levels       = levels;
  texture.renderTarget = true;

  if (levels > 1) {
    VkFormatProperties props{};
    vkGetPhysicalDeviceFormatProperties(dev.gpu, format, &props);
    VkFormatFeatureFlags need = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT |
                                VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    if ((props.optimalTilingFeatures & need) != need)
      throw std::runtime_error(std::string("this GPU cannot blit mips of ") + formatName(format));
  }

  createImage(dev, width, height, levels, format,
              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
              VK_IMAGE_ASPECT_COLOR_BIT, isRgba8(format) ? VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT : 0,
              texture.image, texture.memory, texture.view);
  createViews(dev, texture);
  texture.attachView = levels > 1
    ? createView(dev, texture.image, format, VK_IMAGE_ASPECT_COLOR_BIT, 1)
    : texture.view;

  submitNow(dev, [&](VkCommandBuffer cmd) {
    transitionImage(cmd, texture.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkClearColorValue       zero{};
    VkImageSubresourceRange range{ VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, 1 };
    vkCmdClearColorImage(cmd, texture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);
    transitionImage(cmd, texture.image, VK_IMAGE_ASPECT_COLOR_BIT,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  });
  return texture;
}

void generateMips(VkCommandBuffer cmd, const Texture& texture) {
  constexpr VkImageAspectFlags COLOR = VK_IMAGE_ASPECT_COLOR_BIT;
  constexpr VkImageLayout      READ  = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  for (std::uint32_t level = 1; level < texture.levels; ++level) {
    transitionImage(cmd, texture.image, COLOR, READ, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, level - 1, 1);
    transitionImage(cmd, texture.image, COLOR, READ, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, level, 1);

    VkImageBlit blit{};
    blit.srcSubresource = { COLOR, level - 1, 0, 1 };
    blit.srcOffsets[1]  = { static_cast<std::int32_t>(levelWidth(texture, level - 1)),
                            static_cast<std::int32_t>(levelHeight(texture, level - 1)), 1 };
    blit.dstSubresource = { COLOR, level, 0, 1 };
    blit.dstOffsets[1]  = { static_cast<std::int32_t>(levelWidth(texture, level)),
                            static_cast<std::int32_t>(levelHeight(texture, level)), 1 };
    vkCmdBlitImage(cmd, texture.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, texture.image,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

    transitionImage(cmd, texture.image, COLOR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, READ, level - 1, 1);
    transitionImage(cmd, texture.image, COLOR, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, READ, level, 1);
  }
}

// The blits from level-1 to level, the whole level or the given regions.
static void blitLevel(VkCommandBuffer cmd, const Texture& texture, std::uint32_t level,
                      const std::vector<VkImageBlit>& blits)
{
  constexpr VkImageAspectFlags COLOR = VK_IMAGE_ASPECT_COLOR_BIT;
  constexpr VkImageLayout      READ  = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  transitionImage(cmd, texture.image, COLOR, READ, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, level - 1, 1);
  transitionImage(cmd, texture.image, COLOR, READ, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, level, 1);
  vkCmdBlitImage(cmd, texture.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, texture.image,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<std::uint32_t>(blits.size()),
                 blits.data(), VK_FILTER_LINEAR);
  transitionImage(cmd, texture.image, COLOR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, READ, level - 1, 1);
  transitionImage(cmd, texture.image, COLOR, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, READ, level, 1);
}

static VkImageBlit levelBlit(std::uint32_t level, glm::uvec2 dst0, glm::uvec2 dst1, glm::uvec2 src0,
                             glm::uvec2 src1)
{
  VkImageBlit blit{};
  blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1 };
  blit.srcOffsets[0]  = { static_cast<std::int32_t>(src0.x), static_cast<std::int32_t>(src0.y), 0 };
  blit.srcOffsets[1]  = { static_cast<std::int32_t>(src1.x), static_cast<std::int32_t>(src1.y), 1 };
  blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 };
  blit.dstOffsets[0]  = { static_cast<std::int32_t>(dst0.x), static_cast<std::int32_t>(dst0.y), 0 };
  blit.dstOffsets[1]  = { static_cast<std::int32_t>(dst1.x), static_cast<std::int32_t>(dst1.y), 1 };
  return blit;
}

void generateMipsIn(VkCommandBuffer cmd, const Texture& texture, const std::vector<glm::uvec4>& rects) {
  constexpr std::uint32_t CELL = 64;  // texels a side, at every level
  std::vector<glm::uvec4> changed = rects;  // at level - 1
  for (std::uint32_t level = 1; level < texture.levels; ++level) {
    glm::uvec2 src(levelWidth(texture, level - 1), levelHeight(texture, level - 1));
    glm::uvec2 dst(levelWidth(texture, level), levelHeight(texture, level));
    if (src.x % 2 != 0 || src.y % 2 != 0) {
      // No longer an exact halving: whole levels from here, as generateMips does.
      for (std::uint32_t rest = level; rest < texture.levels; ++rest)
        blitLevel(cmd, texture, rest,
                  { levelBlit(rest, glm::uvec2(0), glm::uvec2(levelWidth(texture, rest), levelHeight(texture, rest)),
                              glm::uvec2(0), glm::uvec2(levelWidth(texture, rest - 1), levelHeight(texture, rest - 1))) });
      return;
    }
    if (changed.empty()) return;

    // The cells of this level over the changed texels of the one above, each once.
    glm::uvec2        cells((dst.x + CELL - 1) / CELL, (dst.y + CELL - 1) / CELL);
    std::vector<bool> marked(std::size_t(cells.x) * cells.y, false);
    for (const glm::uvec4& r : changed) {
      glm::uvec2 lo = glm::uvec2(r.x, r.y) / 2u / CELL;
      glm::uvec2 hi = (glm::uvec2(r.z, r.w) + 1u) / 2u;  // ceil(x1 / 2)
      hi            = glm::min((hi + CELL - 1u) / CELL, cells);
      for (std::uint32_t y = lo.y; y < hi.y; ++y)
        for (std::uint32_t x = lo.x; x < hi.x; ++x) marked[std::size_t(y) * cells.x + x] = true;
    }
    std::vector<VkImageBlit> blits;
    changed.clear();
    for (std::uint32_t y = 0; y < cells.y; ++y)
      for (std::uint32_t x = 0; x < cells.x; ++x) {
        if (!marked[std::size_t(y) * cells.x + x]) continue;
        glm::uvec2 d0(x * CELL, y * CELL);
        glm::uvec2 d1 = glm::min(d0 + CELL, dst);
        blits.push_back(levelBlit(level, d0, d1, 2u * d0, 2u * d1));
        changed.push_back({ d0.x, d0.y, d1.x, d1.y });
      }
    blitLevel(cmd, texture, level, blits);
  }
}

void copyTexels(VkCommandBuffer cmd, const Texture& from, const Texture& to,
                const std::vector<TexelCopy>& copies)
{
  if (copies.empty()) return;
  if (from.format != to.format) throw std::runtime_error("copyTexels: the textures differ in format");
  constexpr VkImageAspectFlags COLOR = VK_IMAGE_ASPECT_COLOR_BIT;
  constexpr VkImageLayout      READ  = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  std::vector<VkImageCopy> regions;
  for (const TexelCopy& c : copies) {
    VkImageCopy r{};
    r.srcSubresource = { COLOR, 0, 0, 1 };
    r.srcOffset      = { static_cast<std::int32_t>(c.src.x), static_cast<std::int32_t>(c.src.y), 0 };
    r.dstSubresource = { COLOR, 0, 0, 1 };
    r.dstOffset      = { static_cast<std::int32_t>(c.dst.x), static_cast<std::int32_t>(c.dst.y), 0 };
    r.extent         = { c.size.x, c.size.y, 1 };
    regions.push_back(r);
  }
  transitionImage(cmd, from.image, COLOR, READ, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, 1);
  transitionImage(cmd, to.image, COLOR, READ, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 1);
  vkCmdCopyImage(cmd, from.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to.image,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<std::uint32_t>(regions.size()), regions.data());
  transitionImage(cmd, from.image, COLOR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, READ, 0, 1);
  transitionImage(cmd, to.image, COLOR, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, READ, 0, 1);
}

void destroyTexture(const Device& dev, Texture& texture) {
  if (texture.image == VK_NULL_HANDLE) return;
  if (texture.attachView != VK_NULL_HANDLE && texture.attachView != texture.view)
    vkDestroyImageView(dev.device, texture.attachView, nullptr);
  if (texture.srgbView != VK_NULL_HANDLE && texture.srgbView != texture.view)
    vkDestroyImageView(dev.device, texture.srgbView, nullptr);
  if (texture.unormView != VK_NULL_HANDLE && texture.unormView != texture.view)
    vkDestroyImageView(dev.device, texture.unormView, nullptr);
  vkDestroyImageView(dev.device, texture.view, nullptr);
  vkDestroyImage(dev.device, texture.image, nullptr);
  vkFreeMemory(dev.device, texture.memory, nullptr);
  texture = Texture{};
}

void uploadTexture(const Device& dev, const Texture& texture, const std::vector<Image>& levels) {
  if (!isRgba8(texture.format)) throw std::runtime_error("uploadTexture takes RGBA8 textures only");
  checkLevels(levels, texture.width, texture.height, texture.levels);
  copyLevels(dev, texture, levels, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

std::vector<std::uint8_t> readTextureBytes(const Device& dev, const Texture& texture,
                                           std::uint32_t level)
{
  if (level >= texture.levels) throw std::runtime_error("readTexture: no such mip level");
  std::uint32_t w     = levelWidth(texture, level);
  std::uint32_t h     = levelHeight(texture, level);
  VkDeviceSize  bytes = static_cast<VkDeviceSize>(w) * h * texelBytes(texture.format);
  Buffer staging = createBuffer(dev, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);

  submitNow(dev, [&](VkCommandBuffer cmd) {
    transitionImage(cmd, texture.image, VK_IMAGE_ASPECT_COLOR_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    level, 1);
    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 };
    region.imageExtent      = { w, h, 1 };
    vkCmdCopyImageToBuffer(cmd, texture.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           staging.handle, 1, &region);
    transitionImage(cmd, texture.image, VK_IMAGE_ASPECT_COLOR_BIT,
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    level, 1);
    hostReadBarrier(cmd);
  });

  std::vector<std::uint8_t> out(static_cast<std::size_t>(bytes));
  std::memcpy(out.data(), staging.mapped, out.size());
  destroyBuffer(dev, staging);
  return out;
}

std::vector<std::uint8_t> readTexelBytes(const Device& dev, const Texture& texture, std::uint32_t level,
                                         std::uint32_t x, std::uint32_t y)
{
  if (level >= texture.levels) throw std::runtime_error("readTexel: no such mip level");
  x = std::min(x, levelWidth(texture, level) - 1);
  y = std::min(y, levelHeight(texture, level) - 1);
  VkDeviceSize bytes   = texelBytes(texture.format);
  Buffer       staging = createBuffer(dev, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
  submitNow(dev, [&](VkCommandBuffer cmd) {
    transitionImage(cmd, texture.image, VK_IMAGE_ASPECT_COLOR_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    level, 1);
    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 };
    region.imageOffset      = { static_cast<std::int32_t>(x), static_cast<std::int32_t>(y), 0 };
    region.imageExtent      = { 1, 1, 1 };
    vkCmdCopyImageToBuffer(cmd, texture.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           staging.handle, 1, &region);
    transitionImage(cmd, texture.image, VK_IMAGE_ASPECT_COLOR_BIT,
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    level, 1);
    hostReadBarrier(cmd);
  });
  std::vector<std::uint8_t> out(static_cast<std::size_t>(bytes));
  std::memcpy(out.data(), staging.mapped, out.size());
  destroyBuffer(dev, staging);
  return out;
}

static float halfToFloat(std::uint16_t h) {
  std::uint32_t sign     = (h >> 15) & 0x1u;
  std::uint32_t exponent = (h >> 10) & 0x1fu;
  std::uint32_t mantissa = h & 0x3ffu;

  float value = 0.0f;
  if (exponent == 0)
    value = std::ldexp(static_cast<float>(mantissa), -24);
  else if (exponent == 31)
    value = mantissa != 0 ? std::numeric_limits<float>::quiet_NaN()
                          : std::numeric_limits<float>::infinity();
  else
    value = std::ldexp(static_cast<float>(mantissa | 0x400u), static_cast<int>(exponent) - 25);
  return sign != 0 ? -value : value;
}

std::vector<float> readTextureFloats(const Device& dev, const Texture& texture, std::uint32_t level) {
  std::vector<std::uint8_t> raw = readTextureBytes(dev, texture, level);
  std::vector<float>        out;

  switch (texture.format) {
    case VK_FORMAT_R8G8B8A8_UNORM:
    case VK_FORMAT_R8G8B8A8_SRGB:
    case VK_FORMAT_R8_UNORM:
      out.reserve(raw.size());
      for (std::uint8_t b : raw) out.push_back(static_cast<float>(b) / 255.0f);
      break;
    case VK_FORMAT_R16_SFLOAT:
    case VK_FORMAT_R16G16B16A16_SFLOAT:
      out.reserve(raw.size() / 2);
      for (std::size_t i = 0; i + 1 < raw.size(); i += 2) {
        std::uint16_t h = 0;
        std::memcpy(&h, &raw[i], 2);
        out.push_back(halfToFloat(h));
      }
      break;
    default:
      out.resize(raw.size() / 4);
      std::memcpy(out.data(), raw.data(), raw.size());
      break;
  }
  return out;
}

Image readTextureImage(const Device& dev, const Texture& texture, std::uint32_t level) {
  if (!isRgba8(texture.format)) throw std::runtime_error("readTextureImage takes RGBA8 textures only");
  Image image(levelWidth(texture, level), levelHeight(texture, level));
  image.rgba = readTextureBytes(dev, texture, level);
  return image;
}
