#pragma once

#include <volk.h>

#include <expected>
#include <string>

namespace ckmpm {

// Captures through RenderDoc's in-app API, for a ckmpm started under RenderDoc
// (`renderdoccmd capture ...`, or the GUI's Launch Application). Needs no
// window: the capture is whatever is submitted between start() and end(), so
// headless compute runs can be captured on any OS and display server.
class RenderDocCapture {
 public:
  // Fails if RenderDoc is not loaded into this process.
  static std::expected<RenderDocCapture, std::string> attach();

  void start(VkInstance instance);
  // Ends the capture; returns the path of the written file, or an error.
  std::expected<std::string, std::string> end(VkInstance instance);

 private:
  explicit RenderDocCapture(void* api) : api_(api) {}
  // RENDERDOC_API_1_1_2* (third_party/renderdoc/renderdoc_app.h), kept opaque
  // so the header stays out of every includer.
  void* api_;
};

}  // namespace ckmpm
