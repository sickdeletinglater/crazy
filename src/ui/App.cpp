#include "ui/App.h"

#include "core/Autostart.h"
#include "core/GameGuard.h"
#include "core/Settings.h"

#include <dwmapi.h>
#include <psapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")

namespace ui {
namespace {

constexpr int kIconId = 101;
constexpr UINT kPollTimer = 1;
constexpr UINT kAnimTimer = 2;

int IntervalMs(const Settings& s) { return std::max(1, s.autoIntervalMinutes) * 60000; }

}  // namespace

App::App(HINSTANCE inst) : inst_(inst) {}

App::~App() {
  if (worker_.joinable()) worker_.detach();
  tray_.Remove();
}

bool App::Create(bool startHidden) {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
  wc.lpfnWndProc = &App::WndProc;
  wc.hInstance = inst_;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = static_cast<HICON>(
      LoadImageW(inst_, MAKEINTRESOURCEW(kIconId), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
  wc.hIconSm = static_cast<HICON>(
      LoadImageW(inst_, MAKEINTRESOURCEW(kIconId), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
  wc.lpszClassName = kWindowClass;
  if (!RegisterClassExW(&wc)) return false;

  cfg::Load();
  if (GetFileAttributesW(cfg::FilePath().c_str()) == INVALID_FILE_ATTRIBUTES) cfg::Save();
  gameguard::UserGames();  // picks up games.txt before the first poll
  stats_ = SampleMemory();
  elevated_ = RunningElevated();

  const UINT sysDpi = GetDpiForSystem();
  RECT work{};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  const int w = MulDiv(static_cast<int>(kWindowW), static_cast<int>(sysDpi), 96);
  const int h = MulDiv(static_cast<int>(kWindowH), static_cast<int>(sysDpi), 96);
  const int x = work.left + ((work.right - work.left) - w) / 2;
  const int y = work.top + ((work.bottom - work.top) - h) / 2;

  hwnd_ = CreateWindowExW(WS_EX_APPWINDOW, kWindowClass, L"crazy",
                          WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX, x, y, w, h, nullptr,
                          nullptr, inst_, this);
  if (!hwnd_) return false;

  const BOOL dark = TRUE;
  DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));  // immersive dark
  const int corner = 2;                                    // DWMWCP_ROUND
  DwmSetWindowAttribute(hwnd_, 33, &corner, sizeof(corner));
  const COLORREF noBorder = 0xFFFFFFFE;  // DWMWA_COLOR_NONE
  DwmSetWindowAttribute(hwnd_, 34, &noBorder, sizeof(noBorder));

  dpi_ = static_cast<float>(GetDpiForWindow(hwnd_)) / 96.f;

  tray_.Add(hwnd_, inst_, kTrayMessage);
  UpdateTrayTip();
  lastCleanTick_ = GetTickCount64();
  ResetSchedule();

  if (cfg::Get().launchOnStartup) ApplyAutostart(true, cfg::Get().startHidden);

  if (!startHidden) {
    ShowMain();
  } else {
    SetPollTimer();
  }
  CLog::Write(L"app: created (hidden=%d elevated=%d)", startHidden ? 1 : 0, elevated_ ? 1 : 0);
  return true;
}

int App::Run() {
  MSG msg{};
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return static_cast<int>(msg.wParam);
}

LRESULT CALLBACK App::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  App* self = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
    self = static_cast<App*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    self->hwnd_ = hwnd;
  }
  if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
  return self->Handle(msg, wp, lp);
}

LRESULT App::Handle(UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_NCCALCSIZE:
      if (wp) return 0;  // client area covers the whole frame
      break;

    case WM_PAINT: {
      PAINTSTRUCT ps{};
      BeginPaint(hwnd_, &ps);
      Paint();
      EndPaint(hwnd_, &ps);
      return 0;
    }

    case WM_ERASEBKGND:
      return 1;

    case WM_SIZE:
      if (wp == SIZE_MINIMIZED) {
        HideToTray();
      } else if (gfxReady_) {
        gfx_.Resize(LOWORD(lp), HIWORD(lp));
        Invalidate();
      }
      return 0;

    case WM_TIMER:
      if (wp == kPollTimer) OnPoll();
      else if (wp == kAnimTimer) OnAnim();
      return 0;

    case WM_DPICHANGED: {
      dpi_ = static_cast<float>(HIWORD(wp)) / 96.f;
      gfx_.OnDpiChanged(HIWORD(wp));
      auto* rec = reinterpret_cast<RECT*>(lp);
      SetWindowPos(hwnd_, nullptr, rec->left, rec->top, rec->right - rec->left,
                   rec->bottom - rec->top, SWP_NOZORDER | SWP_NOACTIVATE);
      Invalidate();
      return 0;
    }

    case WM_GETMINMAXINFO: {
      auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
      mmi->ptMinTrackSize.x = static_cast<LONG>(kWindowW * dpi_);
      mmi->ptMinTrackSize.y = static_cast<LONG>(kWindowH * dpi_);
      return 0;
    }

    case WM_NCHITTEST: {
      POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      ScreenToClient(hwnd_, &p);
      const float x = p.x / dpi_;
      const float y = p.y / dpi_;
      RECT rc{};
      GetClientRect(hwnd_, &rc);
      const float w = rc.right / dpi_;
      const float h = rc.bottom / dpi_;
      const float edge = 6.f;
      const bool left = x < edge, right = x > w - edge;
      const bool top = y < edge, bottom = y > h - edge;
      if (top && left) return HTTOPLEFT;
      if (top && right) return HTTOPRIGHT;
      if (bottom && left) return HTBOTTOMLEFT;
      if (bottom && right) return HTBOTTOMRIGHT;
      if (left) return HTLEFT;
      if (right) return HTRIGHT;
      if (top) return HTTOP;
      if (bottom) return HTBOTTOM;
      if (y < theme::topH && !minBtn_.Contains(x, y) && !closeBtn_.Contains(x, y))
        return HTCAPTION;
      return HTCLIENT;
    }

    case WM_MOUSEMOVE: {
      const float x = GET_X_LPARAM(lp) / dpi_;
      const float y = GET_Y_LPARAM(lp) / dpi_;
      if (!tracking_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
        TrackMouseEvent(&tme);
        tracking_ = true;
      }
      const uint64_t id = HitAt(x, y);
      if (id != hover_) {
        hover_ = id;
        Invalidate();
      }
      if (pressed_) {
        if (const Hit* h = FindHit(pressed_); h && h->drag) h->drag(x, y);
      }
      return 0;
    }

    case WM_MOUSELEAVE:
      tracking_ = false;
      hover_ = 0;
      Invalidate();
      return 0;

    case WM_LBUTTONDOWN: {
      SetCapture(hwnd_);
      const float x = GET_X_LPARAM(lp) / dpi_;
      const float y = GET_Y_LPARAM(lp) / dpi_;
      const uint64_t id = HitAt(x, y);
      pressed_ = id;
      if (const Hit* h = FindHit(id); h && h->drag) h->drag(x, y);
      if (id == kCleanId) {
        pressTarget_ = 1.f;
        StartAnim();
      }
      Invalidate();
      return 0;
    }

    case WM_LBUTTONUP: {
      ReleaseCapture();
      const float x = GET_X_LPARAM(lp) / dpi_;
      const float y = GET_Y_LPARAM(lp) / dpi_;
      const uint64_t id = HitAt(x, y);
      const uint64_t pressed = pressed_;
      pressed_ = 0;
      pressTarget_ = 0.f;
      if (pressed && pressed == id) {
        if (const Hit* h = FindHit(pressed); h && h->click) h->click();
      }
      if (!IsWindow(hwnd_)) return 0;
      if (sliderDirty_) {
        cfg::Save();
        sliderDirty_ = false;
      }
      StartAnim();
      Invalidate();
      return 0;
    }

    case WM_LBUTTONDBLCLK:
      return 0;

    case WM_SETCURSOR:
      if (LOWORD(lp) == HTCLIENT) {
        POINT p{};
        GetCursorPos(&p);
        ScreenToClient(hwnd_, &p);
        const Hit* h = FindHit(HitAt(p.x / dpi_, p.y / dpi_));
        if (h && h->cursor == Cursor::Hand) {
          SetCursor(LoadCursorW(nullptr, IDC_HAND));
          return TRUE;
        }
        if (h && h->cursor == Cursor::SizeWE) {
          SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
          return TRUE;
        }
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        return TRUE;
      }
      break;

    case WM_CLOSE:
      HideToTray();
      return 0;

    case WM_DESTROY:
      KillTimer(hwnd_, kPollTimer);
      KillTimer(hwnd_, kAnimTimer);
      tray_.Remove();
      PostQuitMessage(0);
      return 0;

    case kTrayMessage: {
      const UINT ev = LOWORD(lp);
      if (ev == WM_LBUTTONUP || ev == WM_LBUTTONDBLCLK || ev == NIN_BALLOONUSERCLICK)
        ShowMain();
      else if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU)
        ShowTrayMenu();
      return 0;
    }

