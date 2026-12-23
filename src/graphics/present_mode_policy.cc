#include "blox7/graphics/present_mode_policy.h"

#include <algorithm>
#include <cstdlib>

namespace blox7 {
namespace graphics {
namespace {

std::string_view EnvironmentOr(const char *name, const char *fallback) {
  const char *value = std::getenv(name);
  if (value == nullptr || value[0] == '\0') {
    return fallback;
  }
  return value;
}

} // namespace

PresentModePolicy ResolvePresentModePolicy(std::string_view vsync_value,
                                           std::string_view frame_rate_value,
                                           std::string_view present_mode) {
  if (present_mode == "fifo") return PresentModePolicy::kFifo;
  if (present_mode == "mailbox") return PresentModePolicy::kMailbox;
  if (present_mode == "immediate") return PresentModePolicy::kImmediate;
  if (vsync_value == "on" || vsync_value == "1") {
    return PresentModePolicy::kVsync;
  }
  if (vsync_value == "off" || vsync_value == "0") {
    return PresentModePolicy::kUnthrottled;
  }
  if (frame_rate_value == "unlimited") {
    return PresentModePolicy::kUnthrottled;
  }
  // Default to unthrottled instead of host-default so FIFO VSync doesn't snap
  // frames from 34 FPS straight down to 30 FPS on 60 Hz displays.
  if (frame_rate_value.empty() || frame_rate_value == "-1") {
    return PresentModePolicy::kUnthrottled;
  }
  return PresentModePolicy::kUnthrottled;
}

PresentModePolicy CachedPresentModePolicy() {
  static const PresentModePolicy policy = [] {
    return ResolvePresentModePolicy(
        EnvironmentOr("BLOX7_VSYNC", "off"),
        EnvironmentOr("BLOX7_FRAME_RATE_LIMIT", "unlimited"),
        EnvironmentOr("BLOX7_PRESENT_MODE", "immediate"));
  }();
  return policy;
}

std::vector<VkPresentModeKHR>
FilterPresentModes(PresentModePolicy policy,
                   const std::vector<VkPresentModeKHR> &host_modes) {
  if (host_modes.empty()) {
    return host_modes;
  }
  const auto supported = [&](VkPresentModeKHR mode) {
    return std::find(host_modes.begin(), host_modes.end(), mode) !=
           host_modes.end();
  };
  if (const auto explicit_mode = ExplicitPresentMode(policy)) {
    if (supported(*explicit_mode)) return {*explicit_mode};
    // Aggressive fallback chain instead of dropping straight to FIFO.
    static constexpr VkPresentModeKHR kFallbackModes[] = {
        VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR,
        VK_PRESENT_MODE_FIFO_RELAXED_KHR, VK_PRESENT_MODE_FIFO_KHR};
    for (VkPresentModeKHR mode : kFallbackModes) {
      if (supported(mode)) return {mode};
    }
    return {};
  }
  // Prefer IMMEDIATE -> MAILBOX -> FIFO_RELAXED -> FIFO for all non-explicit
  // policies so the swapchain never unnecessarily locks to 30 FPS.
  static constexpr VkPresentModeKHR vsync_modes[] = {
      VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_FIFO_RELAXED_KHR,
      VK_PRESENT_MODE_FIFO_KHR};
  static constexpr VkPresentModeKHR unthrottled_modes[] = {
      VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR,
      VK_PRESENT_MODE_FIFO_RELAXED_KHR, VK_PRESENT_MODE_FIFO_KHR};
  const VkPresentModeKHR *preferred =
      policy == PresentModePolicy::kVsync ? vsync_modes : unthrottled_modes;
  const std::size_t preferred_count =
      policy == PresentModePolicy::kVsync
          ? sizeof(vsync_modes) / sizeof(vsync_modes[0])
          : sizeof(unthrottled_modes) / sizeof(unthrottled_modes[0]);
  for (std::size_t i = 0; i < preferred_count; ++i) {
    if (supported(preferred[i])) {
      return {preferred[i]};
    }
  }
  return host_modes;
}

std::optional<VkPresentModeKHR> ExplicitPresentMode(PresentModePolicy policy) {
  switch (policy) {
  case PresentModePolicy::kFifo: return VK_PRESENT_MODE_FIFO_KHR;
  case PresentModePolicy::kMailbox: return VK_PRESENT_MODE_MAILBOX_KHR;
  case PresentModePolicy::kImmediate: return VK_PRESENT_MODE_IMMEDIATE_KHR;
  default: return std::nullopt;
  }
}

int ResolveSwapInterval(PresentModePolicy policy, int /*requested*/,
                        bool /*composited*/) {
  switch (policy) {
  case PresentModePolicy::kFifo:
  case PresentModePolicy::kVsync:
    return 1;
  default:
    return 0;
  }
}

const char *PresentModeKhrName(VkPresentModeKHR mode) {
  switch (mode) {
  case VK_PRESENT_MODE_IMMEDIATE_KHR:
    return "immediate";
  case VK_PRESENT_MODE_MAILBOX_KHR:
    return "mailbox";
  case VK_PRESENT_MODE_FIFO_KHR:
    return "fifo";
  case VK_PRESENT_MODE_FIFO_RELAXED_KHR:
    return "fifo-relaxed";
  case VK_PRESENT_MODE_FIFO_LATEST_READY_KHR:
    return "fifo-latest-ready";
  default:
    return "other";
  }
}

const char *PresentModePolicyName(PresentModePolicy policy) {
  switch (policy) {
  case PresentModePolicy::kHostDefault:
    return "host-default";
  case PresentModePolicy::kVsync:
    return "vsync";
  case PresentModePolicy::kUnthrottled:
    return "unthrottled";
  case PresentModePolicy::kFifo:
    return "fifo";
  case PresentModePolicy::kMailbox:
    return "mailbox";
  case PresentModePolicy::kImmediate:
    return "immediate";
  }
  return "unknown";
}

std::uint32_t PreferSwapchainMinImageCount(VkPresentModeKHR /*mode*/,
                                           std::uint32_t requested,
                                           std::uint32_t min_images,
                                           std::uint32_t max_images) {
  // Always request at least triple-buffering to avoid acquire stalls.
  std::uint32_t count = std::max(std::max(requested, min_images), 3U);
  if (max_images != 0) {
    count = std::min(count, max_images);
  }
  return count;
}

} // namespace graphics
} // namespace blox7
