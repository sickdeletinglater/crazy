// Autostart.h - HKCU Run entry for "launch on startup".
#pragma once

#include "core/Common.h"

// True when the Crazy value exists under HKCU\...\CurrentVersion\Run.
bool AutostartEnabled();

// Writes (or removes) the Run value for the current exe. `startHidden` adds
// --hidden so the app opens straight into the tray at sign-in.
bool ApplyAutostart(bool enabled, bool startHidden);
