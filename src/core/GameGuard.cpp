#include "core/GameGuard.h"

#include <commdlg.h>
#include <tlhelp32.h>

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

#pragma comment(lib, "comdlg32.lib")

namespace gameguard {
namespace {

const wchar_t* const kGameExes[] = {
#include "core/GameTitles.inc"
};

// Tools that sit in a games folder but are not games. Wallpaper Engine is the
// usual one: it runs all day from steamapps\common and would block the rule.
const wchar_t* const kNotGameExes[] = {
    L"wallpaper32.exe",
    L"wallpaper64.exe",
    // Store clients: they only look like games because of their folder.
    L"battle.net.exe",
    L"epicgameslauncher.exe",
    L"epicwebhelper.exe",
    L"riotclientservices.exe",
    L"riotclientux.exe",
};

// Install folders of the big stores. A process started from one of these is a
// game even when its exe name is not in the table above.
const wchar_t* const kGameFolders[] = {
    L"\\steamapps\\common\\",      L"\\steamlibrary\\",
    L"\\epic games\\",             L"\\riot games\\league of legends\\",
    L"\\riot games\\valorant\\",   L"\\gog games\\",
    L"\\gog galaxy\\games\\",      L"\\ubisoft game launcher\\games\\",
    L"\\origin games\\",           L"\\ea games\\",
    L"\\xboxgames\\",              L"\\amazon games\\",
    L"\\itch\\apps\\",             L"\\games\\",
};

// Folder of an image path, without the trailing slash.
std::wstring FolderOf(const std::wstring& path) {
  const size_t cut = path.find_last_of(L"\\/");
  return cut == std::wstring::npos ? std::wstring() : path.substr(0, cut);
}

bool FileExists(const std::wstring& path) {
  const DWORD attr = GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool DirExists(const std::wstring& path) {
  const DWORD attr = GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

// Unreal names its builds <Game>-Win64-Shipping.exe (or -Win32 / -WinGDK for
// 32-bit and Xbox). No tool, browser or launcher uses that suffix.
bool NameLooksLikeGame(const std::wstring& exe) {
  static const wchar_t* const kSuffixes[] = {
      L"-win64-shipping.exe",  L"-win32-shipping.exe", L"-wingdk-shipping.exe",
      L"-shipping.exe",        L"_win64_shipping.exe",
  };
  for (const wchar_t* suffix : kSuffixes) {
    const std::wstring tail = suffix;
    if (exe.size() > tail.size() && exe.compare(exe.size() - tail.size(), tail.size(), tail) == 0)
      return true;
  }
  return false;
}

// Files and folders that engines and stores leave next to a real game exe. A
// browser, a launcher or an editor never ships these, so they are safe to look
// for and they catch games whose name nobody could list in advance.
bool FolderHasGameFiles(const std::wstring& folder) {
  if (folder.empty()) return false;
  // Nothing under the Windows folder is a game. Skipping it also keeps the
  // walk cheap on machines with many system processes.
  if (folder.find(L"\\windows\\") != std::wstring::npos) return false;

  // Folder checks cost a few file system calls, so each answer is kept.
  static std::unordered_map<std::wstring, bool> cache;
  const auto hit = cache.find(folder);
  if (hit != cache.end()) return hit->second;
  if (cache.size() > 1024) cache.clear();

  static const wchar_t* const kFiles[] = {
      L"\\unityplayer.dll",   L"\\gameassembly.dll",      L"\\unitycrashhandler64.exe",
      L"\\unitycrashhandler32.exe", L"\\steam_api64.dll",  L"\\steam_api.dll",
      L"\\steam_appid.txt",   L"\\eossdk-win64-shipping.dll", L"\\galaxy64.dll",
  };
  static const wchar_t* const kDirs[] = {
      L"\\easyanticheat", L"\\battleye", L"\\content\\paks", L"\\engine\\binaries",
  };

  bool found = false;
  for (const wchar_t* file : kFiles) {
    if (FileExists(folder + file)) {
      found = true;
      break;
    }
  }
  if (!found) {
    for (const wchar_t* dir : kDirs) {
      if (DirExists(folder + dir)) {
        found = true;
        break;
      }
    }
  }
  cache[folder] = found;
  return found;
}

std::vector<std::wstring> g_user;
bool g_loaded = false;

const std::unordered_set<std::wstring>& Table() {
  static const std::unordered_set<std::wstring> table = [] {
    std::unordered_set<std::wstring> set;
    for (const wchar_t* name : kGameExes) set.emplace(name);
    return set;
  }();
  return table;
}

std::wstring UserFile() {
  const std::wstring dir = DataDir();
  return dir.empty() ? std::wstring() : dir + L"\\games.txt";
}

std::wstring ExeName(const std::wstring& path) {
  const size_t cut = path.find_last_of(L"\\/");
  return cut == std::wstring::npos ? path : path.substr(cut + 1);
}

bool InUserList(const std::wstring& exe) {
  return std::find(g_user.begin(), g_user.end(), exe) != g_user.end();
}

void SaveUser() {
  const std::wstring path = UserFile();
  if (path.empty()) return;
  std::wstring text;
  for (const auto& name : g_user) text += name + L"\r\n";
  const std::string utf8 = Narrow(text);
  HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return;
  DWORD written = 0;
  WriteFile(h, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
  CloseHandle(h);
}

void LoadUser() {
  g_loaded = true;
  g_user.clear();
  const std::wstring path = UserFile();
  if (path.empty()) return;

  HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return;
  LARGE_INTEGER size{};
  GetFileSizeEx(h, &size);
  if (size.QuadPart <= 0 || size.QuadPart > 64 * 1024) {
    CloseHandle(h);
    return;
  }
  std::string data(static_cast<size_t>(size.QuadPart), '\0');
  DWORD read = 0;
  ReadFile(h, data.data(), static_cast<DWORD>(data.size()), &read, nullptr);
  CloseHandle(h);
  data.resize(read);

  const std::wstring text = Widen(data);
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find_first_of(L"\r\n", start);
    if (end == std::wstring::npos) end = text.size();
    const std::wstring line = Lower(Trim(text.substr(start, end - start)));
    if (!line.empty()) g_user.push_back(line);
    start = end + 1;
  }
}

// Full image path of a process. Empty for protected or vanished processes.
std::wstring ProcessPath(DWORD pid) {
  HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!p) return {};
  wchar_t buf[MAX_PATH * 2]{};
  DWORD n = static_cast<DWORD>(std::size(buf));
  std::wstring out;
  if (QueryFullProcessImageNameW(p, 0, buf, &n)) out.assign(buf, n);
  CloseHandle(p);
  return out;
}

}  // namespace

const std::vector<std::wstring>& UserGames() {
  if (!g_loaded) LoadUser();
  return g_user;
}

void AddUserGames(const std::vector<std::wstring>& names) {
  UserGames();
  bool changed = false;
  for (const std::wstring& raw : names) {
    std::wstring name = Lower(Trim(raw));
    if (name.empty()) continue;
    if (name.find(L'.') == std::wstring::npos) name += L".exe";
    if (InUserList(name)) continue;
    if (g_user.size() >= 32) break;  // keeps the card and the file short
    g_user.push_back(name);
    changed = true;
  }
  if (changed) SaveUser();
}

void RemoveUserGame(const std::wstring& name) {
  UserGames();
  const std::wstring key = Lower(Trim(name));
  const auto it = std::remove(g_user.begin(), g_user.end(), key);
  if (it == g_user.end()) return;
  g_user.erase(it, g_user.end());
  SaveUser();
}

bool IsGameName(const std::wstring& exe) {
  UserGames();
  const std::wstring key = Lower(exe);
  for (const wchar_t* notGame : kNotGameExes) {
    if (key == notGame) return false;
  }
  return Table().count(key) != 0 || InUserList(key);
}

bool LooksLikeGame(const std::wstring& exe, const std::wstring& path) {
  const std::wstring name = Lower(exe);
  if (IsGameName(name)) return true;
  for (const wchar_t* notGame : kNotGameExes) {
    if (name == notGame) return false;
  }
  if (NameLooksLikeGame(name)) return true;
  if (path.empty()) return false;

  const std::wstring lower = Lower(path);
  for (const wchar_t* folder : kGameFolders) {
    if (lower.find(folder) != std::wstring::npos) return true;
  }
  return FolderHasGameFiles(FolderOf(lower));
}

std::vector<RunningGame> Scan() {
  std::vector<RunningGame> found;
  UserGames();

  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return found;

  PROCESSENTRY32W pe{};
  pe.dwSize = sizeof(pe);
  const DWORD self = GetCurrentProcessId();

  if (Process32FirstW(snap, &pe)) {
    do {
      if (pe.th32ProcessID == 0 || pe.th32ProcessID == self) continue;
      const std::wstring exe = Lower(pe.szExeFile);
      if (exe.size() < 5 || exe.compare(exe.size() - 4, 4, L".exe") != 0) continue;

      // A known name needs no image path, and skipping the OpenProcess keeps
      // the walk short. Unknown names get the full check below.
      const std::wstring path = IsGameName(exe) ? std::wstring() : ProcessPath(pe.th32ProcessID);
      if (LooksLikeGame(exe, path)) found.push_back({exe, path});
    } while (Process32NextW(snap, &pe));
  }
  CloseHandle(snap);
  return found;
}

std::vector<std::wstring> PickExecutables(HWND owner) {
  std::vector<std::wstring> picked;

  // Multi-select returns "folder\0name1\0name2\0\0". A single file comes back
  // as one full path, so the buffer has to be generous either way.
  std::vector<wchar_t> buf(8192, L'\0');
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = owner;
  ofn.lpstrFilter = L"Programs (*.exe)\0*.exe\0All files (*.*)\0*.*\0\0";
  ofn.lpstrFile = buf.data();
  ofn.nMaxFile = static_cast<DWORD>(buf.size());
  ofn.lpstrTitle = L"Add a game executable";
  ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT;
  if (!GetOpenFileNameW(&ofn)) return picked;

  const std::wstring first = buf.data();
  const wchar_t* p = buf.data() + first.size() + 1;
  if (*p == L'\0') {
    picked.push_back(Lower(ExeName(first)));
    return picked;
  }
  while (*p) {
    const std::wstring name = p;
    const std::wstring key = Lower(name);
    if (std::find(picked.begin(), picked.end(), key) == picked.end()) picked.push_back(key);
    p += name.size() + 1;
  }
  return picked;
}

}  // namespace gameguard
