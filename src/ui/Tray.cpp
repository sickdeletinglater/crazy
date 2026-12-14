#include "ui/Tray.h"

#include <shellapi.h>

#include <cstring>

namespace ui {
namespace {
constexpr int kIconId = 101;
constexpr UINT kIconUid = 1;
}  // namespace

Tray::~Tray() { Remove(); }

bool Tray::Add(HWND hwnd, HINSTANCE inst, UINT callbackMessage) {
  hwnd_ = hwnd;
  NOTIFYICONDATAW nid{};
  nid.cbSize = sizeof(nid);
  nid.hWnd = hwnd_;
  nid.uID = kIconUid;
  nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  nid.uCallbackMessage = callbackMessage;
  nid.hIcon = static_cast<HICON>(
      LoadImageW(inst, MAKEINTRESOURCEW(kIconId), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
  if (!nid.hIcon) nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
  wcscpy_s(nid.szTip, L"Crazy - memory optimizer");
  added_ = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
  return added_;
}

void Tray::Remove() {
  if (!added_ || !hwnd_) return;
  NOTIFYICONDATAW nid{};
  nid.cbSize = sizeof(nid);
  nid.hWnd = hwnd_;
  nid.uID = kIconUid;
  Shell_NotifyIconW(NIM_DELETE, &nid);
  added_ = false;
}

void Tray::SetTip(const std::wstring& text) {
  if (!added_ || !hwnd_) return;
  NOTIFYICONDATAW nid{};
  nid.cbSize = sizeof(nid);
  nid.hWnd = hwnd_;
  nid.uID = kIconUid;
  nid.uFlags = NIF_TIP;
  wcsncpy_s(nid.szTip, std::size(nid.szTip), text.c_str(), _TRUNCATE);
  Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void Tray::Balloon(const std::wstring& title, const std::wstring& body) {
  if (!added_ || !hwnd_) return;
  NOTIFYICONDATAW nid{};
  nid.cbSize = sizeof(nid);
  nid.hWnd = hwnd_;
  nid.uID = kIconUid;
  nid.uFlags = NIF_INFO;
  nid.dwInfoFlags = NIIF_INFO;
  nid.uTimeout = 5000;
  wcsncpy_s(nid.szInfoTitle, std::size(nid.szInfoTitle), title.c_str(), _TRUNCATE);
  wcsncpy_s(nid.szInfo, std::size(nid.szInfo), body.c_str(), _TRUNCATE);
  Shell_NotifyIconW(NIM_MODIFY, &nid);
}

TrayCommand Tray::Menu(bool paused, bool elevated) {
  if (!hwnd_) return TrayCommand::None;
  HMENU menu = CreatePopupMenu();
  const auto id = [](TrayCommand c) { return static_cast<UINT>(c); };

  AppendMenuW(menu, MF_STRING, id(TrayCommand::Open), L"Open Crazy");
  AppendMenuW(menu, MF_STRING, id(TrayCommand::Clean), L"Clean memory now");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING | (paused ? MF_CHECKED : MF_UNCHECKED), id(TrayCommand::TogglePause),
              L"Pause auto-clean");
  if (!elevated) {
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, id(TrayCommand::RestartAdmin), L"Restart as administrator");
  }
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING, id(TrayCommand::Quit), L"Quit");
  SetMenuDefaultItem(menu, id(TrayCommand::Open), FALSE);

  POINT pt{};
  GetCursorPos(&pt);
  SetForegroundWindow(hwnd_);
  const int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd_,
                                 nullptr);
  DestroyMenu(menu);
  PostMessageW(hwnd_, WM_NULL, 0, 0);
  return static_cast<TrayCommand>(cmd);
}

}  // namespace ui
