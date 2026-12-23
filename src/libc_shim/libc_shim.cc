#include "libc_shim/libc_shim.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <iostream>
#include <limits.h>
#include <map>
#include <string_view>
#include <unordered_map>
#include <unistd.h>
#include <utility>
#include <vector>

namespace libc_shim {

namespace {

struct MappingEntry {
  std::string android_prefix;
  std::string host_prefix;
  char first_char = '\0';
  size_t android_len = 0;
  size_t host_len = 0;
};

std::unordered_map<std::string, std::string> g_path_mappings;
std::vector<MappingEntry> g_sorted_mappings;
std::vector<std::string> g_ca_bundle_aliases;
std::unordered_map<std::string, std::string> g_mod_files;
std::atomic<bool> g_has_mods{false};

bool g_installed = false;
std::atomic<GuestAllocator> g_guest_allocator{nullptr};

void RebuildSortedMappings() {
  g_sorted_mappings.clear();
  g_sorted_mappings.reserve(g_path_mappings.size());
  for (const auto& [android_prefix, host_prefix] : g_path_mappings) {
    MappingEntry entry;
    entry.android_prefix = android_prefix;
    entry.host_prefix = host_prefix;
    entry.first_char = android_prefix.empty() ? '\0' : android_prefix[0];
    entry.android_len = android_prefix.size();
    entry.host_len = host_prefix.size();
    g_sorted_mappings.push_back(std::move(entry));
  }
  std::sort(g_sorted_mappings.begin(), g_sorted_mappings.end(),
            [](const MappingEntry& a, const MappingEntry& b) {
              return a.android_len > b.android_len;
            });
}

constexpr char kCaBundleOverride[] = "BLOX7_CA_BUNDLE";
constexpr std::array<const char*, 1> kDefaultCaBundles = {
    "/etc/ssl/certs/ca-certificates.crt",
};
constexpr std::array<const char*, 8> kAndroidCaBundlePaths = {
    "/data/user/0/com.roblox.client/files/exe/cacert.pem",
    "/data/data/com.roblox.client/files/exe/cacert.pem",
    "/data/user/0/com.roblox.client/files/exe/ssl/cacert.pem",
    "/data/data/com.roblox.client/files/exe/ssl/cacert.pem",
    "ssl/cacert.pem",
    "content/ssl/cacert.pem",
    "rbx_bin/assets/ssl/cacert.pem",
    "rbx_bin/assets/content/ssl/cacert.pem",
};
constexpr std::array<std::pair<const char*, const char*>, 3> kModFiles = {{
    {"BLOX7_CURSOR_ARROW_FILE", "content/textures/Cursors/KeyboardMouse/ArrowFarCursor.png"},
    {"BLOX7_CURSOR_ARROW_FILE", "content/textures/ArrowCursor.png"},
    {"BLOX7_CURSOR_HAND_FILE", "content/textures/Cursors/KeyboardMouse/ArrowCursor.png"},
}};
constexpr std::array<const char*, 11> kModExtensions = {
    ".png", ".jpg", ".jpeg", ".tga", ".dds", ".ktx", ".ttf", ".otf", ".ogg", ".mp3", ".wav",
};
constexpr char kModSounds[] = "content/sounds/";
constexpr std::array<const char*, 3> kSoundExtensions = {".mp3", ".ogg", ".wav"};
constexpr std::array<std::pair<const char*, const char*>, 2> kRenamedSounds = {{
    {"content/sounds/ouch", "content/sounds/oof"},
    {"content/sounds/uuhhh", "content/sounds/oof"},
}};

std::string Lowercase(std::string text) {
  for (char& ch : text) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return text;
}

bool IsModFile(const std::string& relative) {
  const std::string extension = Lowercase(std::filesystem::path(relative).extension().string());
  if (extension == ".json") return Lowercase(relative).rfind("content/fonts/families/", 0) == 0;
  if (extension.empty()) return Lowercase(relative).rfind(kModSounds, 0) == 0;
  return std::find(kModExtensions.begin(), kModExtensions.end(), extension) != kModExtensions.end();
}

std::string WithoutSoundExtension(std::string name) {
  const auto ends_name = [&name](const std::string& extension) {
    return name.size() > extension.size() &&
           name.compare(name.size() - extension.size(), extension.size(), extension) == 0;
  };
  while (std::any_of(kSoundExtensions.begin(), kSoundExtensions.end(), ends_name)) {
    name.resize(name.size() - 4);
  }
  return name;
}

std::map<std::string, std::string> OtherSoundNames() {
  std::map<std::string, std::string> sounds;
  for (const auto& [name, file] : g_mod_files) {
    if (name.rfind(kModSounds, 0) == 0) sounds.emplace(name, file);
  }
  std::map<std::string, std::string> others;
  for (const auto& [name, file] : sounds) {
    std::vector<std::string> names = {WithoutSoundExtension(name)};
    for (const auto& [old_name, new_name] : kRenamedSounds) {
      if (names.front() == old_name) names.push_back(new_name);
    }
    for (const std::string& other : names) {
      for (const char* extension : kSoundExtensions) {
        if (sounds.count(other + extension) == 0) others.emplace(other + extension, file);
      }
    }
  }
  return others;
}

bool IsReplaceableFont(const std::filesystem::path& path) {
  const std::string name = Lowercase(path.filename().string());
  const std::string extension = Lowercase(path.extension().string());
  return (extension == ".ttf" || extension == ".otf") && name.rfind("noto", 0) != 0 &&
         name != "robloxemoji.ttf" && name != "twemojimozilla.ttf";
}

const char* GetEnvNonEmpty(const char* name) {
  const char* value = std::getenv(name);
  return value != nullptr && value[0] != '\0' ? value : nullptr;
}

std::string RuntimeRoot() {
  const char* runtime_root = std::getenv("BLOX7_RUNTIME_ROOT");
  return runtime_root != nullptr ? runtime_root : "";
}

std::string DefaultDataRoot() {
  return RuntimeRoot() + "/data";
}

inline bool PrefixMatchesPath(const char* path, size_t path_len,
                              const MappingEntry& entry) noexcept {
  if (path_len < entry.android_len || path[0] != entry.first_char) {
    return false;
  }
  if (std::memcmp(path, entry.android_prefix.data(), entry.android_len) != 0) {
    return false;
  }
  return path_len == entry.android_len || path[entry.android_len] == '/';
}

// Fast zero-alloc path rewrite into stack buffer; falls back to heap only if >= PATH_MAX.
inline const char* HostPath(const char* path, char* stack_buf,
                            std::string* heap_fallback = nullptr) noexcept {
  if (__builtin_expect(path == nullptr, 0)) {
    return nullptr;
  }
  const size_t path_len = std::strlen(path);
  for (const MappingEntry& entry : g_sorted_mappings) {
    if (PrefixMatchesPath(path, path_len, entry)) {
      const size_t tail_len = path_len - entry.android_len;
      const size_t out_len = entry.host_len + tail_len;
      if (__builtin_expect(out_len < PATH_MAX, 1)) {
        std::memcpy(stack_buf, entry.host_prefix.data(), entry.host_len);
        std::memcpy(stack_buf + entry.host_len, path + entry.android_len, tail_len + 1);
        return stack_buf;
      }
      if (heap_fallback != nullptr) {
        heap_fallback->clear();
        heap_fallback->reserve(out_len);
        heap_fallback->append(entry.host_prefix);
        heap_fallback->append(path + entry.android_len, tail_len);
        return heap_fallback->c_str();
      }
      break;
    }
  }
  return path;
}

bool ValidateHostCaBundle(const char* path, std::string* canonical_path) {
  if (path == nullptr || path[0] != '/' || canonical_path == nullptr) {
    return false;
  }

  char resolved_path[PATH_MAX];
  if (::realpath(path, resolved_path) == nullptr || resolved_path[0] != '/') {
    return false;
  }

  const int fd = ::open(resolved_path, O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    return false;
  }
  struct stat file_status {};
  const bool status_available = ::fstat(fd, &file_status) == 0;
  const int close_result = ::close(fd);
  const bool has_read_permission =
      status_available &&
      (file_status.st_mode & (S_IRUSR | S_IRGRP | S_IROTH)) != 0;
  if (!status_available || close_result != 0 || !S_ISREG(file_status.st_mode) ||
      file_status.st_size <= 0 || !has_read_permission) {
    return false;
  }

  *canonical_path = resolved_path;
  return true;
}

bool EnsureDirectory(const std::string& path) {
  if (path.empty()) {
    return false;
  }

  std::string partial;
  size_t index = 0;
  if (path[0] == '/') {
    partial = "/";
    index = 1;
  }

  while (index <= path.size()) {
    const size_t next = path.find('/', index);
    std::string component =
        path.substr(index, next == std::string::npos ? next : next - index);
    if (!component.empty()) {
      if (partial.size() > 1 && partial.back() != '/') {
        partial.push_back('/');
      }
      partial += component;
      if (::mkdir(partial.c_str(), 0755) != 0 && errno != EEXIST) {
        return false;
      }
    }
    if (next == std::string::npos) {
      break;
    }
    index = next + 1;
  }

  return true;
}

void EnsureDefaultDataLayout(const std::string& data_root) {
  EnsureDirectory(data_root);
  EnsureDirectory(data_root + "/files");
  EnsureDirectory(data_root + "/cache");
  EnsureDirectory(data_root + "/shared_prefs");
  EnsureDirectory(data_root + "/rbx-storage");
  EnsureDirectory(data_root + "/appData");
  EnsureDirectory(data_root + "/appData/LocalStorage");
  EnsureDirectory(data_root + "/appData/rbx-storage");
  EnsureDirectory(data_root + "/files/appData");
  EnsureDirectory(data_root + "/files/appData/LocalStorage");
  EnsureDirectory(data_root + "/files/appData/OTAPatchBackups");
  EnsureDirectory(data_root + "/files/appData/rbx-storage");
  EnsureDirectory(data_root + "/cache/ContentProvider_2");
  EnsureDirectory(data_root + "/cache/rbx-storage");
  EnsureDirectory(data_root + "/cache/sounds");
  EnsureDirectory(data_root + "/sdcard/Android/data/com.roblox.client");
  EnsureDirectory(data_root + "/sdcard/Android/data/com.roblox.client/files");
  EnsureDirectory(data_root + "/sdcard/Android/data/com.roblox.client/cache");
}

}  // namespace

void ConfigureGuestAllocator(GuestAllocator allocator) noexcept {
  g_guest_allocator.store(allocator, std::memory_order_release);
}

GuestAllocator GuestAllocatorForCalls() noexcept {
  return g_guest_allocator.load(std::memory_order_acquire);
}

HostCaBundleResolution ResolveHostCaBundle() {
  const char* override_path = std::getenv(kCaBundleOverride);
  if (override_path != nullptr) {
    HostCaBundleResolution resolution;
    resolution.from_override = true;
    if (!ValidateHostCaBundle(override_path, &resolution.host_path)) {
      resolution.status = HostCaBundleStatus::kInvalidOverride;
      resolution.host_path.clear();
      return resolution;
    }
    resolution.status = HostCaBundleStatus::kReady;
    return resolution;
  }

  for (const char* candidate : kDefaultCaBundles) {
    HostCaBundleResolution resolution;
    if (ValidateHostCaBundle(candidate, &resolution.host_path)) {
      resolution.status = HostCaBundleStatus::kReady;
      return resolution;
    }
  }
  return {};
}

HostCaBundleResolution ConfigureHostCaBundlePathMappings() {
  for (const auto& alias : g_ca_bundle_aliases) g_path_mappings.erase(alias);
  RebuildSortedMappings();
  g_ca_bundle_aliases.assign(kAndroidCaBundlePaths.begin(), kAndroidCaBundlePaths.end());
  if (const char* content = GetEnvNonEmpty("BLOX7_ASSET_PATH")) {
    auto root = std::filesystem::path(content).lexically_normal();
    if (root.filename().empty()) root = root.parent_path();
    g_ca_bundle_aliases.push_back((root / "ssl/cacert.pem").string());
    if (root.filename() == "content")
      g_ca_bundle_aliases.push_back((root.parent_path() / "ssl/cacert.pem").string());
  }

  HostCaBundleResolution resolution = ResolveHostCaBundle();
  if (!resolution.ok()) {
    return resolution;
  }
  for (const auto& alias : g_ca_bundle_aliases)
    RegisterPathMapping(alias, resolution.host_path);
  return resolution;
}

void ConfigureModPathMappings() {
  std::string assets;
  if (const char* content = GetEnvNonEmpty("BLOX7_ASSET_PATH")) {
    auto root = std::filesystem::path(content).lexically_normal();
    if (root.filename().empty()) root = root.parent_path();
    if (root.filename() == "content") assets = root.parent_path().string();
  }
  const auto map = [&assets](const std::string& relative, const std::string& file) {
    g_mod_files[Lowercase(relative)] = file;
    if (relative.rfind("content/", 0) == 0) RegisterPathMapping(relative, file);
    RegisterPathMapping("rbx_bin/assets/" + relative, file);
    if (!assets.empty()) RegisterPathMapping(assets + "/" + relative, file);
  };
  std::error_code error;
  if (const char* mods = GetEnvNonEmpty("BLOX7_MODS_DIR")) {
    const std::filesystem::path root(mods);
    std::filesystem::recursive_directory_iterator iterator(root, error);
    const std::filesystem::recursive_directory_iterator end;
    while (!error && iterator != end) {
      const std::string relative = iterator->path().lexically_relative(root).generic_string();
      if (iterator->is_regular_file(error) && IsModFile(relative)) map(relative, iterator->path().string());
      iterator.increment(error);
    }
    error.clear();
    for (const auto& [name, file] : OtherSoundNames()) map(name, file);
  }
  g_has_mods.store(!g_mod_files.empty(), std::memory_order_release);
  const char* font = GetEnvNonEmpty("BLOX7_FONT_FILE");
  if (font != nullptr && !assets.empty() && access(font, R_OK) == 0) {
    for (const std::string folder : {"content/fonts", "fonts"}) {
      std::filesystem::directory_iterator iterator(assets + "/" + folder, error);
      const std::filesystem::directory_iterator end;
      while (!error && iterator != end) {
        if (IsReplaceableFont(iterator->path())) map(folder + "/" + iterator->path().filename().string(), font);
        iterator.increment(error);
      }
      error.clear();
    }
  }
  for (const auto& [variable, relative] : kModFiles) {
    const char* file = GetEnvNonEmpty(variable);
    if (file != nullptr && access(file, R_OK) == 0) map(relative, file);
  }
}

bool HasMods() { return g_has_mods.load(std::memory_order_acquire); }

bool HasModAsset(std::string_view name) {
  if (!g_has_mods.load(std::memory_order_acquire)) return false;
  const std::string wanted = Lowercase(std::string(name));
  return g_mod_files.count("content/" + wanted) != 0 || g_mod_files.count("extracontent/" + wanted) != 0;
}

const char* HostCaBundleStatusName(HostCaBundleStatus status) {
  switch (status) {
    case HostCaBundleStatus::kReady:
      return "Ready";
    case HostCaBundleStatus::kInvalidOverride:
      return "InvalidOverride";
    case HostCaBundleStatus::kUnavailable:
      return "Unavailable";
  }
  return "Unknown";
}

void Install() {
  if (g_installed) {
    return;
  }
  g_installed = true;

  const std::string data_root = DefaultDataRoot();

  RegisterPathMapping("/data/user/0/com.roblox.client", data_root);
  RegisterPathMapping("/data/data/com.roblox.client", data_root);
  const HostCaBundleResolution ca_bundle =
      ConfigureHostCaBundlePathMappings();
  if (ca_bundle.ok()) {
    std::cout << "  [libc_shim] Host CA bundle mapped from "
              << (ca_bundle.from_override ? "validated override"
                                          : "system trust store")
              << '\n';
  } else {
    std::cerr << "  [libc_shim] Host CA bundle unavailable: "
              << HostCaBundleStatusName(ca_bundle.status)
              << "; TLS verification remains fail-closed\n";
  }
  const char* cache_root = GetEnvNonEmpty("BLOX7_ANDROID_CACHE_HOST_ROOT");
  if (cache_root != nullptr) {
    RegisterPathMapping("/data/user/0/com.roblox.client/cache", cache_root);
    RegisterPathMapping("/data/data/com.roblox.client/cache", cache_root);
    EnsureDirectory(cache_root);
  }
  const char* shader_cache_path =
      GetEnvNonEmpty("BLOX7_VULKAN_SHADER_CACHE_HOST_PATH");
  if (shader_cache_path != nullptr) {
    RegisterPathMapping(
        "/data/user/0/com.roblox.client/shadercachevk.bin",
        shader_cache_path);
    RegisterPathMapping(
        "/data/data/com.roblox.client/shadercachevk.bin",
        shader_cache_path);
  }
  const char* asset_content_root = GetEnvNonEmpty("BLOX7_ASSET_PATH");
  if (asset_content_root != nullptr) {
    std::string content_root(asset_content_root);
    while (content_root.size() > 1 && content_root.back() == '/') {
      content_root.pop_back();
    }
    const std::string content_suffix = "/content";
    if (content_root.size() > content_suffix.size() &&
        content_root.compare(content_root.size() - content_suffix.size(),
                             content_suffix.size(), content_suffix) == 0) {
      const std::string assets_root = content_root.substr(
          0, content_root.size() - content_suffix.size());
      RegisterPathMapping("content", content_root);
      RegisterPathMapping("rbx_bin/assets/content", content_root);
      RegisterPathMapping("rbx_bin/assets", assets_root);
    }
  }
  ConfigureModPathMappings();
  RegisterPathMapping("/sdcard/Android/data/com.roblox.client",
                      data_root + "/sdcard/Android/data/com.roblox.client");
  RegisterPathMapping("/storage/emulated/0/Android/data/com.roblox.client",
                      data_root + "/sdcard/Android/data/com.roblox.client");
  EnsureDefaultDataLayout(data_root);

  std::cout << "  [libc_shim] Path shims installed ("
            << g_path_mappings.size() << " prefix mappings)\n";
}

std::string TranslatePath(const std::string& android_path) {
  for (const MappingEntry& entry : g_sorted_mappings) {
    if (PrefixMatchesPath(android_path.c_str(), android_path.size(), entry)) {
      std::string out;
      out.reserve(entry.host_len + (android_path.size() - entry.android_len));
      out.append(entry.host_prefix);
      out.append(android_path, entry.android_len, std::string::npos);
      return out;
    }
  }
  return android_path;
}

void RegisterPathMapping(const std::string& android_prefix,
                         const std::string& host_prefix) {
  g_path_mappings[android_prefix] = host_prefix;
  RebuildSortedMappings();
}

}  // namespace libc_shim

