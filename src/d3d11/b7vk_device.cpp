#include "d3d11/b7d3d11_internal.h"

namespace b7 {
namespace {

PhysicalDevice g_physical_device;
uint64_t g_next_obj = 0x10000ULL;

struct ExtensionProps {
  char name[256];
  uint32_t spec_version;
};

void WriteExt(ExtensionProps* out, const char* name, uint32_t version) {
  std::memset(out, 0, sizeof(*out));
  std::strncpy(out->name, name, sizeof(out->name) - 1);
  out->spec_version = version;
}

// --- Universal stubs for Vulkan 1.1/1.2/1.3 & vendor extensions ---
VkResult B7_VKAPI b7_dev_stub_ok() { return VK_SUCCESS; }
void B7_VKAPI b7_dev_stub_void() {}

VkResult B7_VKAPI b7_dev_stub_handle(Device* /*d*/, const void* /*ci*/,
                                     const void* /*alloc*/, uint64_t* out) {
  if (out) *out = g_next_obj++;
  return VK_SUCCESS;
}

// --- Instance / Enumeration ---
VkResult B7_VKAPI b7_vkEnumerateInstanceVersion(uint32_t* api_version) {
  if (api_version) *api_version = VK_API_VERSION_1_3;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkEnumerateInstanceExtensionProperties(
    const char* /*layer*/, uint32_t* count, ExtensionProps* props) {
  static const char* kExts[] = {
      "VK_KHR_surface",
      "VK_KHR_win32_surface",
      "VK_KHR_get_physical_device_properties2",
  };
  const uint32_t total = static_cast<uint32_t>(sizeof(kExts) / sizeof(kExts[0]));
  if (!props) {
    *count = total;
    return VK_SUCCESS;
  }
  const uint32_t write = *count < total ? *count : total;
  for (uint32_t i = 0; i < write; ++i) WriteExt(&props[i], kExts[i], 1);
  *count = write;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkEnumerateInstanceLayerProperties(uint32_t* count,
                                                        void* /*props*/) {
  if (count) *count = 0;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkEnumeratePhysicalDevices(Instance* instance,
                                                uint32_t* count,
                                                PhysicalDevice** devices) {
  g_physical_device.loader_magic = kIcdLoaderMagic;
  g_physical_device.instance = instance;
  if (!devices) {
    *count = 1;
    return VK_SUCCESS;
  }
  if (*count >= 1) {
    devices[0] = &g_physical_device;
    *count = 1;
    return VK_SUCCESS;
  }
  *count = 0;
  return VK_SUCCESS;
}

void B7_VKAPI b7_vkGetPhysicalDeviceProperties(PhysicalDevice* /*pd*/,
                                               void* props_out) {
  if (!props_out) return;
  auto* bytes = static_cast<uint8_t*>(props_out);
  std::memset(bytes, 0, 824);  // sizeof(VkPhysicalDeviceProperties)
  const uint32_t api = VK_API_VERSION_1_3;
  const uint32_t drv = 1;
  const uint32_t vendor = 0x10DE;
  const uint32_t dev_id = 0xB711;
  const uint32_t dev_type = 2;
  std::memcpy(bytes + 0, &api, 4);
  std::memcpy(bytes + 4, &drv, 4);
  std::memcpy(bytes + 8, &vendor, 4);
  std::memcpy(bytes + 12, &dev_id, 4);
  std::memcpy(bytes + 16, &dev_type, 4);
  const char name[] = "Blox7 Vulkan-to-D3D11 Bridge (DXVK Ready)";
  std::memcpy(bytes + 20, name, sizeof(name));
}

void B7_VKAPI b7_vkGetPhysicalDeviceProperties2(PhysicalDevice* pd,
                                                void* props2_out) {
  if (!props2_out) return;
  b7_vkGetPhysicalDeviceProperties(pd, static_cast<uint8_t*>(props2_out) + 16);
}

void B7_VKAPI b7_vkGetPhysicalDeviceFeatures(PhysicalDevice* /*pd*/,
                                             void* features_out) {
  if (features_out) std::memset(features_out, 0, 220);
}

void B7_VKAPI b7_vkGetPhysicalDeviceFeatures2(PhysicalDevice* pd,
                                              void* features2_out) {
  if (features2_out) {
    b7_vkGetPhysicalDeviceFeatures(pd,
                                   static_cast<uint8_t*>(features2_out) + 16);
  }
}

void B7_VKAPI b7_vkGetPhysicalDeviceMemoryProperties(PhysicalDevice* /*pd*/,
                                                     void* mem_out) {
  if (!mem_out) return;
  auto* u32 = static_cast<uint32_t*>(mem_out);
  std::memset(u32, 0, 520);
  // 1 memory type (DEVICE_LOCAL | HOST_VISIBLE | HOST_COHERENT = 0x7), heap 0
  u32[0] = 1;  // memoryTypeCount
  u32[1] = 0x7;
  u32[2] = 0;
  // memoryHeaps starts at offset 4 + 32*8 = 260 bytes (8-byte aligned at 264)
  auto* bytes = static_cast<uint8_t*>(mem_out);
  const uint32_t heap_count = 1;
  const uint64_t heap_size = 2048ULL * 1024ULL * 1024ULL;  // 2 GB reported
  const uint32_t heap_flags = 1;  // DEVICE_LOCAL_BIT
  std::memcpy(bytes + 260, &heap_count, 4);
  std::memcpy(bytes + 264, &heap_size, 8);
  std::memcpy(bytes + 272, &heap_flags, 4);
}

void B7_VKAPI b7_vkGetPhysicalDeviceMemoryProperties2(PhysicalDevice* pd,
                                                      void* mem2_out) {
  if (!mem2_out) return;
  b7_vkGetPhysicalDeviceMemoryProperties(pd, static_cast<uint8_t*>(mem2_out) + 16);
}

void B7_VKAPI b7_vkGetPhysicalDeviceQueueFamilyProperties(
    PhysicalDevice* /*pd*/, uint32_t* count, void* props_out) {
  if (!props_out) {
    *count = 1;
    return;
  }
  if (*count >= 1) {
    auto* u32 = static_cast<uint32_t*>(props_out);
    u32[0] = 0xF;  // GRAPHICS | COMPUTE | TRANSFER | SPARSE
    u32[1] = 1;    // queueCount
    u32[2] = 64;   // timestampValidBits
    u32[3] = 1;    // minImageTransferGranularity.width
    u32[4] = 1;
    u32[5] = 1;
    *count = 1;
  } else {
    *count = 0;
  }
}

void B7_VKAPI b7_vkGetPhysicalDeviceQueueFamilyProperties2(
    PhysicalDevice* pd, uint32_t* count, void* props2_out) {
  if (!props2_out) {
    if (count) *count = 1;
    return;
  }
  if (count && *count >= 1) {
    b7_vkGetPhysicalDeviceQueueFamilyProperties(
        pd, count, static_cast<uint8_t*>(props2_out) + 16);
  }
}

void B7_VKAPI b7_vkGetPhysicalDeviceFormatProperties(PhysicalDevice* /*pd*/,
                                                     uint32_t /*format*/,
                                                     void* props_out) {
  if (!props_out) return;
  auto* u32 = static_cast<uint32_t*>(props_out);
  // Broad feature flags so Roblox accepts standard color/depth/vertex formats.
  u32[0] = 0x00001FFF;  // linearTilingFeatures
  u32[1] = 0x00001FFF;  // optimalTilingFeatures
  u32[2] = 0x0000007F;  // bufferFeatures
}

void B7_VKAPI b7_vkGetPhysicalDeviceFormatProperties2(PhysicalDevice* pd,
                                                      uint32_t format,
                                                      void* props2_out) {
  if (!props2_out) return;
  b7_vkGetPhysicalDeviceFormatProperties(
      pd, format, static_cast<uint8_t*>(props2_out) + 16);
}

VkResult B7_VKAPI b7_vkEnumerateDeviceExtensionProperties(
    PhysicalDevice* /*pd*/, const char* /*layer*/, uint32_t* count,
    ExtensionProps* props) {
  static const char* kExts[] = {
      "VK_KHR_swapchain",
      "VK_KHR_maintenance1",
      "VK_KHR_create_renderpass2",
  };
  const uint32_t total = static_cast<uint32_t>(sizeof(kExts) / sizeof(kExts[0]));
  if (!props) {
    *count = total;
    return VK_SUCCESS;
  }
  const uint32_t write = *count < total ? *count : total;
  for (uint32_t i = 0; i < write; ++i) WriteExt(&props[i], kExts[i], 1);
  *count = write;
  return VK_SUCCESS;
}

// --- Logical Device & Basic Resources ---
VkResult B7_VKAPI b7_vkCreateDevice(PhysicalDevice* pd, const void* /*ci*/,
                                    const void* /*alloc*/, Device** out) {
  auto* dev = new Device();
  dev->loader_magic = kIcdLoaderMagic;
  dev->physical_device = pd;
  dev->graphics_queue.loader_magic = kIcdLoaderMagic;
  dev->graphics_queue.device = dev;
  dev->graphics_queue.family_index = 0;
  *out = dev;
  std::fprintf(stderr, "[b7d3d11] vkCreateDevice -> OK\n");
  return VK_SUCCESS;
}

void B7_VKAPI b7_vkDestroyDevice(Device* dev, const void* /*alloc*/) {
  delete dev;
  std::fprintf(stderr, "[b7d3d11] vkDestroyDevice\n");
}

void B7_VKAPI b7_vkGetDeviceQueue(Device* dev, uint32_t /*family*/,
                                  uint32_t /*index*/, Queue** out) {
  if (out) *out = &dev->graphics_queue;
}

void B7_VKAPI b7_vkGetDeviceQueue2(Device* dev, const void* /*info*/,
                                   Queue** out) {
  if (dev && out) *out = &dev->graphics_queue;
}

VkResult B7_VKAPI b7_vkDeviceWaitIdle(Device* /*dev*/) { return VK_SUCCESS; }
VkResult B7_VKAPI b7_vkQueueWaitIdle(Queue* /*q*/) { return VK_SUCCESS; }

VkResult B7_VKAPI b7_vkAllocateMemory(Device* /*dev*/, const void* /*info*/,
                                      const void* /*alloc*/, uint64_t* out) {
  if (out) *out = g_next_obj++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkFreeMemory(Device* /*dev*/, uint64_t /*mem*/,
                              const void* /*alloc*/) {}

VkResult B7_VKAPI b7_vkCreateBuffer(Device* /*dev*/, const void* /*info*/,
                                    const void* /*alloc*/, uint64_t* out) {
  if (out) *out = g_next_obj++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroyBuffer(Device* /*dev*/, uint64_t /*buf*/,
                                 const void* /*alloc*/) {}
VkResult B7_VKAPI b7_vkBindBufferMemory(Device* /*dev*/, uint64_t /*buf*/,
                                        uint64_t /*mem*/, uint64_t /*off*/) {
  return VK_SUCCESS;
}
VkResult B7_VKAPI b7_vkBindBufferMemory2(Device* /*dev*/, uint32_t /*count*/,
                                         const void* /*infos*/) {
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkGetBufferMemoryRequirements(Device* /*dev*/, uint64_t /*buf*/,
                                               uint64_t* reqs) {
  if (reqs) {
    reqs[0] = 65536;  // size
    reqs[1] = 256;    // alignment
    reqs[2] = 1;      // memoryTypeBits
  }
}
void B7_VKAPI b7_vkGetBufferMemoryRequirements2(Device* dev,
                                                const void* /*info*/,
                                                uint64_t* reqs2) {
  if (reqs2) b7_vkGetBufferMemoryRequirements(dev, 0, reqs2 + 2);
}

VkResult B7_VKAPI b7_vkCreateImage(Device* /*dev*/, const void* /*info*/,
                                   const void* /*alloc*/, uint64_t* out) {
  if (out) *out = g_next_obj++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroyImage(Device* /*dev*/, uint64_t /*img*/,
                                const void* /*alloc*/) {}
VkResult B7_VKAPI b7_vkBindImageMemory(Device* /*dev*/, uint64_t /*img*/,
                                       uint64_t /*mem*/, uint64_t /*off*/) {
  return VK_SUCCESS;
}
VkResult B7_VKAPI b7_vkBindImageMemory2(Device* /*dev*/, uint32_t /*count*/,
                                        const void* /*infos*/) {
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkGetImageMemoryRequirements(Device* /*dev*/, uint64_t /*img*/,
                                              uint64_t* reqs) {
  if (reqs) {
    reqs[0] = 1024 * 1024;
    reqs[1] = 4096;
    reqs[2] = 1;
  }
}
void B7_VKAPI b7_vkGetImageMemoryRequirements2(Device* dev,
                                               const void* /*info*/,
                                               uint64_t* reqs2) {
  if (reqs2) b7_vkGetImageMemoryRequirements(dev, 0, reqs2 + 2);
}

VkResult B7_VKAPI b7_vkCreateImageView(Device* /*dev*/, const void* /*info*/,
                                       const void* /*alloc*/, uint64_t* out) {
  if (out) *out = g_next_obj++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroyImageView(Device* /*dev*/, uint64_t /*view*/,
                                    const void* /*alloc*/) {}

VkResult B7_VKAPI b7_vkQueueSubmit2(Queue* /*q*/, uint32_t /*count*/,
                                    const void* /*submits*/, uint64_t /*fence*/) {
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkMapMemory2(Device* /*d*/, const void* /*info*/,
                                  void** ppData) {
  static uint8_t* g_staging2 = nullptr;
  static constexpr size_t kSize = 16 * 1024 * 1024;
  if (!ppData) return VK_SUCCESS;
  if (!g_staging2) g_staging2 = static_cast<uint8_t*>(std::calloc(1, kSize));
  *ppData = g_staging2;
  return g_staging2 ? VK_SUCCESS : VK_ERROR_OUT_OF_HOST_MEMORY;
}

VkResult B7_VKAPI b7_vkGetSemaphoreCounterValue(Device* /*d*/, uint64_t /*s*/,
                                                uint64_t* value) {
  if (value) *value = 1;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkGetDeviceGroupPresentCapabilitiesKHR(
    Device* /*d*/, uint32_t* caps) {
  if (caps) {
    std::memset(caps, 0, 148);
    caps[4] = 1;   // presentMask[0]
    caps[36] = 1;  // modes = LOCAL_BIT_KHR
  }
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkGetDeviceGroupSurfacePresentModesKHR(
    Device* /*d*/, uint64_t /*surface*/, uint32_t* modes) {
  if (modes) *modes = 1;  // LOCAL_BIT_KHR
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkAcquireNextImage2KHR(Device* /*d*/, const void* /*info*/,
                                            uint32_t* image_index) {
  if (image_index) *image_index = 0;
  return VK_SUCCESS;
}

bool EndsWith(const char* str, const char* suffix) {
  if (!str || !suffix) return false;
  const size_t slen = std::strlen(str);
  const size_t xlen = std::strlen(suffix);
  return slen >= xlen && std::strcmp(str + slen - xlen, suffix) == 0;
}

}  // namespace

PFN_vkVoidFunction ResolveDeviceProc(const char* name) {
  if (std::strcmp(name, "vkEnumerateInstanceVersion") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkEnumerateInstanceVersion);
  if (std::strcmp(name, "vkEnumerateInstanceExtensionProperties") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkEnumerateInstanceExtensionProperties);
  if (std::strcmp(name, "vkEnumerateInstanceLayerProperties") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkEnumerateInstanceLayerProperties);
  if (std::strcmp(name, "vkEnumeratePhysicalDevices") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkEnumeratePhysicalDevices);
  if (std::strcmp(name, "vkGetPhysicalDeviceProperties") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceProperties);
  if (std::strcmp(name, "vkGetPhysicalDeviceProperties2") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceProperties2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceProperties2);
  if (std::strcmp(name, "vkGetPhysicalDeviceFeatures") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceFeatures);
  if (std::strcmp(name, "vkGetPhysicalDeviceFeatures2") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceFeatures2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceFeatures2);
  if (std::strcmp(name, "vkGetPhysicalDeviceMemoryProperties") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceMemoryProperties);
  if (std::strcmp(name, "vkGetPhysicalDeviceMemoryProperties2") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceMemoryProperties2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceMemoryProperties2);
  if (std::strcmp(name, "vkGetPhysicalDeviceQueueFamilyProperties") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceQueueFamilyProperties);
  if (std::strcmp(name, "vkGetPhysicalDeviceQueueFamilyProperties2") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceQueueFamilyProperties2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceQueueFamilyProperties2);
  if (std::strcmp(name, "vkGetPhysicalDeviceFormatProperties") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceFormatProperties);
  if (std::strcmp(name, "vkGetPhysicalDeviceFormatProperties2") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceFormatProperties2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetPhysicalDeviceFormatProperties2);
  if (std::strcmp(name, "vkEnumerateDeviceExtensionProperties") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkEnumerateDeviceExtensionProperties);
  if (std::strcmp(name, "vkCreateDevice") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateDevice);
  if (std::strcmp(name, "vkDestroyDevice") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyDevice);
  if (std::strcmp(name, "vkGetDeviceQueue") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetDeviceQueue);
  if (std::strcmp(name, "vkGetDeviceQueue2") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetDeviceQueue2);
  if (std::strcmp(name, "vkDeviceWaitIdle") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDeviceWaitIdle);
  if (std::strcmp(name, "vkQueueWaitIdle") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkQueueWaitIdle);
  if (std::strcmp(name, "vkAllocateMemory") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkAllocateMemory);
  if (std::strcmp(name, "vkFreeMemory") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkFreeMemory);
  if (std::strcmp(name, "vkCreateBuffer") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateBuffer);
  if (std::strcmp(name, "vkDestroyBuffer") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyBuffer);
  if (std::strcmp(name, "vkBindBufferMemory") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkBindBufferMemory);
  if (std::strcmp(name, "vkBindBufferMemory2") == 0 ||
      std::strcmp(name, "vkBindBufferMemory2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkBindBufferMemory2);
  if (std::strcmp(name, "vkGetBufferMemoryRequirements") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetBufferMemoryRequirements);
  if (std::strcmp(name, "vkGetBufferMemoryRequirements2") == 0 ||
      std::strcmp(name, "vkGetBufferMemoryRequirements2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetBufferMemoryRequirements2);
  if (std::strcmp(name, "vkCreateImage") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateImage);
  if (std::strcmp(name, "vkDestroyImage") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyImage);
  if (std::strcmp(name, "vkBindImageMemory") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkBindImageMemory);
  if (std::strcmp(name, "vkBindImageMemory2") == 0 ||
      std::strcmp(name, "vkBindImageMemory2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkBindImageMemory2);
  if (std::strcmp(name, "vkGetImageMemoryRequirements") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetImageMemoryRequirements);
  if (std::strcmp(name, "vkGetImageMemoryRequirements2") == 0 ||
      std::strcmp(name, "vkGetImageMemoryRequirements2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetImageMemoryRequirements2);
  if (std::strcmp(name, "vkCreateImageView") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateImageView);
  if (std::strcmp(name, "vkDestroyImageView") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyImageView);

  // --- Vulkan 1.1+ / KHR extensions ---
  if (std::strcmp(name, "vkQueueSubmit2") == 0 ||
      std::strcmp(name, "vkQueueSubmit2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkQueueSubmit2);
  if (std::strcmp(name, "vkMapMemory2") == 0 ||
      std::strcmp(name, "vkMapMemory2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkMapMemory2);
  if (std::strcmp(name, "vkUnmapMemory2") == 0 ||
      std::strcmp(name, "vkUnmapMemory2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_dev_stub_ok);
  if (std::strcmp(name, "vkGetSemaphoreCounterValue") == 0 ||
      std::strcmp(name, "vkGetSemaphoreCounterValueKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetSemaphoreCounterValue);
  if (std::strcmp(name, "vkGetDeviceGroupPresentCapabilitiesKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetDeviceGroupPresentCapabilitiesKHR);
  if (std::strcmp(name, "vkGetDeviceGroupSurfacePresentModesKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkGetDeviceGroupSurfacePresentModesKHR);
  if (std::strcmp(name, "vkAcquireNextImage2KHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkAcquireNextImage2KHR);

  // --- Handle-returning Vulkan 1.1+ / KHR / EXT creators ---
  if (std::strcmp(name, "vkCreateDescriptorUpdateTemplate") == 0 ||
      std::strcmp(name, "vkCreateDescriptorUpdateTemplateKHR") == 0 ||
      std::strcmp(name, "vkCreateSamplerYcbcrConversion") == 0 ||
      std::strcmp(name, "vkCreateSamplerYcbcrConversionKHR") == 0 ||
      std::strcmp(name, "vkCreateRenderPass2") == 0 ||
      std::strcmp(name, "vkCreateRenderPass2KHR") == 0 ||
      std::strcmp(name, "vkCreatePrivateDataSlot") == 0 ||
      std::strcmp(name, "vkCreatePrivateDataSlotEXT") == 0 ||
      std::strcmp(name, "vkCreateDebugReportCallbackEXT") == 0 ||
      std::strcmp(name, "vkCreateDebugUtilsMessengerEXT") == 0 ||
      std::strcmp(name, "vkCreateValidationCacheEXT") == 0 ||
      std::strcmp(name, "vkCreateHeadlessSurfaceEXT") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_dev_stub_handle);

  // --- Safe void no-ops (Destroy / Set / Update / Debug / Queries) ---
  if (std::strncmp(name, "vkDestroy", 9) == 0 ||
      std::strncmp(name, "vkUpdate", 8) == 0 ||
      std::strncmp(name, "vkDebug", 7) == 0 ||
      std::strncmp(name, "vkQueueBeginDebug", 17) == 0 ||
      std::strncmp(name, "vkQueueEndDebug", 15) == 0 ||
      std::strncmp(name, "vkQueueInsertDebug", 18) == 0 ||
      std::strncmp(name, "vkSetDebug", 10) == 0 ||
      std::strncmp(name, "vkSubmitDebug", 13) == 0 ||
      std::strncmp(name, "vkResetQueryPool", 16) == 0 ||
      std::strncmp(name, "vkTrimCommandPool", 17) == 0 ||
      std::strncmp(name, "vkGetDeviceImage", 16) == 0 ||
      std::strncmp(name, "vkGetDeviceBuffer", 17) == 0 ||
      std::strncmp(name, "vkGetImageSparse", 16) == 0 ||
      std::strncmp(name, "vkGetDescriptorSetLayoutSupport", 31) == 0 ||
      std::strncmp(name, "vkGetDeviceGroupPeerMemoryFeatures", 34) == 0 ||
      std::strncmp(name, "vkGetPrivateData", 16) == 0 ||
      std::strncmp(name, "vkSetPrivateData", 16) == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_dev_stub_void);

  // --- Safe VK_SUCCESS stubs for remaining 1.1+/EXT/KHR/vendor probes ---
  if (std::strcmp(name, "vkWaitSemaphores") == 0 ||
      std::strcmp(name, "vkWaitSemaphoresKHR") == 0 ||
      std::strcmp(name, "vkSignalSemaphore") == 0 ||
      std::strcmp(name, "vkSignalSemaphoreKHR") == 0 ||
      std::strcmp(name, "vkGetSwapchainStatusKHR") == 0 ||
      std::strcmp(name, "vkWaitForPresentKHR") == 0 ||
      std::strcmp(name, "vkReleaseSwapchainImagesEXT") == 0 ||
      std::strcmp(name, "vkGetRefreshCycleDurationGOOGLE") == 0 ||
      std::strcmp(name, "vkGetPastPresentationTimingGOOGLE") == 0 ||
      std::strcmp(name, "vkEnumerateDeviceLayerProperties") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceImageFormatProperties") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceImageFormatProperties2") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceImageFormatProperties2KHR") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceSparseImageFormatProperties") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceSparseImageFormatProperties2") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceSparseImageFormatProperties2KHR") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceExternalBufferProperties") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceExternalBufferPropertiesKHR") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceExternalFenceProperties") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceExternalFencePropertiesKHR") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceExternalSemaphoreProperties") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceExternalSemaphorePropertiesKHR") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceSurfaceCapabilities2KHR") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceSurfaceCapabilities2EXT") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceSurfaceFormats2KHR") == 0 ||
      std::strcmp(name, "vkGetPhysicalDevicePresentRectanglesKHR") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceToolProperties") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceToolPropertiesEXT") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceCalibrateableTimeDomainsEXT") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceMultisamplePropertiesEXT") == 0 ||
      std::strcmp(name, "vkGetPhysicalDeviceFragmentShadingRatesKHR") == 0 ||
      std::strcmp(name, "vkGetMemoryHostPointerPropertiesEXT") == 0 ||
      std::strcmp(name, "vkGetAndroidHardwareBufferPropertiesANDROID") == 0 ||
      std::strcmp(name, "vkGetMemoryAndroidHardwareBufferANDROID") == 0 ||
      std::strcmp(name, "vkGetBufferDeviceAddress") == 0 ||
      std::strcmp(name, "vkGetBufferDeviceAddressKHR") == 0 ||
      std::strcmp(name, "vkGetBufferDeviceAddressEXT") == 0 ||
      std::strcmp(name, "vkGetBufferOpaqueCaptureAddress") == 0 ||
      std::strcmp(name, "vkGetBufferOpaqueCaptureAddressKHR") == 0 ||
      std::strcmp(name, "vkGetDeviceMemoryOpaqueCaptureAddress") == 0 ||
      std::strcmp(name, "vkGetDeviceMemoryOpaqueCaptureAddressKHR") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_dev_stub_ok);

  // --- Final catch-all for optional vendor-specific extensions ---
  if (EndsWith(name, "EXT") || EndsWith(name, "KHR") ||
      EndsWith(name, "NV") || EndsWith(name, "NVX") ||
      EndsWith(name, "AMD") || EndsWith(name, "INTEL") ||
      EndsWith(name, "GOOGLE") || EndsWith(name, "HUAWEI") ||
      EndsWith(name, "QCOM") || EndsWith(name, "VALVE") ||
      EndsWith(name, "ANDROID"))
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_dev_stub_ok);

  return nullptr;
}

}  // namespace b7
