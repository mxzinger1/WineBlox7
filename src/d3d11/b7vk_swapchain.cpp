#include "d3d11/b7d3d11_internal.h"
#include "win/d3d11/b7d3d11_host.h"

namespace b7 {
namespace {

uint64_t g_next_sync = 0x50000ULL;
void* g_last_hwnd = nullptr;
B7D3D11SwapchainHandle g_active_swapchain = nullptr;
B7D3D11HostCallbacks g_host_callbacks{};

void EnsureD3D11Swapchain(Swapchain* sc) {
  if (!sc || sc->dxgi_swapchain) return;

  if (!g_host_callbacks.create_swapchain) {
    std::fprintf(stderr,
                 "[b7d3d11] EnsureD3D11Swapchain: host callbacks not registered\n");
    std::fflush(stderr);
    return;
  }

  void* hwnd = sc->hwnd ? sc->hwnd : g_last_hwnd;
  B7D3D11SwapchainHandle handle = g_host_callbacks.create_swapchain(
      hwnd, sc->width, sc->height, sc->image_count);
  if (!handle) {
    std::fprintf(stderr,
                 "[b7d3d11] EnsureD3D11Swapchain: host create_swapchain failed\n");
    std::fflush(stderr);
    return;
  }

  sc->hwnd = hwnd;
  sc->dxgi_swapchain = handle;
  g_active_swapchain = handle;

  std::fprintf(stderr,
               "[b7d3d11] Host D3D11 swapchain created -> OK (hwnd=%p)\n",
               hwnd);
  std::fflush(stderr);
}

VkResult B7_VKAPI b7_vkGetPhysicalDeviceSurfaceSupportKHR(
    PhysicalDevice* /*pd*/, uint32_t /*queue_family*/, uint64_t /*surface*/,
    VkBool32* supported) {
  if (supported) *supported = VK_TRUE;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
    PhysicalDevice* /*pd*/, uint64_t /*surface*/, uint32_t* caps) {
  if (!caps) return VK_SUCCESS;
  std::memset(caps, 0, 52);  // sizeof(VkSurfaceCapabilitiesKHR)
  caps[0] = 2;     // minImageCount
  caps[1] = 3;     // maxImageCount
  caps[2] = 1280;  // currentExtent.width
  caps[3] = 720;   // currentExtent.height
  caps[4] = 1;     // minImageExtent.width
  caps[5] = 1;
  caps[6] = 4096;  // maxImageExtent.width
  caps[7] = 4096;
  caps[8] = 1;     // maxImageArrayLayers
  caps[9] = 1;     // supportedTransforms (IDENTITY)
  caps[10] = 1;    // currentTransform (IDENTITY)
  caps[11] = 1;    // supportedCompositeAlpha (OPAQUE)
  caps[12] = 0x13; // COLOR_ATTACHMENT | TRANSFER_SRC | TRANSFER_DST
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkGetPhysicalDeviceSurfaceFormatsKHR(
    PhysicalDevice* /*pd*/, uint64_t /*surface*/, uint32_t* count,
    uint32_t* formats) {
  if (!formats) {
    *count = 1;
    return VK_SUCCESS;
  }
  if (*count >= 1) {
    formats[0] = 44;  // VK_FORMAT_B8G8R8A8_UNORM
    formats[1] = 0;   // VK_COLOR_SPACE_SRGB_NONLINEAR_KHR
    *count = 1;
  }
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkGetPhysicalDeviceSurfacePresentModesKHR(
    PhysicalDevice* /*pd*/, uint64_t /*surface*/, uint32_t* count,
    uint32_t* modes) {
  if (!modes) {
    *count = 2;
    return VK_SUCCESS;
  }
  if (*count >= 1) modes[0] = 0;  // IMMEDIATE
  if (*count >= 2) modes[1] = 2;  // FIFO
  *count = *count < 2 ? *count : 2;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkCreateWin32SurfaceKHR(Instance* /*inst*/,
                                             const void* create_info,
                                             const void* /*alloc*/,
                                             uint64_t* out_surface) {
  // VkWin32SurfaceCreateInfoKHR: sType(0), pNext(8), flags(16), hinstance(24), hwnd(32)
  if (create_info) {
    const auto* ptr = static_cast<const uint8_t*>(create_info);
    std::memcpy(&g_last_hwnd, ptr + 32, sizeof(void*));
  }
  if (out_surface) *out_surface = g_next_sync++;
  std::fprintf(stderr, "[b7d3d11] vkCreateWin32SurfaceKHR (hwnd=%p)\n",
               g_last_hwnd);
  std::fflush(stderr);
  return VK_SUCCESS;
}

void B7_VKAPI b7_vkDestroySurfaceKHR(Instance* /*inst*/, uint64_t /*surface*/,
                                     const void* /*alloc*/) {
  std::fprintf(stderr, "[b7d3d11] vkDestroySurfaceKHR\n");
  std::fflush(stderr);
}

VkResult B7_VKAPI b7_vkCreateSwapchainKHR(Device* /*dev*/, const void* /*ci*/,
                                          const void* /*alloc*/,
                                          Swapchain** out) {
  auto* sc = new Swapchain();
  sc->hwnd = g_last_hwnd;
  EnsureD3D11Swapchain(sc);
  *out = sc;
  std::fprintf(stderr, "[b7d3d11] vkCreateSwapchainKHR -> %ux%u (%u images)\n",
               sc->width, sc->height, sc->image_count);
  std::fflush(stderr);
  return VK_SUCCESS;
}

void B7_VKAPI b7_vkDestroySwapchainKHR(Device* /*dev*/, Swapchain* sc,
                                       const void* /*alloc*/) {
  std::fprintf(stderr, "[b7d3d11] vkDestroySwapchainKHR\n");
  std::fflush(stderr);
  if (sc) {
    if (sc->dxgi_swapchain && g_host_callbacks.destroy_swapchain) {
      g_host_callbacks.destroy_swapchain(sc->dxgi_swapchain);
    }
    if (g_active_swapchain == sc->dxgi_swapchain) {
      g_active_swapchain = nullptr;
    }
    sc->dxgi_swapchain = nullptr;
    sc->rtv = nullptr;
  }
  delete sc;
}

VkResult B7_VKAPI b7_vkGetSwapchainImagesKHR(Device* /*dev*/, Swapchain* sc,
                                             uint32_t* count,
                                             uint64_t* images) {
  if (!sc) return VK_ERROR_INITIALIZATION_FAILED;
  if (!images) {
    *count = sc->image_count;
    return VK_SUCCESS;
  }
  const uint32_t write = *count < sc->image_count ? *count : sc->image_count;
  for (uint32_t i = 0; i < write; ++i) {
    images[i] = 0x5C0000ULL + i;
  }
  *count = write;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkAcquireNextImageKHR(Device* /*dev*/, Swapchain* sc,
                                           uint64_t /*timeout*/,
                                           uint64_t /*sem*/, uint64_t /*fence*/,
                                           uint32_t* image_index) {
  if (sc && image_index) {
    *image_index = sc->current_index;
    sc->current_index = (sc->current_index + 1) % sc->image_count;
  }
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkQueuePresentKHR(Queue* /*q*/, const void* /*info*/) {
  static uint64_t frame_count = 0;
  ++frame_count;

  int real_present = 0;
  if (g_active_swapchain && g_host_callbacks.present) {
    const int32_t res = g_host_callbacks.present(g_active_swapchain, 0);
    if (res == 1) real_present = 1;
  }

  if (frame_count == 1 || frame_count % 60 == 0) {
    std::fprintf(stderr,
                 "[b7d3d11] vkQueuePresentKHR running (frame #%llu, real present=%d)\n",
                 static_cast<unsigned long long>(frame_count),
                 real_present);
    std::fflush(stderr);
  }
  return VK_SUCCESS;
}

// --- Sync primitives ---
VkResult B7_VKAPI b7_vkCreateFence(Device* /*dev*/, const void* /*ci*/,
                                   const void* /*alloc*/, uint64_t* out) {
  if (out) *out = g_next_sync++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroyFence(Device* /*dev*/, uint64_t /*f*/,
                                const void* /*alloc*/) {}
VkResult B7_VKAPI b7_vkWaitForFences(Device* /*dev*/, uint32_t /*n*/,
                                     const uint64_t* /*f*/, VkBool32 /*all*/,
                                     uint64_t /*timeout*/) {
  return VK_SUCCESS;
}
VkResult B7_VKAPI b7_vkResetFences(Device* /*dev*/, uint32_t /*n*/,
                                   const uint64_t* /*f*/) {
  return VK_SUCCESS;
}
VkResult B7_VKAPI b7_vkGetFenceStatus(Device* /*dev*/, uint64_t /*f*/) {
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkCreateSemaphore(Device* /*dev*/, const void* /*ci*/,
                                       const void* /*alloc*/, uint64_t* out) {
  if (out) *out = g_next_sync++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroySemaphore(Device* /*dev*/, uint64_t /*s*/,
                                    const void* /*alloc*/) {}

}  // namespace

PFN_vkVoidFunction ResolveSwapchainProc(const char* name) {
  if (std::strcmp(name, "vkGetPhysicalDeviceSurfaceSupportKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceSurfaceSupportKHR);
  if (std::strcmp(name, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceSurfaceCapabilitiesKHR);
  if (std::strcmp(name, "vkGetPhysicalDeviceSurfaceFormatsKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceSurfaceFormatsKHR);
  if (std::strcmp(name, "vkGetPhysicalDeviceSurfacePresentModesKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceSurfacePresentModesKHR);
  if (std::strcmp(name, "vkCreateWin32SurfaceKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateWin32SurfaceKHR);
  if (std::strcmp(name, "vkDestroySurfaceKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroySurfaceKHR);
  if (std::strcmp(name, "vkCreateSwapchainKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateSwapchainKHR);
  if (std::strcmp(name, "vkDestroySwapchainKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroySwapchainKHR);
  if (std::strcmp(name, "vkGetSwapchainImagesKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetSwapchainImagesKHR);
  if (std::strcmp(name, "vkAcquireNextImageKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkAcquireNextImageKHR);
  if (std::strcmp(name, "vkQueuePresentKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkQueuePresentKHR);
  if (std::strcmp(name, "vkCreateFence") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateFence);
  if (std::strcmp(name, "vkDestroyFence") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyFence);
  if (std::strcmp(name, "vkWaitForFences") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkWaitForFences);
  if (std::strcmp(name, "vkResetFences") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkResetFences);
  if (std::strcmp(name, "vkGetFenceStatus") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetFenceStatus);
  if (std::strcmp(name, "vkCreateSemaphore") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateSemaphore);
  if (std::strcmp(name, "vkDestroySemaphore") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroySemaphore);
  return nullptr;
}

}  // namespace b7

// Exported hook for the Windows bridge to register D3D11 host callbacks.
B7_EXPORT void b7_SetD3D11HostCallbacks(const B7D3D11HostCallbacks* callbacks) {
  if (!callbacks || callbacks->version != 1) {
    b7::g_host_callbacks = B7D3D11HostCallbacks{};
    return;
  }
  b7::g_host_callbacks = *callbacks;
  std::fprintf(stderr, "[b7d3d11] Host D3D11 callbacks registered (v%u)\n",
               callbacks->version);
  std::fflush(stderr);
}
