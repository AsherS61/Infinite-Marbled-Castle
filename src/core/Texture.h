#ifndef __TEXTURE_H_INCLUDED__
#define __TEXTURE_H_INCLUDED__

#include "core/Device.h"
#include "utils/image.h"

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

void uploadTexture(const Device& dev, const Texture& texture, const std::vector<Image>& levels);

std::uint32_t levelWidth(const Texture& texture, std::uint32_t level);
std::uint32_t levelHeight(const Texture& texture, std::uint32_t level);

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
