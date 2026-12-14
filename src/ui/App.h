// App.h - the main window: messages, timers, auto-clean rules and painting.
#pragma once

#include "core/GameGuard.h"
#include "core/MemoryCleaner.h"
#include "ui/Clay.h"
#include "ui/Renderer.h"
#include "ui/Tray.h"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ui {

inline constexpr wchar_t kWindowClass[] = L"CrazyClayWindow";
inline constexpr UINT kTrayMessage = WM_APP + 1;
inline constexpr UINT kCleanDone = WM_APP + 2;
inline constexpr UINT kShowWindow = WM_APP + 3;

// Logical window size in device-independent pixels.
inline constexpr float kWindowW = 680.f;
inline constexpr float kWindowH = 660.f;

class App {
 public:
  explicit App(HINSTANCE inst);
  ~App();
  App(const App&) = delete;
  App& operator=(const App&) = delete;

  bool Create(bool startHidden);
  int Run();

 private:
  // Control ids. The paint pass records them, the mouse handlers replay them.
  static constexpr uint64_t kCleanId = 1;
  static constexpr uint64_t kStartupId = 2;
  static constexpr uint64_t kHiddenId = 3;
  static constexpr uint64_t kIntervalId = 4;
  static constexpr uint64_t kIntervalSliderId = 5;
  static constexpr uint64_t kThresholdId = 6;
  static constexpr uint64_t kThresholdSliderId = 7;
  static constexpr uint64_t kGameGuardId = 8;
  static constexpr uint64_t kCleanAfterGameId = 9;
  static constexpr uint64_t kAddGameId = 10;
  static constexpr uint64_t kRemoveGameId = 40;  // 40 + row; four rows at most
  static constexpr uint64_t kMinId = 20;
  static constexpr uint64_t kCloseId = 21;

  static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
  LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp);

  // Painting lives in AppPaint.cpp.
  void Paint();
  void PaintTitle(Ctx& c, float w);
  void PaintHero(Ctx& c, float w, float y, float h);
  void PaintSettings(Ctx& c, float w, float top);
  void PaintGames(Ctx& c, float w, float top);
  void ToggleRow(Ctx& c, float x, float y, float w, uint64_t id, std::wstring_view label,
                 bool on, std::function<void()> action);

  // Setting changes that touch more than the settings struct.
  void SetLaunchOnStartup(bool on);
  void SetStartHidden(bool on);
  void ToggleInterval();
  void ToggleThreshold();
  void AddGameFiles();

  void Invalidate();
  void OnPoll();
  void StartClean(bool automatic);
  void FinishClean();
  void ShowMain();
  void HideToTray();
  void Quit();
  void RestartElevated();

  void UpdateTrayTip();
  void ShowTrayMenu();

  void ResetSchedule();
  void SetPollTimer();
  void StartAnim();
  void OnAnim();

  uint64_t HitAt(float x, float y) const;
  const Hit* FindHit(uint64_t id) const;

  HINSTANCE inst_ = nullptr;
  HWND hwnd_ = nullptr;
  Renderer gfx_;
  Tray tray_;
  bool gfxReady_ = false;
  bool visible_ = false;
  bool elevated_ = false;
  bool tracking_ = false;
  float dpi_ = 1.f;

  MemStats stats_{};
  CleanResult last_{};
  bool hasLast_ = false;
  bool cleaning_ = false;
  std::thread worker_;
  std::mutex resultMu_;
  std::atomic<bool> resultReady_{false};
  uint64_t lastCleanTick_ = 0;
  uint64_t nextAutoTick_ = 0;
  uint64_t lastTipTick_ = 0;

  // Games seen on the last poll. Used to hold auto-clean, and to notice when
  // the last one closes.
  std::vector<RunningGame> running_;
  bool gameRunning_ = false;
  uint64_t lastScanTick_ = 0;

  std::vector<Hit> hits_;
  uint64_t hover_ = 0;
  uint64_t pressed_ = 0;
  Rect minBtn_;
  Rect closeBtn_;
  float press_ = 0.f;
  float pressTarget_ = 0.f;
  float spin_ = 0.f;
  bool animOn_ = false;
  bool sliderDirty_ = false;
  uint32_t paintedPercent_ = 999;
};

}  // namespace ui