extern "C" bool blox7_mod_file(const char* relative, char* file, size_t size) {
  if (__builtin_expect(
          relative == nullptr || file == nullptr ||
              !libc_shim::g_has_mods.load(std::memory_order_acquire),
          1)) {
    return false;
  }
  static thread_local std::string key;
  key.assign(relative);
  for (char& ch : key) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  const auto found = libc_shim::g_mod_files.find(key);
  if (found == libc_shim::g_mod_files.end() || found->second.size() >= size) {
    return false;
  }
  std::memcpy(file, found->second.c_str(), found->second.size() + 1);
  return true;
}

extern "C" int blox7_open(const char* path, int flags, ...) {
  char buf[PATH_MAX];
  std::string fallback;
  const char* host_path = libc_shim::HostPath(path, buf, &fallback);
  if ((flags & O_CREAT) != 0) {
    va_list args;
    va_start(args, flags);
    mode_t mode = static_cast<mode_t>(va_arg(args, int));
    va_end(args);
    return ::open(host_path, flags, mode);
  }
  return ::open(host_path, flags);
}

extern "C" int blox7___open_2(const char* path, int flags) {
  char buf[PATH_MAX];
  std::string fallback;
  const char* host_path = libc_shim::HostPath(path, buf, &fallback);
  if ((flags & O_CREAT) != 0) {
    return ::open(host_path, flags, 0600);
  }
  return ::open(host_path, flags);
}

