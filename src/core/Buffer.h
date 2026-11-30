#ifndef __BUFFER_H_INCLUDED__
#define __BUFFER_H_INCLUDED__

#include "core/Device.h"

struct Buffer {
  VkBuffer       handle = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  void*          mapped = nullptr;
  VkDeviceSize   size   = 0;
};

Buffer createBuffer(const Device& dev, VkDeviceSize size, VkBufferUsageFlags usage);
// Device-local and not mapped: for large buffers only the GPU touches (fill it with
// vkCmdFillBuffer; add VK_BUFFER_USAGE_TRANSFER_DST_BIT for that).
Buffer createDeviceBuffer(const Device& dev, VkDeviceSize size, VkBufferUsageFlags usage);
void   destroyBuffer(const Device& dev, Buffer& buf);
void   uploadBuffer(const Buffer& buf, const void* data, std::size_t bytes);

#endif
