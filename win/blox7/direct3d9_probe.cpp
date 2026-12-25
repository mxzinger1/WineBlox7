#include <d3d9.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "../../include/direct3d9/card_caps.h"
#include "blox7.h"

namespace blox7 {
namespace {

constexpr DWORD kPatienceMs = 10000;

std::string card_id(unsigned long vendor, unsigned long device) {
  char id[24];
  std::snprintf(id, sizeof id, "%04lx:%04lx", vendor, device);
  return id;
}

void log_dxvk(const Paths& paths, const std::wstring& message) {
  const std::wstring log = newest_session_log(paths);
  if (!log.empty()) append_line(log, L"[dxvk] " + message);
}

}  // namespace

std::string direct3d9_adapters(IDirect3D9* d3d) {
  std::string text;
  for (UINT i = 0; i < d3d->GetAdapterCount(); ++i) {
    D3DADAPTER_IDENTIFIER9 id{};
    D3DDISPLAYMODE mode{};
    D3DCAPS9 caps{};
    d3d->GetAdapterIdentifier(i, 0, &id);
    if (FAILED(d3d->GetAdapterDisplayMode(i, &mode)) || mode.Format == D3DFMT_UNKNOWN) mode.Format = D3DFMT_X8R8G8B8;
    char features[16] = "-";
    if (SUCCEEDED(d3d->GetDeviceCaps(i, D3DDEVTYPE_HAL, &caps)))
      std::snprintf(features, sizeof features, "%08x", b9::RequiredByCaps(d3d, i, mode.Format, caps));
    text += card_id(id.VendorId, id.DeviceId) + " " + features + "\n";
  }
  return text;
}

int direct3d9_check() {
  SetErrorMode(GetErrorMode() | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const Paths paths = resolve_paths();
  const std::wstring dxvk_dir = find_dxvk_dir(paths, L"sarek");
  if (dxvk_dir.empty()) {
    log_dxvk(paths, L"direct3d9_check: Sarek DXVK folder or d3d9.dll NOT FOUND under " + paths.runtime + L"\\DXVK\\Sarek");
    std::fprintf(stderr, "  [d3d9] ERROR: Sarek DXVK folder not found under %ls\\DXVK\\Sarek\n", paths.runtime.c_str());
    return 1;
  }
  log_dxvk(paths, L"direct3d9_check: found DXVK dir -> " + dxvk_dir);

  const std::wstring d3d9_path = dxvk_dir + L"\\d3d9.dll";
  HMODULE d3d9 = LoadLibraryExW(d3d9_path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  if (!d3d9) {
    const DWORD err = GetLastError();
    log_dxvk(paths, L"direct3d9_check: FAILED to load " + d3d9_path + L" (error " + std::to_wstring(err) + L")");
    std::fprintf(stderr, "  [d3d9] ERROR: failed to load DXVK d3d9.dll from %ls (error %lu)\n",
                 d3d9_path.c_str(), static_cast<unsigned long>(err));
    return 1;
  }
  log_dxvk(paths, L"direct3d9_check: LOADED " + d3d9_path);

  using Create = IDirect3D9*(WINAPI*)(UINT);
  const auto create =
      reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(d3d9, "Direct3DCreate9")));
  if (!create) {
    log_dxvk(paths, L"direct3d9_check: Direct3DCreate9 NOT FOUND in " + d3d9_path);
    std::fprintf(stderr, "  [d3d9] ERROR: Direct3DCreate9 not found in %ls\n", d3d9_path.c_str());
    return 1;
  }

  IDirect3D9* d3d = create(D3D_SDK_VERSION);
  if (!d3d) {
    log_dxvk(paths, L"direct3d9_check: Direct3DCreate9 returned null");
    std::fprintf(stderr, "  [d3d9] ERROR: Direct3DCreate9 returned null\n");
    return 1;
  }

  const std::string text = direct3d9_adapters(d3d);
  DWORD done = 0;
  return WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), text.data(), static_cast<DWORD>(text.size()), &done, nullptr) ? 0 : 1;
}

std::vector<Direct3D9Adapter> parse_direct3d9_adapters(const std::string& text) {
  std::vector<Direct3D9Adapter> adapters;
  size_t at = 0;
  while (at < text.size()) {
    const size_t end = std::min(text.find('\n', at), text.size());
    const std::string line = text.substr(at, end - at);
    at = end + 1;
    Direct3D9Adapter adapter;
    char features[16] = "";
    if (std::sscanf(line.c_str(), "%4x:%4x %15s", &adapter.vendor, &adapter.device, features) != 3) continue;
    adapter.driver = features[0] != '-';
    if (adapter.driver) adapter.features = static_cast<uint32_t>(std::strtoul(features, nullptr, 16));
    adapters.push_back(adapter);
  }
  return adapters;
}

Direct3D9Support direct3d9_support(const std::wstring& exe) {
  Direct3D9Support support;
  SECURITY_ATTRIBUTES inherited{sizeof inherited, nullptr, TRUE};
  HANDLE answer = nullptr, output = nullptr;
  if (!CreatePipe(&answer, &output, &inherited, 0)) return support;
  SetHandleInformation(answer, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW startup{};
  startup.cb = sizeof startup;
  startup.dwFlags = STARTF_USESTDHANDLES | STARTF_FORCEOFFFEEDBACK;
  startup.hStdOutput = output;
  PROCESS_INFORMATION process{};
  std::wstring command = L"\"" + exe + L"\" --d3d9-check";
  support.asked = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
                                 &startup, &process);
  CloseHandle(output);
  if (support.asked) {
    DWORD code = 1, waiting = 0, got = 0;
    if (WaitForSingleObject(process.hProcess, kPatienceMs) == WAIT_OBJECT_0) GetExitCodeProcess(process.hProcess, &code);
    else TerminateProcess(process.hProcess, 1);
    support.answered = code == 0;
    if (PeekNamedPipe(answer, nullptr, 0, nullptr, &waiting, nullptr) && waiting) {
      std::string text(waiting, '\0');
      if (ReadFile(answer, text.data(), waiting, &got, nullptr)) support.adapters = parse_direct3d9_adapters(text.substr(0, got));
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
  }
  CloseHandle(answer);
  return support;
}

std::wstring direct3d9_trouble(const Direct3D9Support& support, const std::wstring& gpu) {
  if (!support.asked) return {};
  if (!support.answered || support.adapters.empty()) return widen(kDriverHasNo3d);
  const Direct3D9Adapter* card = &support.adapters.front();
  for (const Direct3D9Adapter& adapter : support.adapters)
    if (card_id(adapter.vendor, adapter.device) == narrow(gpu)) {
      card = &adapter;
      break;
    }
  if (!card->driver) return widen(kDriverHasNo3d);
  return b9::FirstMissing(card->features) ? widen(kCardTooOld) : std::wstring();
}

}  // namespace blox7