extern "C" FILE* blox7_fopen(const char* path, const char* mode) {
  char buf[PATH_MAX];
  std::string fallback;
  return ::fopen(libc_shim::HostPath(path, buf, &fallback), mode);
}

extern "C" int blox7_access(const char* path, int mode) {
  char buf[PATH_MAX];
  std::string fallback;
  return ::access(libc_shim::HostPath(path, buf, &fallback), mode);
}

extern "C" int blox7_stat(const char* path, struct stat* statbuf) {
  char buf[PATH_MAX];
  std::string fallback;
  return ::stat(libc_shim::HostPath(path, buf, &fallback), statbuf);
}

extern "C" int blox7_lstat(const char* path, struct stat* statbuf) {
  char buf[PATH_MAX];
  std::string fallback;
  return ::lstat(libc_shim::HostPath(path, buf, &fallback), statbuf);
}

extern "C" int blox7_statvfs(const char* path, struct statvfs* statbuf) {
  char buf[PATH_MAX];
  std::string fallback;
  return ::statvfs(libc_shim::HostPath(path, buf, &fallback), statbuf);
}

extern "C" int blox7_statfs(const char* path, struct statfs* statbuf) {
  char buf[PATH_MAX];
  std::string fallback;
  return ::statfs(libc_shim::HostPath(path, buf, &fallback), statbuf);
}

