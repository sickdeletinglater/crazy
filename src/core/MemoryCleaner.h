// MemoryCleaner.h - physical memory sampling, working-set trim, standby purge.
#pragma once

#include "core/Common.h"

struct MemStats {
  uint64_t total = 0;
  uint64_t avail = 0;
  uint64_t used = 0;
  uint32_t percent = 0;    // GlobalMemoryStatusEx dwMemoryLoad
  uint32_t processes = 0;  // process count from GetPerformanceInfo
};

MemStats SampleMemory();
bool RunningElevated();

struct CleanResult {
  MemStats before;
  MemStats after;
  uint64_t freed = 0;
  uint32_t trimmed = 0;   // working sets emptied
  uint32_t skipped = 0;   // protected or access denied
  bool elevated = false;
  bool standbyPurged = false;
  long standbyStatus = 0;  // NTSTATUS of the purge call
  double seconds = 0.0;
};

// Blocking. Call from a worker thread; takes about a second.
CleanResult CleanMemory(bool trimWorkingSets, bool purgeStandby);
