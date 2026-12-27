#ifndef BLOX7_WIN_D3D11_HOST_H_
#define BLOX7_WIN_D3D11_HOST_H_

#include <cstdint>

#if defined(_WIN32)
#define B7_HOST_EXPORT extern "C" __declspec(dllexport)
#define B7_HOST_CALL __cdecl
#else
#define B7_HOST_EXPORT extern "C" __attribute__((visibility("default")))
#define B7_HOST_CALL
#endif

// Opaque handle representing a Windows-side D3D11 device + DXGI swapchain.
using B7D3D11SwapchainHandle = void*;

// Flat C ABI callback table that can be passed across the Linux <-> Windows bridge.
struct B7D3D11HostCallbacks {
  uint32_t version;  // Set to 1
  B7D3D11SwapchainHandle(B7_HOST_CALL* create_swapchain)(
      void* hwnd, uint32_t width, uint32_t height, uint32_t image_count);
  int32_t(B7_HOST_CALL* present)(B7D3D11SwapchainHandle handle,
                                 uint32_t sync_interval);
  void(B7_HOST_CALL* destroy_swapchain)(B7D3D11SwapchainHandle handle);
};

// Direct exported entry points (usable via GetProcAddress or static link).
B7_HOST_EXPORT B7D3D11SwapchainHandle B7_HOST_CALL B7D3D11Host_CreateSwapchain(
    void* hwnd, uint32_t width, uint32_t height, uint32_t image_count);

B7_HOST_EXPORT int32_t B7_HOST_CALL B7D3D11Host_Present(
    B7D3D11SwapchainHandle handle, uint32_t sync_interval);

B7_HOST_EXPORT void B7_HOST_CALL B7D3D11Host_DestroySwapchain(
    B7D3D11SwapchainHandle handle);

// Convenience helper to populate a B7D3D11HostCallbacks struct.
B7_HOST_EXPORT void B7_HOST_CALL B7D3D11Host_FillCallbacks(
    B7D3D11HostCallbacks* out_callbacks);

#endif  // BLOX7_WIN_D3D11_HOST_H_
