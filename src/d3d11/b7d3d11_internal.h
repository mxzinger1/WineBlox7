#ifndef BLOX7_D3D11_INTERNAL_H_
#define BLOX7_D3D11_INTERNAL_H_

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#define B7_EXPORT extern "C" __declspec(dllexport)
#define B7_VKAPI __stdcall
#else
#define B7_EXPORT extern "C" __attribute__((visibility("default")))
#define B7_VKAPI
#endif

namespace b7 {

// Required by the Vulkan ICD loader at offset 0 of every dispatchable handle.
static constexpr uintptr_t kIcdLoaderMagic = 0x01CDC0DEULL;

using VkResult = int32_t;
using VkFlags = uint32_t;
using VkBool32 = uint32_t;
using VkDeviceSize = uint64_t;
using PFN_vkVoidFunction = void (*)();

static constexpr VkResult VK_SUCCESS = 0;
static constexpr VkResult VK_NOT_READY = 1;
static constexpr VkResult VK_TIMEOUT = 2;
static constexpr VkResult VK_SUBOPTIMAL_KHR = 1000001003;
static constexpr VkResult VK_ERROR_OUT_OF_HOST_MEMORY = -1;
static constexpr VkResult VK_ERROR_INITIALIZATION_FAILED = -3;
static constexpr VkResult VK_ERROR_EXTENSION_NOT_PRESENT = -7;

static constexpr VkBool32 VK_TRUE = 1;
static constexpr VkBool32 VK_FALSE = 0;

static constexpr uint32_t VK_API_VERSION_1_3 = (1u << 22) | (3u << 12);

// Dispatchable handles (first word MUST be kIcdLoaderMagic)
struct Instance {
  uintptr_t loader_magic = kIcdLoaderMagic;
  bool d3d11_loaded = false;
  uint32_t api_version = VK_API_VERSION_1_3;
};

struct PhysicalDevice {
  uintptr_t loader_magic = kIcdLoaderMagic;
  Instance* instance = nullptr;
};

struct Queue {
  uintptr_t loader_magic = kIcdLoaderMagic;
  struct Device* device = nullptr;
  uint32_t family_index = 0;
};

struct Device {
  uintptr_t loader_magic = kIcdLoaderMagic;
  PhysicalDevice* physical_device = nullptr;
  Queue graphics_queue;
  uint64_t next_handle_id = 1;
};

// Lightweight flat-array command recorder (zero per-draw heap allocations)
enum class CmdOp : uint16_t {
  kBeginRenderPass = 1,
  kEndRenderPass,
  kBindPipeline,
  kBindDescriptorSets,
  kBindVertexBuffers,
  kBindIndexBuffer,
  kSetViewport,
  kSetScissor,
  kDraw,
  kDrawIndexed,
  kClearColor,
  kClearDepthStencil,
  kPipelineBarrier,
};

struct RecordedCmd {
  CmdOp op;
  uint16_t flags;
  uint32_t a;
  uint32_t b;
  uint32_t c;
  uint32_t d;
  uint64_t handle;
};

struct CommandBuffer {
  uintptr_t loader_magic = kIcdLoaderMagic;
  Device* device = nullptr;
  bool recording = false;
  std::vector<RecordedCmd> commands;
};

struct Swapchain {
  uint32_t width = 1280;
  uint32_t height = 720;
  uint32_t image_count = 2;
  uint32_t current_index = 0;
  uint32_t format = 44;  // VK_FORMAT_B8G8R8A8_UNORM
  void* hwnd = nullptr;
  void* dxgi_swapchain = nullptr;
  void* rtv = nullptr;
};

struct ShaderModule {
  uint64_t spirv_hash = 0;
  size_t code_size = 0;
  bool cached_on_disk = false;
};

// Minimal D3D11/DXGI dynamic loader (no bundled DLLs -> Winlator DXVK works automatically)
struct D3D11Backend {
  bool loaded = false;
  void* dxgi_dll = nullptr;
  void* d3d11_dll = nullptr;
  void* d3dcompiler_dll = nullptr;
  void* d3d_device = nullptr;
  void* d3d_context = nullptr;
};

D3D11Backend& GetD3D11Backend();
bool LoadNativeD3D11();
void UnloadNativeD3D11();

// FNV-1a 64-bit hash for shader & state caching
inline uint64_t HashBytes(const void* data, size_t size) {
  const auto* p = static_cast<const uint8_t*>(data);
  uint64_t h = 14695981039346656037ULL;
  for (size_t i = 0; i < size; ++i) {
    h ^= static_cast<uint64_t>(p[i]);
    h *= 1099511628211ULL;
  }
  return h;
}

// Module resolvers wired in b7vk_icd.cpp
PFN_vkVoidFunction ResolveDeviceProc(const char* name);
PFN_vkVoidFunction ResolveSwapchainProc(const char* name);
PFN_vkVoidFunction ResolvePipelineProc(const char* name);

}  // namespace b7

#endif  // BLOX7_D3D11_INTERNAL_H_
