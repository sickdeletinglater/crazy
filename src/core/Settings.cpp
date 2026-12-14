#include "core/Settings.h"

#include <cstdio>
#include <map>

namespace cfg {
namespace {

Settings g_settings;

// Small flat-JSON reader: the file only holds scalars, so a full parser would
// be dead weight. Handles quoted strings with escapes, bools and numbers.
std::map<std::wstring, std::wstring> ReadJsonish(const std::wstring& path) {
  std::map<std::wstring, std::wstring> kv;
  HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return kv;
  LARGE_INTEGER size{};
  GetFileSizeEx(h, &size);
  if (size.QuadPart <= 0 || size.QuadPart > 1024 * 1024) {
    CloseHandle(h);
    return kv;
  }
  std::string data(static_cast<size_t>(size.QuadPart), '\0');
  DWORD read = 0;
  ReadFile(h, data.data(), static_cast<DWORD>(data.size()), &read, nullptr);
  CloseHandle(h);
  data.resize(read);
  const std::wstring text = Widen(data);

  size_t i = 0;
  while (i < text.size()) {
    const size_t q1 = text.find(L'"', i);
    if (q1 == std::wstring::npos) break;
    const size_t q2 = text.find(L'"', q1 + 1);
    if (q2 == std::wstring::npos) break;
    const size_t colon = text.find(L':', q2 + 1);
    if (colon == std::wstring::npos) break;
    size_t v = colon + 1;
    while (v < text.size() && (text[v] == L' ' || text[v] == L'\t' || text[v] == L'\r' ||
                               text[v] == L'\n'))
      ++v;
    std::wstring value;
    if (v < text.size() && text[v] == L'"') {
      size_t k = v + 1;
      while (k < text.size()) {
        const wchar_t c = text[k];
        if (c == L'\\' && k + 1 < text.size()) {
          value.push_back(text[k + 1]);
          k += 2;
          continue;
        }
        if (c == L'"') {
          ++k;
          break;
        }
        value.push_back(c);
        ++k;
      }
      i = k;
    } else if (v < text.size() && (text[v] == L't' || text[v] == L'f')) {
      value = text.substr(v, text[v] == L't' ? 4 : 5);
      i = v + 1;
    } else {
      size_t end = v;
      while (end < text.size() && text[end] != L',' && text[end] != L'}' && text[end] != L'\n')
        ++end;
      value = Trim(text.substr(v, end - v));
      i = end;
    }
    kv[text.substr(q1 + 1, q2 - q1 - 1)] = value;
  }
  return kv;
}

bool Bool(const std::map<std::wstring, std::wstring>& m, const wchar_t* key, bool fallback) {
  auto it = m.find(key);
  return it == m.end() ? fallback : it->second == L"true";
}

int Int(const std::map<std::wstring, std::wstring>& m, const wchar_t* key, int fallback) {
  auto it = m.find(key);
  if (it == m.end()) return fallback;
  try {
    return std::stoi(it->second);
  } catch (...) {
    return fallback;
  }
}

void Clamp(Settings& s) {
  if (s.autoIntervalMinutes < 5) s.autoIntervalMinutes = 5;
  if (s.autoIntervalMinutes > 720) s.autoIntervalMinutes = 720;
  if (s.autoThresholdPercent < 60) s.autoThresholdPercent = 60;
  if (s.autoThresholdPercent > 99) s.autoThresholdPercent = 99;
  if (s.cooldownMinutes < 1) s.cooldownMinutes = 1;
  if (s.cooldownMinutes > 120) s.cooldownMinutes = 120;
}

}  // namespace

Settings& Get() { return g_settings; }

std::wstring FilePath() {
  const std::wstring dir = DataDir();
  return dir.empty() ? std::wstring() : dir + L"\\settings.json";
}

void Load() {
  const std::wstring path = FilePath();
  if (path.empty()) return;
  const auto m = ReadJsonish(path);
  if (m.empty()) return;
  Settings& s = g_settings;
  s.launchOnStartup = Bool(m, L"launchOnStartup", s.launchOnStartup);
  s.startHidden = Bool(m, L"startHidden", s.startHidden);
  s.autoIntervalEnabled = Bool(m, L"autoIntervalEnabled", s.autoIntervalEnabled);
  s.autoIntervalMinutes = Int(m, L"autoIntervalMinutes", s.autoIntervalMinutes);
  s.autoThresholdEnabled = Bool(m, L"autoThresholdEnabled", s.autoThresholdEnabled);
  s.autoThresholdPercent = Int(m, L"autoThresholdPercent", s.autoThresholdPercent);
  s.cooldownMinutes = Int(m, L"cooldownMinutes", s.cooldownMinutes);
  s.autoPaused = Bool(m, L"autoPaused", s.autoPaused);
  s.gameGuard = Bool(m, L"gameGuard", s.gameGuard);
  s.cleanAfterGame = Bool(m, L"cleanAfterGame", s.cleanAfterGame);
  Clamp(s);
}

void Save() {
  Settings& s = g_settings;
  Clamp(s);
  std::wstring out = L"{\n";
  auto boolean = [&](const wchar_t* k, bool v, bool comma) {
    out += Wfmt(L"  \"%s\": %s%s\n", k, v ? L"true" : L"false", comma ? L"," : L"");
  };
  auto number = [&](const wchar_t* k, int v, bool comma) {
    out += Wfmt(L"  \"%s\": %d%s\n", k, v, comma ? L"," : L"");
  };
  number(L"version", 1, true);
  boolean(L"launchOnStartup", s.launchOnStartup, true);
  boolean(L"startHidden", s.startHidden, true);
  boolean(L"autoIntervalEnabled", s.autoIntervalEnabled, true);
  number(L"autoIntervalMinutes", s.autoIntervalMinutes, true);
  boolean(L"autoThresholdEnabled", s.autoThresholdEnabled, true);
  number(L"autoThresholdPercent", s.autoThresholdPercent, true);
  number(L"cooldownMinutes", s.cooldownMinutes, true);
  boolean(L"autoPaused", s.autoPaused, true);
  boolean(L"gameGuard", s.gameGuard, true);
  boolean(L"cleanAfterGame", s.cleanAfterGame, false);
  out += L"}\n";

  const std::wstring path = FilePath();
  if (path.empty()) return;
  const std::wstring tmp = path + L".tmp";
  HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return;
  const std::string utf8 = Narrow(out);
  DWORD written = 0;
  WriteFile(h, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
  CloseHandle(h);
  MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

std::wstring DescribeInterval(const Settings& s) {
  if (s.autoIntervalMinutes % 60 == 0) {
    const int h = s.autoIntervalMinutes / 60;
    return Wfmt(L"%d hour%s", h, h == 1 ? L"" : L"s");
  }
  return Wfmt(L"%d min", s.autoIntervalMinutes);
}

std::wstring DescribeThreshold(const Settings& s) {
  return Wfmt(L"%d%%", s.autoThresholdPercent);
}

}  // namespace cfg
