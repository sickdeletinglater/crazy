#include "core/Autostart.h"

namespace {
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kValue[] = L"Crazy";

std::wstring CurrentExe() {
  wchar_t buf[MAX_PATH * 2]{};
  const DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
  return std::wstring(buf, n);
}
}  // namespace

bool AutostartEnabled() {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
  wchar_t data[MAX_PATH * 2]{};
  DWORD bytes = sizeof(data);
  DWORD type = 0;
  const LONG rc = RegQueryValueExW(key, kValue, nullptr, &type, reinterpret_cast<BYTE*>(data),
                                   &bytes);
  RegCloseKey(key);
  return rc == ERROR_SUCCESS && type == REG_SZ && data[0] != L'\0';
}

bool ApplyAutostart(bool enabled, bool startHidden) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                      nullptr) != ERROR_SUCCESS)
    return false;

  bool ok = true;
  if (enabled) {
    const std::wstring command =
        L"\"" + CurrentExe() + L"\"" + (startHidden ? L" --hidden" : L"");
    ok = RegSetValueExW(key, kValue, 0, REG_SZ,
                        reinterpret_cast<const BYTE*>(command.c_str()),
                        static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
  } else {
    const LONG rc = RegDeleteValueW(key, kValue);
    ok = rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND;
  }
  RegCloseKey(key);
  CLog::Write(L"autostart: enabled=%d hidden=%d ok=%d", enabled ? 1 : 0, startHidden ? 1 : 0,
              ok ? 1 : 0);
  return ok;
}
