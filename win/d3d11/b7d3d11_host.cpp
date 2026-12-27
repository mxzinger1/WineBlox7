#include "win/d3d11/b7d3d11_host.h"

#include <cstdio>

#if defined(_WIN32)
#include <d3d11.h>
#include <dxgi.h>
#include <windows.h>

void* operator new(size_t size) {
    return HeapAlloc(GetProcessHeap(), 0, size);
}
void operator delete(void* ptr) noexcept {
    if (ptr) HeapFree(GetProcessHeap(), 0, ptr);
}
void operator delete(void* ptr, size_t) noexcept {
    if (ptr) HeapFree(GetProcessHeap(), 0, ptr);
}

namespace {

struct HostSwapchain {
  HWND hwnd = nullptr;
  HMODULE d3d11_dll = nullptr;
  IDXGISwapChain* swapchain = nullptr;
  ID3D11Device* device = nullptr;
  ID3D11DeviceContext* context = nullptr;
  ID3D11RenderTargetView* rtv = nullptr;
  uint32_t width = 0;
  uint32_t height = 0;
};

using PFN_D3D11CreateDeviceAndSwapChain = HRESULT(WINAPI*)(
    IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*,
    UINT, UINT, const DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**, ID3D11Device**,
    D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);

}  // namespace

B7_HOST_EXPORT B7D3D11SwapchainHandle B7_HOST_CALL B7D3D11Host_CreateSwapchain(
    void* hwnd_ptr, uint32_t width, uint32_t height, uint32_t image_count) {
  HWND hwnd = static_cast<HWND>(hwnd_ptr);
  if (!hwnd) hwnd = GetActiveWindow();
  if (!hwnd) hwnd = GetForegroundWindow();
  if (!hwnd) {
    std::fprintf(stderr, "[b7d3d11-host] CreateSwapchain: no valid HWND\n");
    std::fflush(stderr);
    return nullptr;
  }

  // Load strictly by name so Wine/Winlator DXVK overrides apply automatically.
  HMODULE d3d11_dll = LoadLibraryA("d3d11.dll");
  if (!d3d11_dll) {
    std::fprintf(stderr, "[b7d3d11-host] Failed to load d3d11.dll\n");
    std::fflush(stderr);
    return nullptr;
  }

using PFN_D3D11CreateDeviceAndSwapChain = HRESULT (WINAPI*)(
    IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT,
    const D3D_FEATURE_LEVEL*, UINT, UINT,
    const DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**,
    ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);
auto create_fn = reinterpret_cast<PFN_D3D11CreateDeviceAndSwapChain>(
    reinterpret_cast<void*>(GetProcAddress(d3d11_dll, "D3D11CreateDeviceAndSwapChain")));

  if (!create_fn) {
    std::fprintf(stderr,
                 "[b7d3d11-host] Failed to resolve D3D11CreateDeviceAndSwapChain\n");
    std::fflush(stderr);
    FreeLibrary(d3d11_dll);
    return nullptr;
  }

  DXGI_SWAP_CHAIN_DESC desc{};
  desc.BufferCount = image_count >= 2 ? image_count : 2;
  desc.BufferDesc.Width = width > 0 ? width : 1280;
  desc.BufferDesc.Height = height > 0 ? height : 720;
  desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  desc.OutputWindow = hwnd;
  desc.SampleDesc.Count = 1;
  desc.Windowed = TRUE;
  desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

  IDXGISwapChain* dxgi_sc = nullptr;
  ID3D11Device* d3d_dev = nullptr;
  ID3D11DeviceContext* d3d_ctx = nullptr;
  D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;

  HRESULT hr = create_fn(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &fl, 1,
                         D3D11_SDK_VERSION, &desc, &dxgi_sc, &d3d_dev, nullptr,
                         &d3d_ctx);
  if (FAILED(hr) || !dxgi_sc || !d3d_dev || !d3d_ctx) {
    std::fprintf(stderr,
                 "[b7d3d11-host] D3D11CreateDeviceAndSwapChain failed: 0x%08lx\n",
                 static_cast<unsigned long>(hr));
    std::fflush(stderr);
    if (dxgi_sc) dxgi_sc->Release();
    if (d3d_ctx) d3d_ctx->Release();
    if (d3d_dev) d3d_dev->Release();
    FreeLibrary(d3d11_dll);
    return nullptr;
  }

  ID3D11RenderTargetView* rtv = nullptr;
  ID3D11Texture2D* back_buffer = nullptr;
  if (SUCCEEDED(dxgi_sc->GetBuffer(0, __uuidof(ID3D11Texture2D),
                                   reinterpret_cast<void**>(&back_buffer))) &&
      back_buffer) {
    d3d_dev->CreateRenderTargetView(back_buffer, nullptr, &rtv);
    back_buffer->Release();
  }

  auto* host = new HostSwapchain();
  host->hwnd = hwnd;
  host->d3d11_dll = d3d11_dll;
  host->swapchain = dxgi_sc;
  host->device = d3d_dev;
  host->context = d3d_ctx;
  host->rtv = rtv;
  host->width = desc.BufferDesc.Width;
  host->height = desc.BufferDesc.Height;

  std::fprintf(stderr,
               "[b7d3d11-host] Created D3D11 swapchain %ux%u (hwnd=%p)\n",
               host->width, host->height, hwnd);
  std::fflush(stderr);
  return host;
}

