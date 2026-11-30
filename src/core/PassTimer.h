#ifndef __PASS_TIMER_H_INCLUDED__
#define __PASS_TIMER_H_INCLUDED__

#include "core/Device.h"

#include <deque>
#include <string>
#include <vector>

// GPU timestamps around named passes inside one frame's command buffer.
//
//   resetPassTimer(cmd, timer);                    // once per frame, outside any render pass
//   std::uint32_t t = beginTimed(cmd, timer, "room");
//   ...record the pass...
//   endTimed(cmd, timer, t);
//
// After the frame's submit has finished, readPassTimer() adds one sample per pass to a
// rolling window, and passStats() summarises it. Passes are matched by name, so the same
// names must be recorded in the same order every frame.
struct PassStats {
  std::string name;
  double      lastMs   = 0.0;
  double      medianMs = 0.0;
  double      p99Ms    = 0.0;
  std::size_t samples  = 0;
};

struct PassTimer {
  VkQueryPool                      pool     = VK_NULL_HANDLE;
  std::uint32_t                    capacity = 0;  // passes a frame
  std::size_t                      window   = 0;  // samples kept per pass
  std::vector<std::string>         names;         // recorded this frame, in order
  std::vector<double>              lastMs;        // ms of names[i], once readPassTimer has read the frame
  std::vector<std::deque<double>>  history;       // ms, one deque per name
  std::vector<std::string>         historyNames;
  bool                             pending = false;
};

PassTimer createPassTimer(const Device& dev, std::uint32_t maxPasses, std::size_t window = 240);
void      destroyPassTimer(const Device& dev, PassTimer& timer);

void          resetPassTimer(VkCommandBuffer cmd, PassTimer& timer);
std::uint32_t beginTimed(VkCommandBuffer cmd, PassTimer& timer, const std::string& name);
void          endTimed(VkCommandBuffer cmd, const PassTimer& timer, std::uint32_t index);

// Reads the last recorded frame. Call only once that frame's submit has completed.
void readPassTimer(const Device& dev, PassTimer& timer);

std::vector<PassStats> passStats(const PassTimer& timer);

// The named pass's time in the frame last read, or a negative number if that frame didn't
// record it or hasn't been read yet.
double lastPassMs(const PassTimer& timer, const std::string& name);

#endif
