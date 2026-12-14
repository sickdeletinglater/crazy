// GameGuard.h - keeps automatic cleaning out of the way while a game runs.
//
// Two sources feed the guard:
//   * a built-in table of game executables (GameTitles.inc)
//   * the folders the stores install into (Steam, Epic, GOG, Battle.net, ...)
// Anything else the user adds by hand is stored in %APPDATA%\Crazy\games.txt.
#pragma once

#include "core/Common.h"

#include <vector>

struct RunningGame {
  std::wstring exe;     // lower case file name, e.g. "cs2.exe"
  std::wstring folder;  // full image path, empty when we are not allowed to read it
};

namespace gameguard {

// User additions, in the order they were added. Names are lower case.
const std::vector<std::wstring>& UserGames();

// Adds names (lower case, duplicates dropped) and writes games.txt.
void AddUserGames(const std::vector<std::wstring>& names);
void RemoveUserGame(const std::wstring& name);

// True when the name is in the built-in table or in the user list.
bool IsGameName(const std::wstring& exe);

// True when the name is known or the exe runs from a known games folder.
bool LooksLikeGame(const std::wstring& exe, const std::wstring& path);

// Games running right now. A snapshot walk, so call it from the poll timer,
// not from a paint pass.
std::vector<RunningGame> Scan();

// File dialog for picking executables. Returns lower case file names; empty
// when the user cancels.
std::vector<std::wstring> PickExecutables(HWND owner);

}  // namespace gameguard
