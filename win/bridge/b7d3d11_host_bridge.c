#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

extern void* __w32_pe_open(const char* name);
extern void* __w32_pe_symbol(void* module, const char* name);

#ifdef __cplusplus
}
#endif

#define BRIDGE_MS __attribute__((ms_abi))
#define BRIDGE_EXPORT __attribute__((visibility("default")))

typedef int32_t (BRIDGE_MS* b7_create_sc_ms_fn)(void* hwnd, uint32_t width, uint32_t height, void** out_sc);
typedef int32_t (BRIDGE_MS* b7_present_ms_fn)(void* sc);
typedef void    (BRIDGE_MS* b7_destroy_sc_ms_fn)(void* sc);

typedef int32_t (*b7_create_sc_fn)(void* hwnd, uint32_t width, uint32_t height, void** out_sc);
typedef int32_t (*b7_present_fn)(void* sc);
typedef void    (*b7_destroy_sc_fn)(void* sc);

typedef struct B7D3D11HostCallbacks {
  b7_create_sc_fn create_swapchain;
  b7_present_fn present;
  b7_destroy_sc_fn destroy_swapchain;
} B7D3D11HostCallbacks;

static b7_create_sc_ms_fn  g_ms_create  = 0;
static b7_present_ms_fn    g_ms_present = 0;
static b7_destroy_sc_ms_fn g_ms_destroy = 0;

static int load_host_dll(void) {
  static int loaded = 0;
  if (loaded) return g_ms_create && g_ms_present && g_ms_destroy;
  loaded = 1;

  void* mod = __w32_pe_open("b7d3d11_host.dll");
  if (!mod) return 0;

  g_ms_create  = (b7_create_sc_ms_fn)__w32_pe_symbol(mod, "B7D3D11Host_CreateSwapchain");
  g_ms_present = (b7_present_ms_fn)__w32_pe_symbol(mod, "B7D3D11Host_Present");
  g_ms_destroy = (b7_destroy_sc_ms_fn)__w32_pe_symbol(mod, "B7D3D11Host_DestroySwapchain");
  return g_ms_create && g_ms_present && g_ms_destroy;
}

static int32_t wrap_create_swapchain(void* hwnd, uint32_t width, uint32_t height, void** out_sc) {
  return g_ms_create ? g_ms_create(hwnd, width, height, out_sc) : -1;
}

static int32_t wrap_present(void* sc) {
  return g_ms_present ? g_ms_present(sc) : -1;
}

static void wrap_destroy_swapchain(void* sc) {
  if (g_ms_destroy) g_ms_destroy(sc);
}

#ifdef __cplusplus
extern "C"
#endif
BRIDGE_EXPORT void B7D3D11Host_FillCallbacks(B7D3D11HostCallbacks* out) {
  if (!out || !load_host_dll()) return;
  out->create_swapchain  = wrap_create_swapchain;
  out->present           = wrap_present;
  out->destroy_swapchain = wrap_destroy_swapchain;
}
