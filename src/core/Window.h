#ifndef __WINDOW_H_INCLUDED__
#define __WINDOW_H_INCLUDED__

#include "core/Target.h"

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

struct Window {
  GLFWwindow*              handle    = nullptr;
  VkSwapchainKHR           swapchain = VK_NULL_HANDLE;
  std::vector<VkImage>     images;
  VkExtent2D               extent{};
  VkFormat                 format   = VK_FORMAT_UNDEFINED;
  VkSemaphore              acquired = VK_NULL_HANDLE;
  VkSemaphore              rendered = VK_NULL_HANDLE;
  VkPresentModeKHR         presentMode = VK_PRESENT_MODE_FIFO_KHR;  // the one in use
};

GLFWwindow* createHiddenWindow(const char* title, std::uint32_t width, std::uint32_t height);

// want: the present mode to use if the surface offers it, else FIFO (always offered).
Window createSwapchain(const Device& dev, GLFWwindow* handle, VkPresentModeKHR want = VK_PRESENT_MODE_FIFO_KHR);
void   destroySwapchain(const Device& dev, Window& win);

void showWindow(const Window& win);
bool windowOpen(const Window& win);
void presentTarget(const Device& dev, const Window& win, const Target& target);

#endif
