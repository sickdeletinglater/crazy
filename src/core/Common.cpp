#include "core/Common.h"

#include <knownfolders.h>
#include <shlobj.h>

#include <cstdarg>
#include <cwctype>
#include <mutex>

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

std::wstring Widen(std::string_view s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring out(static_cast<size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
  return out;
}

std::string Narrow(std::wstring_view s) {
  if (s.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0,
                                    nullptr, nullptr);
  if (n <= 0) return {};
  std::string out(static_cast<size_t>(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr,
                      nullptr);
  return out;
}

std::wstring Trim(std::wstring_view s) {
  size_t a = 0;
  size_t b = s.size();
  while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n')) ++a;
  while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n'))
    --b;
  return std::wstring(s.substr(a, b - a));
}

std::wstring Lower(std::wstring_view s) {
  std::wstring out(s);
  for (wchar_t& c : out) c = static_cast<wchar_t>(towlower(c));
  return out;
}

std::wstring FormatBytes(uint64_t bytes) {
  constexpr double kb = 1024.0;
  constexpr double mb = kb * 1024.0;
  constexpr double gb = mb * 1024.0;
  const double v = static_cast<double>(bytes);
  if (v >= gb) return Wfmt(L"%.1f GB", v / gb);
  if (v >= mb) return Wfmt(L"%.0f MB", v / mb);
  if (v >= kb) return Wfmt(L"%.0f KB", v / kb);
  return Wfmt(L"%llu B", static_cast<unsigned long long>(bytes));
}

std::wstring DataDir() {
  static std::wstring cached;
  static std::once_flag once;
  std::call_once(once, [] {
    PWSTR base = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_CREATE, nullptr, &base)))
      return;
    cached = std::wstring(base) + L"\\Crazy";
    CoTaskMemFree(base);
    CreateDirectoryW(cached.c_str(), nullptr);
  });
  return cached;
}

namespace CLog {

std::wstring Path() {
  const std::wstring dir = DataDir();
  return dir.empty() ? std::wstring() : dir + L"\\crazy.log";
}

void Write(const wchar_t* fmt, ...) {
  wchar_t msg[1024]{};
  va_list ap;
  va_start(ap, fmt);
  _vsnwprintf_s(msg, std::size(msg), _TRUNCATE, fmt, ap);
  va_end(ap);

  SYSTEMTIME st{};
  GetLocalTime(&st);
  const std::wstring line = Wfmt(L"%04u-%02u-%02u %02u:%02u:%02u  %s\r\n", st.wYear, st.wMonth,
                                 st.wDay, st.wHour, st.wMinute, st.wSecond, msg);
  const std::wstring path = Path();
  if (path.empty()) return;
  const std::string utf8 = Narrow(line);
  HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                         nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return;
  DWORD written = 0;
  WriteFile(h, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
  CloseHandle(h);
}

}  // namespace CLog