    case kCleanDone:
      FinishClean();
      return 0;

    case kShowWindow:
      ShowMain();
      return 0;

    default:
      break;
  }
  return DefWindowProcW(hwnd_, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// Setting changes
// ---------------------------------------------------------------------------
void App::SetLaunchOnStartup(bool on) {
  Settings& s = cfg::Get();
  s.launchOnStartup = on;
  ApplyAutostart(on, s.startHidden);
  cfg::Save();
  Invalidate();
}

void App::SetStartHidden(bool on) {
  Settings& s = cfg::Get();
  s.startHidden = on;
  if (s.launchOnStartup) ApplyAutostart(true, on);
  cfg::Save();
  Invalidate();
}

void App::ToggleInterval() {
  Settings& s = cfg::Get();
  s.autoIntervalEnabled = !s.autoIntervalEnabled;
  ResetSchedule();
  cfg::Save();
  Invalidate();
}

void App::ToggleThreshold() {
  Settings& s = cfg::Get();
  s.autoThresholdEnabled = !s.autoThresholdEnabled;
  cfg::Save();
  Invalidate();
}

void App::AddGameFiles() {
  const auto picked = gameguard::PickExecutables(hwnd_);
  if (picked.empty()) return;
  gameguard::AddUserGames(picked);
  CLog::Write(L"games: added %zu executable(s)", picked.size());
  Invalidate();
}

// ---------------------------------------------------------------------------
// Polling and cleaning
// ---------------------------------------------------------------------------
void App::SetPollTimer() { SetTimer(hwnd_, kPollTimer, visible_ ? 1000u : 5000u, nullptr); }

void App::OnPoll() {
  stats_ = SampleMemory();
  Settings& s = cfg::Get();
  const uint64_t now = GetTickCount64();

  // Watch for games only when a rule can act on them, and at most every two
  // seconds: a snapshot walk is cheap, but doing it on every tick of the one
  // second timer buys nothing.
  if (s.gameGuard || s.cleanAfterGame) {
    const uint64_t every = visible_ ? 2000ull : 5000ull;
    if (now - lastScanTick_ >= every) {
      lastScanTick_ = now;
      const bool wasRunning = gameRunning_;
      running_ = gameguard::Scan();
      gameRunning_ = !running_.empty();

      if (s.gameGuard && gameRunning_ && !wasRunning)
        CLog::Write(L"games: %s is open, holding auto-clean", running_.front().exe.c_str());
      if (s.cleanAfterGame && wasRunning && !gameRunning_ && !cleaning_) {
        CLog::Write(L"games: last game closed, cleaning");
        StartClean(true);
      }
    }
  } else {
    gameRunning_ = false;
  }

  if (!cleaning_ && !s.autoPaused) {
    const uint64_t cooldown =
        static_cast<uint64_t>(std::max(1, s.cooldownMinutes)) * 60000ull;
    const bool cooled = now - lastCleanTick_ >= cooldown;
    if (s.gameGuard && gameRunning_) {
      // Hold the interval rule while a game is open: the countdown starts again
      // once the game closes, so a clean never lands mid-session.
      if (s.autoIntervalEnabled) nextAutoTick_ = now + IntervalMs(s);
    } else if (s.autoThresholdEnabled &&
               stats_.percent >= static_cast<uint32_t>(s.autoThresholdPercent) && cooled) {
      StartClean(true);
    } else if (s.autoIntervalEnabled && nextAutoTick_ && now >= nextAutoTick_) {
      ResetSchedule();
      StartClean(true);
    }
  }

  UpdateTrayTip();
  if (stats_.percent != paintedPercent_) Invalidate();
}

void App::StartClean(bool automatic) {
  if (cleaning_) return;
  cleaning_ = true;
  stats_ = SampleMemory();
  CLog::Write(L"clean: started (%s)", automatic ? L"auto" : L"manual");
  if (!animOn_) StartAnim();
  Invalidate();

  if (worker_.joinable()) worker_.detach();
  worker_ = std::thread([this] {
    CleanResult r = CleanMemory(true, true);
    {
      std::lock_guard<std::mutex> lock(resultMu_);
      last_ = r;
      resultReady_.store(true);
    }
    if (hwnd_) PostMessageW(hwnd_, kCleanDone, 0, 0);
  });
}

void App::FinishClean() {
  {
    std::lock_guard<std::mutex> lock(resultMu_);
    if (!resultReady_.exchange(false)) return;
  }
  cleaning_ = false;
  hasLast_ = true;
  stats_ = last_.after;
  lastCleanTick_ = GetTickCount64();
  ResetSchedule();
  UpdateTrayTip();

  const std::wstring body =
      last_.freed ? Wfmt(L"Freed %s - %u processes trimmed", FormatBytes(last_.freed).c_str(),
                         last_.trimmed)
                  : Wfmt(L"%u processes trimmed", last_.trimmed);
  if (!visible_)
    tray_.Balloon(L"Memory cleaned", body);
  else
    Invalidate();
}

void App::ResetSchedule() {
  Settings& s = cfg::Get();
  nextAutoTick_ =
      s.autoIntervalEnabled ? GetTickCount64() + static_cast<uint64_t>(IntervalMs(s)) : 0;
}

void App::StartAnim() {
  if (!animOn_) {
    SetTimer(hwnd_, kAnimTimer, 16, nullptr);
    animOn_ = true;
  }
}

void App::OnAnim() {
  press_ += (pressTarget_ - press_) * 0.35f;
  if (std::fabs(pressTarget_ - press_) < 0.01f) press_ = pressTarget_;
  if (cleaning_) spin_ = std::fmod(spin_ + 0.03f, 1.f);

  const bool busy = std::fabs(pressTarget_ - press_) > 0.005f || cleaning_;
  if (!busy) {
    KillTimer(hwnd_, kAnimTimer);
    animOn_ = false;
  }
  Invalidate();
}

// ---------------------------------------------------------------------------
// Window visibility
// ---------------------------------------------------------------------------
void App::Invalidate() {
  if (hwnd_ && visible_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::ShowMain() {
  if (!hwnd_) return;
  if (!gfxReady_) {
    if (!gfx_.Init(hwnd_)) {
      MessageBoxW(hwnd_, L"Direct2D could not start on this system.", L"crazy",
                  MB_ICONERROR);
      return;
    }
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    gfx_.Resize(rc.right, rc.bottom);
    gfxReady_ = true;
    dpi_ = gfx_.DpiScale();
  }
  visible_ = true;
  ShowWindow(hwnd_, SW_SHOW);
  SetForegroundWindow(hwnd_);
  SetPollTimer();
  OnPoll();
  UpdateTrayTip();
  Invalidate();
}

void App::HideToTray() {
  if (!visible_) return;
  visible_ = false;
  ShowWindow(hwnd_, SW_HIDE);
  gfx_.Shutdown();
  gfxReady_ = false;
  hover_ = 0;
  pressed_ = 0;
  SetPollTimer();
  UpdateTrayTip();
  K32EmptyWorkingSet(GetCurrentProcess());
  CLog::Write(L"app: hidden to tray");
}

void App::Quit() {
  if (hwnd_) DestroyWindow(hwnd_);
}

// `runas` starts the new copy while this one is still alive, so main.cpp waits
// for the single-instance mutex instead of giving up.
void App::RestartElevated() {
  wchar_t path[MAX_PATH * 2]{};
  GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));

  SHELLEXECUTEINFOW sei{};
  sei.cbSize = sizeof(sei);
  sei.lpVerb = L"runas";
  sei.lpFile = path;
  sei.lpParameters = visible_ ? nullptr : L"--hidden";
  sei.nShow = SW_SHOWNORMAL;
  sei.fMask = SEE_MASK_NOCLOSEPROCESS;

  if (!ShellExecuteExW(&sei)) {
    CLog::Write(L"app: elevation refused (%lu)", GetLastError());
    return;
  }
  if (sei.hProcess) CloseHandle(sei.hProcess);
  CLog::Write(L"app: restarting as administrator");
  Quit();
}

// ---------------------------------------------------------------------------
// Tray
// ---------------------------------------------------------------------------
void App::UpdateTrayTip() {
  if (!tray_.Added()) return;
  const uint64_t now = GetTickCount64();
  if (lastTipTick_ && now - lastTipTick_ < 4500) return;
  lastTipTick_ = now;

  std::wstring tip = Wfmt(L"crazy - %u%% RAM used", stats_.percent);
  if (gameRunning_) tip += L" - game open";
  tray_.SetTip(tip);
}

void App::ShowTrayMenu() {
  Settings& s = cfg::Get();
  switch (tray_.Menu(s.autoPaused, elevated_)) {
    case TrayCommand::Open:
      ShowMain();
      break;
    case TrayCommand::Clean:
      StartClean(false);
      break;
    case TrayCommand::TogglePause:
      s.autoPaused = !s.autoPaused;
      cfg::Save();
      UpdateTrayTip();
      Invalidate();
      break;
    case TrayCommand::RestartAdmin:
      RestartElevated();
      break;
    case TrayCommand::Quit:
      Quit();
      break;
    case TrayCommand::None:
      break;
  }
}

// ---------------------------------------------------------------------------
uint64_t App::HitAt(float x, float y) const {
  for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
    if (!it->click && !it->drag) continue;
    if (it->rect.Contains(x, y)) return it->id;
  }
  return 0;
}

const Hit* App::FindHit(uint64_t id) const {
  if (!id) return nullptr;
  for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
    if (it->id == id && (it->click || it->drag)) return &*it;
  }
  return nullptr;
}

}  // namespace ui
