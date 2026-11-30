#include "core/PassTimer.h"

#include <algorithm>
#include <stdexcept>

PassTimer createPassTimer(const Device& dev, std::uint32_t maxPasses, std::size_t window) {
  PassTimer timer{};
  timer.capacity = maxPasses;
  timer.window   = window;

  VkQueryPoolCreateInfo queryCI{};
  queryCI.sType      = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
  queryCI.queryType  = VK_QUERY_TYPE_TIMESTAMP;
  queryCI.queryCount = 2 * maxPasses;
  check(vkCreateQueryPool(dev.device, &queryCI, nullptr, &timer.pool), "vkCreateQueryPool");
  return timer;
}

void destroyPassTimer(const Device& dev, PassTimer& timer) {
  vkDestroyQueryPool(dev.device, timer.pool, nullptr);
  timer = PassTimer{};
}

void resetPassTimer(VkCommandBuffer cmd, PassTimer& timer) {
  vkCmdResetQueryPool(cmd, timer.pool, 0, 2 * timer.capacity);
  timer.names.clear();
  timer.lastMs.clear();
  timer.pending = true;
}

std::uint32_t beginTimed(VkCommandBuffer cmd, PassTimer& timer, const std::string& name) {
  if (timer.names.size() >= timer.capacity)
    throw std::runtime_error("PassTimer: more than " + std::to_string(timer.capacity) +
                             " timed passes in one frame");
  std::uint32_t index = static_cast<std::uint32_t>(timer.names.size());
  timer.names.push_back(name);
  // BOTTOM_OF_PIPE, not TOP: the start stamp waits for everything recorded before it, so
  // a pass is not charged for the tail of the previous one still running alongside it.
  vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, timer.pool, 2 * index);
  return index;
}

void endTimed(VkCommandBuffer cmd, const PassTimer& timer, std::uint32_t index) {
  vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, timer.pool, 2 * index + 1);
}

void readPassTimer(const Device& dev, PassTimer& timer) {
  if (!timer.pending || timer.names.empty()) return;
  timer.pending = false;

  std::uint32_t              count = static_cast<std::uint32_t>(timer.names.size());
  std::vector<std::uint64_t> stamps(2 * count, 0);
  VkResult read = vkGetQueryPoolResults(dev.device, timer.pool, 0, 2 * count,
                                        stamps.size() * sizeof(std::uint64_t), stamps.data(),
                                        sizeof(std::uint64_t),
                                        VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
  if (read != VK_SUCCESS) return;

  double period = dev.props.limits.timestampPeriod;
  timer.lastMs.assign(count, 0.0);
  for (std::uint32_t i = 0; i < count; ++i) {
    auto at = std::find(timer.historyNames.begin(), timer.historyNames.end(), timer.names[i]);
    std::size_t slot = static_cast<std::size_t>(at - timer.historyNames.begin());
    if (at == timer.historyNames.end()) {
      timer.historyNames.push_back(timer.names[i]);
      timer.history.emplace_back();
    }
    std::deque<double>& samples = timer.history[slot];
    timer.lastMs[i] = static_cast<double>(stamps[2 * i + 1] - stamps[2 * i]) * period / 1.0e6;
    samples.push_back(timer.lastMs[i]);
    if (samples.size() > timer.window) samples.pop_front();
  }
}

std::vector<PassStats> passStats(const PassTimer& timer) {
  std::vector<PassStats> out;
  for (std::size_t i = 0; i < timer.historyNames.size(); ++i) {
    const std::deque<double>& samples = timer.history[i];
    if (samples.empty()) continue;
    std::vector<double> sorted(samples.begin(), samples.end());
    std::sort(sorted.begin(), sorted.end());

    PassStats s{};
    s.name     = timer.historyNames[i];
    s.lastMs   = samples.back();
    s.medianMs = sorted[sorted.size() / 2];
    s.p99Ms    = sorted[std::min(sorted.size() - 1, static_cast<std::size_t>(sorted.size() * 0.99))];
    s.samples  = sorted.size();
    out.push_back(s);
  }
  return out;
}

double lastPassMs(const PassTimer& timer, const std::string& name) {
  if (timer.pending || timer.lastMs.size() != timer.names.size()) return -1.0;
  for (std::size_t i = 0; i < timer.names.size(); ++i)
    if (timer.names[i] == name) return timer.lastMs[i];
  return -1.0;
}
