#include "d3d11/b7d3d11_internal.h"

namespace b7 {
namespace {

uint64_t g_next_pipe = 0x90000ULL;

// --- Shader Modules (with FNV-1a hash ready for persistent DXBC cache) ---
struct ShaderModuleCreateInfoHead {
  uint32_t sType;
  const void* pNext;
  uint32_t flags;
  size_t codeSize;
  const uint32_t* pCode;
};

VkResult B7_VKAPI b7_vkCreateShaderModule(Device* /*dev*/,
                                          const ShaderModuleCreateInfoHead* ci,
                                          const void* /*alloc*/,
                                          ShaderModule** out) {
  auto* mod = new ShaderModule();
  if (ci && ci->pCode && ci->codeSize > 0) {
    mod->code_size = ci->codeSize;
    mod->spirv_hash = HashBytes(ci->pCode, ci->codeSize);
  }
  *out = mod;
  return VK_SUCCESS;
}

void B7_VKAPI b7_vkDestroyShaderModule(Device* /*dev*/, ShaderModule* mod,
                                       const void* /*alloc*/) {
  delete mod;
}

// --- Pipeline / RenderPass / Descriptor lightweight handles ---
VkResult B7_VKAPI b7_vkCreatePipelineLayout(Device* /*d*/, const void* /*c*/,
                                            const void* /*a*/, uint64_t* o) {
  if (o) *o = g_next_pipe++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroyPipelineLayout(Device* /*d*/, uint64_t /*h*/,
                                         const void* /*a*/) {}

VkResult B7_VKAPI b7_vkCreateRenderPass(Device* /*d*/, const void* /*c*/,
                                        const void* /*a*/, uint64_t* o) {
  if (o) *o = g_next_pipe++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroyRenderPass(Device* /*d*/, uint64_t /*h*/,
                                     const void* /*a*/) {}

VkResult B7_VKAPI b7_vkCreateFramebuffer(Device* /*d*/, const void* /*c*/,
                                         const void* /*a*/, uint64_t* o) {
  if (o) *o = g_next_pipe++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroyFramebuffer(Device* /*d*/, uint64_t /*h*/,
                                      const void* /*a*/) {}

VkResult B7_VKAPI b7_vkCreateGraphicsPipelines(Device* /*d*/, uint64_t /*cache*/,
                                               uint32_t count,
                                               const void* /*infos*/,
                                               const void* /*alloc*/,
                                               uint64_t* outs) {
  for (uint32_t i = 0; i < count; ++i) outs[i] = g_next_pipe++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroyPipeline(Device* /*d*/, uint64_t /*p*/,
                                   const void* /*a*/) {}

VkResult B7_VKAPI b7_vkCreateDescriptorSetLayout(Device* /*d*/, const void* /*c*/,
                                                const void* /*a*/, uint64_t* o) {
  if (o) *o = g_next_pipe++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroyDescriptorSetLayout(Device* /*d*/, uint64_t /*h*/,
                                              const void* /*a*/) {}

VkResult B7_VKAPI b7_vkCreateDescriptorPool(Device* /*d*/, const void* /*c*/,
                                            const void* /*a*/, uint64_t* o) {
  if (o) *o = g_next_pipe++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroyDescriptorPool(Device* /*d*/, uint64_t /*h*/,
                                         const void* /*a*/) {}

VkResult B7_VKAPI b7_vkCreateSampler(Device* /*d*/, const void* /*c*/,
                                     const void* /*a*/, uint64_t* o) {
  if (o) *o = g_next_pipe++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroySampler(Device* /*d*/, uint64_t /*h*/,
                                  const void* /*a*/) {}

// --- Command Pool & Flat-Array Command Buffer Recorder ---
VkResult B7_VKAPI b7_vkCreateCommandPool(Device* /*d*/, const void* /*c*/,
                                         const void* /*a*/, uint64_t* o) {
  if (o) *o = g_next_pipe++;
  return VK_SUCCESS;
}
void B7_VKAPI b7_vkDestroyCommandPool(Device* /*d*/, uint64_t /*h*/,
                                      const void* /*a*/) {}
VkResult B7_VKAPI b7_vkResetCommandPool(Device* /*d*/, uint64_t /*h*/,
                                        uint32_t /*flags*/) {
  return VK_SUCCESS;
}

struct CmdBufAllocInfo {
  uint32_t sType;
  const void* pNext;
  uint64_t commandPool;
  uint32_t level;
  uint32_t commandBufferCount;
};

VkResult B7_VKAPI b7_vkAllocateCommandBuffers(Device* dev,
                                              const CmdBufAllocInfo* info,
                                              CommandBuffer** outs) {
  const uint32_t n = info ? info->commandBufferCount : 0;
  for (uint32_t i = 0; i < n; ++i) {
    auto* cb = new CommandBuffer();
    cb->loader_magic = kIcdLoaderMagic;
    cb->device = dev;
    cb->commands.reserve(64);
    outs[i] = cb;
  }
  return VK_SUCCESS;
}

void B7_VKAPI b7_vkFreeCommandBuffers(Device* /*d*/, uint64_t /*pool*/,
                                      uint32_t count, CommandBuffer** cbs) {
  for (uint32_t i = 0; i < count; ++i) delete cbs[i];
}

VkResult B7_VKAPI b7_vkBeginCommandBuffer(CommandBuffer* cb, const void* /*bi*/) {
  if (!cb) return VK_ERROR_INITIALIZATION_FAILED;
  cb->commands.clear();
  cb->recording = true;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkEndCommandBuffer(CommandBuffer* cb) {
  if (!cb) return VK_ERROR_INITIALIZATION_FAILED;
  cb->recording = false;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkResetCommandBuffer(CommandBuffer* cb, uint32_t /*f*/) {
  if (cb) {
    cb->commands.clear();
    cb->recording = false;
  }
  return VK_SUCCESS;
}

void B7_VKAPI b7_vkCmdBeginRenderPass(CommandBuffer* cb, const void* /*info*/,
                                      uint32_t /*contents*/) {
  if (cb) cb->commands.push_back({CmdOp::kBeginRenderPass, 0, 0, 0, 0, 0, 0});
}
void B7_VKAPI b7_vkCmdEndRenderPass(CommandBuffer* cb) {
  if (cb) cb->commands.push_back({CmdOp::kEndRenderPass, 0, 0, 0, 0, 0, 0});
}
void B7_VKAPI b7_vkCmdBindPipeline(CommandBuffer* cb, uint32_t bind_point,
                                   uint64_t pipeline) {
  if (cb)
    cb->commands.push_back({CmdOp::kBindPipeline, 0, bind_point, 0, 0, 0, pipeline});
}
void B7_VKAPI b7_vkCmdDraw(CommandBuffer* cb, uint32_t vert_count,
                           uint32_t inst_count, uint32_t first_vert,
                           uint32_t first_inst) {
  if (cb)
    cb->commands.push_back(
        {CmdOp::kDraw, 0, vert_count, inst_count, first_vert, first_inst, 0});
}
void B7_VKAPI b7_vkCmdDrawIndexed(CommandBuffer* cb, uint32_t idx_count,
                                  uint32_t inst_count, uint32_t first_idx,
                                  int32_t vert_offset, uint32_t first_inst) {
  if (cb) {
    cb->commands.push_back({CmdOp::kDrawIndexed, 0, idx_count, inst_count,
                            first_idx, static_cast<uint32_t>(vert_offset),
                            first_inst});
  }
}

void ReplayCommandBuffer(const CommandBuffer* cb) {
  if (!cb) return;
  for (const auto& cmd : cb->commands) {
    switch (cmd.op) {
      case CmdOp::kBeginRenderPass:
      case CmdOp::kEndRenderPass:
      case CmdOp::kBindPipeline:
      case CmdOp::kDraw:
      case CmdOp::kDrawIndexed:
      default:
        // Direct ID3D11DeviceContext dispatch plugs in per-op here.
        break;
    }
  }
}

struct SubmitInfoHead {
  uint32_t sType;
  const void* pNext;
  uint32_t waitSemaphoreCount;
  const uint64_t* pWaitSemaphores;
  const uint32_t* pWaitDstStageMask;
  uint32_t commandBufferCount;
  const CommandBuffer* const* pCommandBuffers;
};

VkResult B7_VKAPI b7_vkQueueSubmit(Queue* /*q*/, uint32_t submit_count,
                                   const SubmitInfoHead* submits,
                                   uint64_t /*fence*/) {
  static uint64_t submit_total = 0;
  size_t cmd_total = 0;
  for (uint32_t i = 0; i < submit_count; ++i) {
    for (uint32_t j = 0; j < submits[i].commandBufferCount; ++j) {
      if (submits[i].pCommandBuffers[j]) {
        cmd_total += submits[i].pCommandBuffers[j]->commands.size();
      }
      ReplayCommandBuffer(submits[i].pCommandBuffers[j]);
    }
  }
  ++submit_total;
  if (submit_total == 1 || submit_total % 120 == 0) {
    std::fprintf(stderr,
                 "[b7d3d11] vkQueueSubmit running (#%llu, cmds=%zu)\n",
                 static_cast<unsigned long long>(submit_total), cmd_total);
    std::fflush(stderr);
  }
  return VK_SUCCESS;
}

// --- Temporary host-backed vkMapMemory stub ---
// Gives Roblox a valid writable buffer pointer so it stops jumping to 0x0.
// Replace with real DeviceMemory->host_ptr backing in the memory file next.
VkResult B7_VKAPI b7_vkMapMemory(Device* /*d*/, uint64_t /*memory*/,
                                 uint64_t offset, uint64_t size,
                                 uint32_t /*flags*/, void** ppData) {
  static uint8_t* g_staging = nullptr;
  static constexpr size_t kStagingSize = 16 * 1024 * 1024;  // 16 MiB
  if (!ppData) return VK_SUCCESS;
  if (!g_staging) {
    g_staging = static_cast<uint8_t*>(std::calloc(1, kStagingSize));
  }
  if (!g_staging) {
    *ppData = nullptr;
    return VK_ERROR_OUT_OF_HOST_MEMORY;
  }
  const size_t safe_off =
      (offset < kStagingSize && (size == UINT64_MAX || offset + size <= kStagingSize))
          ? static_cast<size_t>(offset)
          : 0;
  *ppData = g_staging + safe_off;
  return VK_SUCCESS;
}

// --- No-op / minimal stubs to prevent null-pointer jumps ---
VkResult B7_VKAPI b7_stub_ok() { return VK_SUCCESS; }
void B7_VKAPI b7_stub_void() {}

VkResult B7_VKAPI b7_vkAllocateDescriptorSets(
    Device* /*d*/, const void* info, uint64_t* outs) {
  // VkDescriptorSetAllocateInfo: sType(4), pad(4), pNext(8), pool(8), count(4)
  if (info && outs) {
    const auto* count_ptr = reinterpret_cast<const uint32_t*>(
        static_cast<const uint8_t*>(info) + 24);
    for (uint32_t i = 0; i < *count_ptr; ++i) outs[i] = g_next_pipe++;
  }
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkCreateComputePipelines(
    Device* /*d*/, uint64_t /*cache*/, uint32_t count,
    const void* /*infos*/, const void* /*alloc*/, uint64_t* outs) {
  for (uint32_t i = 0; i < count; ++i) outs[i] = g_next_pipe++;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkCreatePipelineCache(Device* /*d*/, const void* /*c*/,
                                           const void* /*a*/, uint64_t* o) {
  if (o) *o = g_next_pipe++;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkCreateBufferView(Device* /*d*/, const void* /*c*/,
                                        const void* /*a*/, uint64_t* o) {
  if (o) *o = g_next_pipe++;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkCreateEvent(Device* /*d*/, const void* /*c*/,
                                   const void* /*a*/, uint64_t* o) {
  if (o) *o = g_next_pipe++;
  return VK_SUCCESS;
}

VkResult B7_VKAPI b7_vkCreateQueryPool(Device* /*d*/, const void* /*c*/,
                                       const void* /*a*/, uint64_t* o) {
  if (o) *o = g_next_pipe++;
  return VK_SUCCESS;
}

}  // namespace

PFN_vkVoidFunction ResolvePipelineProc(const char* name) {
  if (std::strcmp(name, "vkCreateShaderModule") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateShaderModule);
  if (std::strcmp(name, "vkDestroyShaderModule") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyShaderModule);
  if (std::strcmp(name, "vkCreatePipelineLayout") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreatePipelineLayout);
  if (std::strcmp(name, "vkDestroyPipelineLayout") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyPipelineLayout);
  if (std::strcmp(name, "vkCreateRenderPass") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateRenderPass);
  if (std::strcmp(name, "vkDestroyRenderPass") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyRenderPass);
  if (std::strcmp(name, "vkCreateFramebuffer") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateFramebuffer);
  if (std::strcmp(name, "vkDestroyFramebuffer") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyFramebuffer);
  if (std::strcmp(name, "vkCreateGraphicsPipelines") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateGraphicsPipelines);
  if (std::strcmp(name, "vkDestroyPipeline") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyPipeline);
  if (std::strcmp(name, "vkCreateDescriptorSetLayout") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateDescriptorSetLayout);
  if (std::strcmp(name, "vkDestroyDescriptorSetLayout") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyDescriptorSetLayout);
  if (std::strcmp(name, "vkCreateDescriptorPool") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateDescriptorPool);
  if (std::strcmp(name, "vkDestroyDescriptorPool") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyDescriptorPool);
  if (std::strcmp(name, "vkCreateSampler") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateSampler);
  if (std::strcmp(name, "vkDestroySampler") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroySampler);
  if (std::strcmp(name, "vkCreateCommandPool") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateCommandPool);
  if (std::strcmp(name, "vkDestroyCommandPool") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkDestroyCommandPool);
  if (std::strcmp(name, "vkResetCommandPool") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkResetCommandPool);
  if (std::strcmp(name, "vkAllocateCommandBuffers") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkAllocateCommandBuffers);
  if (std::strcmp(name, "vkFreeCommandBuffers") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkFreeCommandBuffers);
  if (std::strcmp(name, "vkBeginCommandBuffer") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkBeginCommandBuffer);
  if (std::strcmp(name, "vkEndCommandBuffer") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkEndCommandBuffer);
  if (std::strcmp(name, "vkResetCommandBuffer") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkResetCommandBuffer);
  if (std::strcmp(name, "vkCmdBeginRenderPass") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCmdBeginRenderPass);
  if (std::strcmp(name, "vkCmdEndRenderPass") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCmdEndRenderPass);
  if (std::strcmp(name, "vkCmdBindPipeline") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCmdBindPipeline);
  if (std::strcmp(name, "vkCmdDraw") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCmdDraw);
  if (std::strcmp(name, "vkCmdDrawIndexed") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCmdDrawIndexed);
  if (std::strcmp(name, "vkQueueSubmit") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkQueueSubmit);

  // Memory
  if (std::strcmp(name, "vkMapMemory") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkMapMemory);

  // Descriptors
  if (std::strcmp(name, "vkAllocateDescriptorSets") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkAllocateDescriptorSets);
  if (std::strcmp(name, "vkFreeDescriptorSets") == 0 ||
      std::strcmp(name, "vkResetDescriptorPool") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_stub_ok);
  if (std::strcmp(name, "vkUpdateDescriptorSets") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_stub_void);

  // Handles
  if (std::strcmp(name, "vkCreateComputePipelines") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateComputePipelines);
  if (std::strcmp(name, "vkCreatePipelineCache") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreatePipelineCache);
  if (std::strcmp(name, "vkCreateBufferView") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateBufferView);
  if (std::strcmp(name, "vkCreateEvent") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateEvent);
  if (std::strcmp(name, "vkCreateQueryPool") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_vkCreateQueryPool);

  // Destroys & void Cmd* no-ops
  if (std::strcmp(name, "vkDestroyPipelineCache") == 0 ||
      std::strcmp(name, "vkDestroyBufferView") == 0 ||
      std::strcmp(name, "vkDestroyEvent") == 0 ||
      std::strcmp(name, "vkDestroyQueryPool") == 0 ||
      std::strcmp(name, "vkUnmapMemory") == 0 ||
      std::strcmp(name, "vkGetDeviceMemoryCommitment") == 0 ||
      std::strcmp(name, "vkGetImageSparseMemoryRequirements") == 0 ||
      std::strcmp(name, "vkGetImageSubresourceLayout") == 0 ||
      std::strcmp(name, "vkGetRenderAreaGranularity") == 0 ||
      std::strncmp(name, "vkCmd", 5) == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_stub_void);

  // Misc VK_SUCCESS stubs
  if (std::strcmp(name, "vkFlushMappedMemoryRanges") == 0 ||
      std::strcmp(name, "vkInvalidateMappedMemoryRanges") == 0 ||
      std::strcmp(name, "vkGetPipelineCacheData") == 0 ||
      std::strcmp(name, "vkMergePipelineCaches") == 0 ||
      std::strcmp(name, "vkGetEventStatus") == 0 ||
      std::strcmp(name, "vkSetEvent") == 0 ||
      std::strcmp(name, "vkResetEvent") == 0 ||
      std::strcmp(name, "vkGetQueryPoolResults") == 0 ||
      std::strcmp(name, "vkQueueBindSparse") == 0)
    return reinterpret_cast<PFN_vkVoidFunction>(&b7_stub_ok);

  return nullptr;
}

}  // namespace b7
