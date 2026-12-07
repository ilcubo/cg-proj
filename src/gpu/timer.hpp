#pragma once

#include <volk.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ckmpm {

class GpuContext;

// Converts a pair of raw GPU timestamps to milliseconds. Only the low
// `valid_bits` bits of each timestamp are meaningful, so the difference is
// taken modulo 2^valid_bits (this also handles one counter wrap between begin
// and end).
double ticks_to_ms(uint64_t begin, uint64_t end, double period_ns,
                   uint32_t valid_bits);

struct TimedScope {
  std::string name;
  double ms;
};

// Timestamp-query profiler: each scope is a pair of timestamps in one query
// pool.
//
//   timer.reset(cmd);                       // once per command buffer, outside
//   rendering auto s = timer.begin(cmd, "p2g");
//   ... record work ...
//   timer.end(cmd, s);
//   (submit, wait)
//   for (auto& t : timer.resolve()) ...
//
// resolve() waits for the results, so call it only after the submission's fence
// has signalled (then it does not stall). Per-frame use: one GpuTimer per frame
// in flight. When VK_EXT_debug_utils is on, each scope is also a debug label
// region with the scope's name (RenderDoc groups the commands under it).
class GpuTimer {
 public:
  // Throws std::invalid_argument if max_scopes == 0.
  GpuTimer(GpuContext& context, uint32_t max_scopes);
  ~GpuTimer();
  GpuTimer(const GpuTimer&) = delete;
  GpuTimer& operator=(const GpuTimer&) = delete;

  void reset(VkCommandBuffer cmd);
  uint32_t begin(VkCommandBuffer cmd, std::string_view name);
  void end(VkCommandBuffer cmd, uint32_t scope);
  // Waits for the results of every ended scope since the last reset().
  std::vector<TimedScope> resolve();

 private:
  struct Scope {
    std::string name;
    bool ended = false;
  };

  VkDevice device_ = VK_NULL_HANDLE;
  VkQueryPool pool_ = VK_NULL_HANDLE;
  uint32_t max_scopes_ = 0;
  double period_ns_ = 0.0;
  uint32_t valid_bits_ = 0;
  bool labels_ = false;  // also open a debug label per scope
  std::vector<Scope> scopes_;
};

}  // namespace ckmpm
