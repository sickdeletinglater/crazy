// Tray.h - notification-area icon, tooltip, balloon and context menu.
#pragma once

#include "core/Common.h"

namespace ui {

enum class TrayCommand {
  None = 0,
  Open,
  Clean,
  TogglePause,
  RestartAdmin,
  Quit,
};

class Tray {
 public:
  Tray() = default;
  ~Tray();
  Tray(const Tray&) = delete;
  Tray& operator=(const Tray&) = delete;

  bool Add(HWND hwnd, HINSTANCE inst, UINT callbackMessage);
  void Remove();
  void SetTip(const std::wstring& text);
  void Balloon(const std::wstring& title, const std::wstring& body);

  // Shows the context menu at the cursor. "Restart as administrator" is hidden
  // when the app already runs elevated, because it would change nothing.
  TrayCommand Menu(bool paused, bool elevated);

  bool Added() const { return added_; }

 private:
  HWND hwnd_ = nullptr;
  bool added_ = false;
};

}  // namespace ui
