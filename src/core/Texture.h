#ifndef __TEXTURE_H_INCLUDED__
#define __TEXTURE_H_INCLUDED__

#include "core/Device.h"
#include "utils/image.h"

#include <glm/glm.hpp>

#include <vector>

struct Texture {
  VkImage        image     = VK_NULL_HANDLE;
  VkDeviceMemory memory    = VK_NULL_HANDLE;
  VkImageView    view      = VK_NULL_HANDLE;
  VkImageView    srgbView  = VK_NULL_HANDLE;
  VkImageView    unormView = VK_NULL_HANDLE;
  VkImageView    attachView = VK_NULL_HANDLE;  // render textures: level 0 only, what a pass draws into
  VkFormat       format    = VK_FORMAT_UNDEFINED;
  std::uint32_t  width     = 0;
  std::uint32_t  height    = 0;
  std::uint32_t  levels    = 0;
  bool           renderTarget = false;
};

Texture createTexture(const Device& dev, const std::vector<Image>& levels,
                      VkFormat format = VK_FORMAT_R8G8B8A8_SRGB);
// levels > 1 gives a mip chain: passes draw into level 0, then generateMips() fills the rest.
Texture createRenderTexture(const Device& dev, std::uint32_t width, std::uint32_t height,
                            VkFormat format, std::uint32_t levels = 1);
void    destroyTexture(const Device& dev, Texture& texture);

// Rebuilds levels 1.. of a render texture from level 0 by repeated linear blits. Every level
// is expected in, and left in, SHADER_READ_ONLY_OPTIMAL (where a pass leaves level 0).
void generateMips(VkCommandBuffer cmd, const Texture& texture);

// generateMips for a texture whose level 0 changed only inside `rects` (texels x0, y0, x1, y1).
// While a level halves exactly (even source size) only the texels over the rects are rebuilt,
// in 64 x 64 cells; from the first odd level on, whole levels as generateMips does. The result
// is what generateMips would give. Same layouts as generateMips.
void generateMipsIn(VkCommandBuffer cmd, const Texture& texture, const std::vector<glm::uvec4>& rects);

// One rect copied between two textures' level 0: from (src.x, src.y) to (dst.x, dst.y),
// size.x x size.y texels.
struct TexelCopy {
  glm::uvec2 src{0};
  glm::uvec2 dst{0};
  glm::uvec2 size{0};
};

// Copies rects of level 0 from one render texture to another of the same format. Both are
// expected in, and left in, SHADER_READ_ONLY_OPTIMAL.
void copyTexels(VkCommandBuffer cmd, const Texture& from, const Texture& to,
                const std::vector<TexelCopy>& copies);

void uploadTexture(const Device& dev, const Texture& texture, const std::vector<Image>& levels);

std::uint32_t levelWidth(const Texture& texture, std::uint32_t level);
std::uint32_t levelHeight(const Texture& texture, std::uint32_t level);

// One texel (x, y) of a level, as its bytes (one small copy, submitted and waited for).
std::vector<std::uint8_t> readTexelBytes(const Device& dev, const Texture& texture, std::uint32_t level,
                                         std::uint32_t x, std::uint32_t y);
std::vector<std::uint8_t> readTextureBytes(const Device& dev, const Texture& texture,
                                           std::uint32_t level = 0);

std::vector<float> readTextureFloats(const Device& dev, const Texture& texture,
                                     std::uint32_t level = 0);

Image readTextureImage(const Device& dev, const Texture& texture, std::uint32_t level = 0);

std::uint32_t texelBytes(VkFormat format);
std::uint32_t channelCount(VkFormat format);
const char*   formatName(VkFormat format);

std::uint32_t fullMipCount(std::uint32_t width, std::uint32_t height);

#endif
