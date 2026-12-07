#include "gpu/renderdoc.hpp"

#include <renderdoc_app.h>

#include <cstdint>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace ckmpm {

namespace {

// RENDERDOC_GetAPI from the already-loaded RenderDoc library, or nullptr. The
// library is never loaded here: only a process started by RenderDoc has it.
pRENDERDOC_GetAPI find_get_api() {
#ifdef _WIN32
  HMODULE module = GetModuleHandleA("renderdoc.dll");
  if (module == nullptr) {
    return nullptr;
  }
  return reinterpret_cast<pRENDERDOC_GetAPI>(
      GetProcAddress(module, "RENDERDOC_GetAPI"));
#else
  void* module = dlopen("librenderdoc.so", RTLD_NOW | RTLD_NOLOAD);
  if (module == nullptr) {
    return nullptr;
  }
  auto* get_api =
      reinterpret_cast<pRENDERDOC_GetAPI>(dlsym(module, "RENDERDOC_GetAPI"));
  dlclose(module);  // drops only our reference; RenderDoc stays loaded
  return get_api;
#endif
}

RENDERDOC_API_1_1_2* api_of(void* api) {
  return static_cast<RENDERDOC_API_1_1_2*>(api);
}

}  // namespace

std::expected<RenderDocCapture, std::string> RenderDocCapture::attach() {
  const pRENDERDOC_GetAPI get_api = find_get_api();
  if (get_api == nullptr) {
    return std::unexpected(std::string(
        "RenderDoc is not loaded; start ckmpm with `renderdoccmd capture "
        "...` or RenderDoc's Launch Application"));
  }
  RENDERDOC_API_1_1_2* api = nullptr;
  if (get_api(eRENDERDOC_API_Version_1_1_2, reinterpret_cast<void**>(&api)) !=
          1 ||
      api == nullptr) {
    return std::unexpected(
        std::string("RenderDoc in-app API 1.1.2 not available"));
  }
  return RenderDocCapture(api);
}

void RenderDocCapture::start(VkInstance instance) {
  api_of(api_)->StartFrameCapture(
      RENDERDOC_DEVICEPOINTER_FROM_VKINSTANCE(instance), nullptr);
}

std::expected<std::string, std::string> RenderDocCapture::end(
    VkInstance instance) {
  const RENDERDOC_API_1_1_2* api = api_of(api_);
  if (api->EndFrameCapture(RENDERDOC_DEVICEPOINTER_FROM_VKINSTANCE(instance),
                           nullptr) != 1) {
    return std::unexpected(std::string("RenderDoc EndFrameCapture failed"));
  }
  const uint32_t count = api->GetNumCaptures();
  if (count == 0) {
    return std::unexpected(std::string("RenderDoc wrote no capture"));
  }
  uint32_t length = 0;
  api->GetCapture(count - 1, nullptr, &length, nullptr);
  std::vector<char> path(length + 1, '\0');
  api->GetCapture(count - 1, path.data(), &length, nullptr);
  return std::string(path.data());
}

}  // namespace ckmpm
