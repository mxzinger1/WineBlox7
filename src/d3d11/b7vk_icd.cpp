#include <cstdint>
#include <cstdio>
#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#define B7_EXPORT extern "C" __declspec(dllexport)
#define B7_VKAPI __stdcall
#else
#define B7_EXPORT extern "C" __attribute__((visibility("default")))
#define B7_VKAPI
#endif

// Minimal Vulkan types so we don't depend on external SDK headers yet.
using VkResult = int32_t;
using VkFlags = uint32_t;
using PFN_vkVoidFunction = void (*)();
struct VkInstance_T;
using VkInstance = VkInstance_T*;
struct VkDevice_T;
using VkDevice = VkDevice_T*;

static constexpr VkResult VK_SUCCESS = 0;
static constexpr VkResult VK_ERROR_INITIALIZATION_FAILED = -3;

namespace {

#if defined(_WIN32)
HMODULE g_d3d11_dll = nullptr;
HMODULE g_dxgi_dll = nullptr;

bool LoadNativeD3D11() {
  if (g_d3d11_dll && g_dxgi_dll) return true;
  // Load strictly by name so Wine DXVK overrides apply automatically.
  g_dxgi_dll = LoadLibraryA("dxgi.dll");
  g_d3d11_dll = LoadLibraryA("d3d11.dll");
  if (!g_dxgi_dll || !g_d3d11_dll) {
    std::fprintf(stderr, "[b7d3d11] Failed to load dxgi.dll or d3d11.dll\n");
    return false;
  }
  return true;
}
#endif

// Stub instance creation — logs first call
VkResult B7_VKAPI b7_vkCreateInstance(const void* /*create_info*/,
                                      const void* /*allocator*/,
                                      VkInstance* instance) {
#if defined(_WIN32)
  if (!LoadNativeD3D11()) return VK_ERROR_INITIALIZATION_FAILED;
#endif
  *instance = reinterpret_cast<VkInstance>(0xB7110001ULL);
  std::fprintf(stderr, "[b7d3d11] vkCreateInstance -> OK (D3D11 loaded)\n");
  return VK_SUCCESS;
}

void B7_VKAPI b7_vkDestroyInstance(VkInstance /*instance*/,
                                   const void* /*allocator*/) {
  std::fprintf(stderr, "[b7d3d11] vkDestroyInstance\n");
}

PFN_vkVoidFunction ResolveProc(const char* name) {
  if (!name) return nullptr;
  std::fprintf(stderr, "[b7d3d11] GetProcAddr: %s\n", name);

  if (std::strcmp(name, "vkCreateInstance") == 0) {
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateInstance);
  }
  if (std::strcmp(name, "vkDestroyInstance") == 0) {
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyInstance);
  }
  return nullptr;
}

}  // namespace

// Standard Vulkan ICD Loader Interface v5
B7_EXPORT VkResult vk_icdNegotiateLoaderICDInterfaceVersion(
    uint32_t* supported_version) {
  if (!supported_version) return VK_ERROR_INITIALIZATION_FAILED;
  const uint32_t version = *supported_version;
  *supported_version = version < 5 ? version : 5;
  return VK_SUCCESS;
}

B7_EXPORT PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance /*instance*/,
                                                       const char* name) {
  return ResolveProc(name);
}

B7_EXPORT PFN_vkVoidFunction vk_icdGetPhysicalDeviceProcAddr(
    VkInstance /*instance*/, const char* name) {
  return ResolveProc(name);
}
