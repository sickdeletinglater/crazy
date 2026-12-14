// Common.h - small shared helpers (strings, formatting, file log).
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <string>
#include <string_view>

std::wstring Widen(std::string_view s);
std::string Narrow(std::wstring_view s);
std::wstring Trim(std::wstring_view s);
std::wstring Lower(std::wstring_view s);

template <typename... Args>
std::wstring Wfmt(const wchar_t* fmt, Args... args) {
  const int n = _scwprintf(fmt, args...);
  if (n <= 0) return std::wstring();
  std::wstring out(static_cast<size_t>(n) + 1, L'\0');
  swprintf_s(out.data(), out.size(), fmt, args...);
  out.resize(static_cast<size_t>(n));
  return out;
}

// "17.3 GB", "812 MB", "48 KB" - one decimal above the gigabyte line.
std::wstring FormatBytes(uint64_t bytes);

// %APPDATA%\Crazy, created on first use.
std::wstring DataDir();

// Append-only text log in %APPDATA%\Crazy\crazy.log.
namespace CLog {
void Write(const wchar_t* fmt, ...);
std::wstring Path();
}  // namespace CLog