B7_HOST_EXPORT int32_t B7_HOST_CALL B7D3D11Host_Present(
    B7D3D11SwapchainHandle handle, uint32_t sync_interval) {
  auto* host = static_cast<HostSwapchain*>(handle);
  if (!host || !host->swapchain || !host->context) return -1;

  if (host->rtv) {
    const float clear_color[4] = {0.08f, 0.12f, 0.22f, 1.0f};
    host->context->OMSetRenderTargets(1, &host->rtv, nullptr);
    host->context->ClearRenderTargetView(host->rtv, clear_color);
  }

  HRESULT hr = host->swapchain->Present(sync_interval, 0);
  return SUCCEEDED(hr) ? 1 : static_cast<int32_t>(hr);
}

B7_HOST_EXPORT void B7_HOST_CALL B7D3D11Host_DestroySwapchain(
    B7D3D11SwapchainHandle handle) {
  auto* host = static_cast<HostSwapchain*>(handle);
  if (!host) return;

  if (host->rtv) host->rtv->Release();
  if (host->swapchain) host->swapchain->Release();
  if (host->context) host->context->Release();
  if (host->device) host->device->Release();
  if (host->d3d11_dll) FreeLibrary(host->d3d11_dll);

  std::fprintf(stderr, "[b7d3d11-host] Destroyed D3D11 swapchain\n");
  std::fflush(stderr);
  delete host;
}

#else

B7_HOST_EXPORT B7D3D11SwapchainHandle B7_HOST_CALL B7D3D11Host_CreateSwapchain(
    void* /*hwnd*/, uint32_t /*width*/, uint32_t /*height*/,
    uint32_t /*image_count*/) {
  return nullptr;
}

B7_HOST_EXPORT int32_t B7_HOST_CALL B7D3D11Host_Present(
    B7D3D11SwapchainHandle /*handle*/, uint32_t /*sync_interval*/) {
  return -1;
}

B7_HOST_EXPORT void B7_HOST_CALL B7D3D11Host_DestroySwapchain(
    B7D3D11SwapchainHandle /*handle*/) {}

#endif  // defined(_WIN32)

B7_HOST_EXPORT void B7_HOST_CALL B7D3D11Host_FillCallbacks(
    B7D3D11HostCallbacks* out_callbacks) {
  if (!out_callbacks) return;
  out_callbacks->version = 1;
  out_callbacks->create_swapchain = &B7D3D11Host_CreateSwapchain;
  out_callbacks->present = &B7D3D11Host_Present;
  out_callbacks->destroy_swapchain = &B7D3D11Host_DestroySwapchain;
}