extern "C" int blox7_mkdir(const char* path, mode_t mode) {
  char buf[PATH_MAX];
  std::string fallback;
  return ::mkdir(libc_shim::HostPath(path, buf, &fallback), mode);
}

extern "C" DIR* blox7_opendir(const char* path) {
  char buf[PATH_MAX];
  std::string fallback;
  return ::opendir(libc_shim::HostPath(path, buf, &fallback));
}

extern "C" int blox7_rename(const char* old_path, const char* new_path) {
  char old_buf[PATH_MAX];
  char new_buf[PATH_MAX];
  std::string old_fallback;
  std::string new_fallback;
  return ::rename(libc_shim::HostPath(old_path, old_buf, &old_fallback),
                  libc_shim::HostPath(new_path, new_buf, &new_fallback));
}

extern "C" int blox7_unlink(const char* path) {
  char buf[PATH_MAX];
  std::string fallback;
  return ::unlink(libc_shim::HostPath(path, buf, &fallback));
}

extern "C" int blox7_rmdir(const char* path) {
  char buf[PATH_MAX];
  std::string fallback;
  return ::rmdir(libc_shim::HostPath(path, buf, &fallback));
}

extern "C" char* blox7_realpath(const char* path, char* resolved_path) {
  char buf[PATH_MAX];
  std::string fallback;
  const char* host_path = libc_shim::HostPath(path, buf, &fallback);
  if (resolved_path != nullptr) {
    return ::realpath(host_path, resolved_path);
  }

  char canonical_path[PATH_MAX];
  if (::realpath(host_path, canonical_path) == nullptr) {
    return nullptr;
  }
  const size_t bytes = std::strlen(canonical_path) + 1;
  libc_shim::GuestAllocator allocator = libc_shim::GuestAllocatorForCalls();
  if (allocator == nullptr) {
    return ::strdup(canonical_path);
  }
  auto* result = static_cast<char*>(allocator(bytes));
  if (result == nullptr) {
    errno = ENOMEM;
    return nullptr;
  }
  std::memcpy(result, canonical_path, bytes);
  return result;
}

extern "C" ssize_t blox7_readlink(const char* path, char* buf,
                                      size_t bufsiz) {
  char stack_buf[PATH_MAX];
  std::string fallback;
  return ::readlink(libc_shim::HostPath(path, stack_buf, &fallback), buf, bufsiz);
}

extern "C" ssize_t blox7___readlink_chk(const char* path, char* buf,
                                            size_t len, size_t buf_len) {
  if (len > static_cast<size_t>(SSIZE_MAX)) {
    std::fprintf(stderr,
                 "FORTIFY: readlink: size %zu > SSIZE_MAX\n", len);
    std::abort();
  }
  if (len > buf_len) {
    std::fprintf(stderr,
                 "FORTIFY: readlink: prevented %zu-byte write into "
                 "%zu-byte buffer\n",
                 len, buf_len);
    std::abort();
  }
  return blox7_readlink(path, buf, len);
}
