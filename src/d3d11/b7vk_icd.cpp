#include "d3d11/b7d3d11_internal.h"

namespace b7 {
namespace {

D3D11Backend g_backend;

VkResult B7_VKAPI b7_vkCreateInstance(const void* /*ci*/, const void* /*alloc*/,
                                      Instance** out) {
  auto* inst = new Instance();
  inst->loader_magic = kIcdLoaderMagic;
  inst->d3d11_loaded = LoadNativeD3D11();
  *out = inst;
  std::fprintf(stderr, "[b7d3d11] vkCreateInstance -> OK (d3d11=%d)\n",
               inst->d3d11_loaded ? 1 : 0);
  return VK_SUCCESS;
}

void B7_VKAPI b7_vkDestroyInstance(Instance* inst, const void* /*alloc*/) {
  delete inst;
  UnloadNativeD3D11();
  std::fprintf(stderr, "[b7d3d11] vkDestroyInstance\n");
}

PFN_vkVoidFunction ResolveAll(const char* name);

PFN_vkVoidFunction B7_VKAPI b7_vkGetInstanceProcAddr(Instance* /*inst*/,
                                                     const char* name) {
  return ResolveAll(name);
}

PFN_vkVoidFunction B7_VKAPI b7_vkGetDeviceProcAddr(Device* /*dev*/,
                                                   const char* name) {
  return ResolveAll(name);
}

PFN_vkVoidFunction ResolveAll(const char* name) {
  if (!name) return nullptr;
  if (std::strcmp(name, "vkCreateInstance") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateInstance);
  if (std::strcmp(name, "vkDestroyInstance") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyInstance);
  if (std::strcmp(name, "vkGetInstanceProcAddr") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetInstanceProcAddr);
  if (std::strcmp(name, "vkGetDeviceProcAddr") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetDeviceProcAddr);

  // Specific resolvers first so ResolveDeviceProc's catch-all prefix stubs
  // never shadow real swapchain/pipeline/destroy implementations.
  if (auto fn = ResolveSwapchainProc(name)) return fn;
  if (auto fn = ResolvePipelineProc(name)) return fn;
  if (auto fn = ResolveDeviceProc(name)) return fn;

  std::fprintf(stderr, "[b7d3d11] Unhandled GetProcAddr: %s\n", name);
  return nullptr;
}

}  // namespace

D3D11Backend& GetD3D11Backend() { return g_backend; }

bool LoadNativeD3D11() {
  if (g_backend.loaded) return true;
#if defined(_WIN32)
  // Load strictly by name so Wine's DXVK overrides apply automatically.
  g_backend.dxgi_dll = static_cast<void*>(LoadLibraryA("dxgi.dll"));
  g_backend.d3d11_dll = static_cast<void*>(LoadLibraryA("d3d11.dll"));
  g_backend.d3dcompiler_dll =
      static_cast<void*>(LoadLibraryA("d3dcompiler_47.dll"));
  g_backend.loaded = (g_backend.dxgi_dll != nullptr &&
                      g_backend.d3d11_dll != nullptr);
  if (!g_backend.loaded) {
    std::fprintf(stderr, "[b7d3d11] Failed to load dxgi.dll or d3d11.dll\n");
  }
  return g_backend.loaded;
#else
  g_backend.loaded = true;
  return true;
#endif
}

void UnloadNativeD3D11() {
#if defined(_WIN32)
  if (g_backend.d3dcompiler_dll)
    FreeLibrary(static_cast<HMODULE>(g_backend.d3dcompiler_dll));
  if (g_backend.d3d11_dll)
    FreeLibrary(static_cast<HMODULE>(g_backend.d3d11_dll));
  if (g_backend.dxgi_dll)
    FreeLibrary(static_cast<HMODULE>(g_backend.dxgi_dll));
#endif
  g_backend = D3D11Backend{};
}

}  // namespace b7

// --- Standard Vulkan ICD Loader Interface v5 ---
B7_EXPORT b7::VkResult vk_icdNegotiateLoaderICDInterfaceVersion(
    uint32_t* supported_version) {
  if (!supported_version) return b7::VK_ERROR_INITIALIZATION_FAILED;
  const uint32_t v = *supported_version;
  *supported_version = v < 5 ? v : 5;
  return b7::VK_SUCCESS;
}

B7_EXPORT b7::PFN_vkVoidFunction vk_icdGetInstanceProcAddr(
    b7::Instance* /*instance*/, const char* name) {
  return b7::ResolveAll(name);
}

B7_EXPORT b7::PFN_vkVoidFunction vk_icdGetPhysicalDeviceProcAddr(
    b7::Instance* /*instance*/, const char* name) {
  return b7::ResolveAll(name);
}
