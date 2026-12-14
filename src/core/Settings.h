// Settings.h - persisted user settings (%APPDATA%\Crazy\settings.json).
#pragma once

#include "core/Common.h"

struct Settings {
  // Startup
  bool launchOnStartup = false;
  bool startHidden = false;

  // Auto-clean
  bool autoIntervalEnabled = false;
  int autoIntervalMinutes = 30;       // 5..720
  bool autoThresholdEnabled = false;
  int autoThresholdPercent = 85;      // 60..99
  int cooldownMinutes = 5;            // guard against cleaning loops
  bool autoPaused = false;            // tray "Pause auto-clean"

  // Games
  bool gameGuard = true;      // hold automatic cleaning while a game runs
  bool cleanAfterGame = true; // clean once the last game closes
};

namespace cfg {
Settings& Get();
void Load();
void Save();
std::wstring FilePath();

std::wstring DescribeInterval(const Settings& s);   // "30 minutes" / "2 hours"
std::wstring DescribeThreshold(const Settings& s);  // "85%"
}  // namespace cfg
