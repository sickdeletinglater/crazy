#include "core/MemoryCleaner.h"

#include <psapi.h>
#include <tlhelp32.h>

#include <chrono>
#include <vector>

#pragma comment(lib, "psapi.lib")

namespace {

using NtSetSystemInformationFn = LONG(WINAPI*)(ULONG, PVOID, ULONG);

// Stable, long-standing system information classes.
constexpr ULONG kSystemMemoryListInformation = 80;
constexpr ULONG kMemoryFlushModifiedList = 3;
constexpr ULONG kMemoryPurgeStandbyList = 4;

NtSetSystemInformationFn NtSet() {
  static NtSetSystemInformationFn fn = []() -> NtSetSystemInformationFn {
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) ntdll = LoadLibraryW(L"ntdll.dll");
    return ntdll ? reinterpret_cast<NtSetSystemInformationFn>(
                       reinterpret_cast<void*>(GetProcAddress(ntdll, "NtSetSystemInformation")))
                 : nullptr;
  }();
  return fn;
}

// One token for all three privileges: opening it is the slow part.
void EnablePrivileges() {
  HANDLE token = nullptr;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) return;

  static const wchar_t* const kPrivileges[] = {
      L"SeDebugPrivilege",
      L"SeProfileSingleProcessPrivilege",
      L"SeIncreaseQuotaPrivilege",
  };
  for (const wchar_t* name : kPrivileges) {
    LUID luid{};
    if (!LookupPrivilegeValueW(nullptr, name, &luid)) continue;
    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Luid = luid;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    AdjustTokenPrivileges(token, FALSE, &tp, sizeof(tp), nullptr, nullptr);
  }
  CloseHandle(token);
}

}  // namespace

bool RunningElevated() {
  HANDLE token = nullptr;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
  TOKEN_ELEVATION elev{};
  DWORD len = sizeof(elev);
  const bool ok = GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &len) != 0 &&
                  elev.TokenIsElevated != 0;
  CloseHandle(token);
  return ok;
}

MemStats SampleMemory() {
  MemStats s;
  MEMORYSTATUSEX ms{};
  ms.dwLength = sizeof(ms);
  if (GlobalMemoryStatusEx(&ms)) {
    s.total = ms.ullTotalPhys;
    s.avail = ms.ullAvailPhys;
    s.used = ms.ullTotalPhys - ms.ullAvailPhys;
    s.percent = ms.dwMemoryLoad;
  }
  PERFORMANCE_INFORMATION pi{};
  pi.cb = sizeof(pi);
  if (GetPerformanceInfo(&pi, sizeof(pi))) s.processes = pi.ProcessCount;
  return s;
}

CleanResult CleanMemory(bool trimWorkingSets, bool purgeStandby) {
  using clock = std::chrono::steady_clock;
  const auto t0 = clock::now();

  CleanResult rep;
  rep.before = SampleMemory();
  rep.elevated = RunningElevated();
  if (rep.elevated) EnablePrivileges();

  // ---- 1. Empty the working set of every process we may touch -------------
  if (trimWorkingSets) {
    std::vector<DWORD> pids;
    pids.reserve(320);
    if (HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        snap != INVALID_HANDLE_VALUE) {
      PROCESSENTRY32W pe{};
      pe.dwSize = sizeof(pe);
      if (Process32FirstW(snap, &pe)) {
        do {
          pids.push_back(pe.th32ProcessID);
        } while (Process32NextW(snap, &pe));
      }
      CloseHandle(snap);
    }
    const DWORD self = GetCurrentProcessId();
    for (const DWORD pid : pids) {
      if (pid == 0 || pid == 4 || pid == self) continue;
      HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_SET_QUOTA, FALSE, pid);
      if (!h) {
        ++rep.skipped;
        continue;
      }
      if (K32EmptyWorkingSet(h))
        ++rep.trimmed;
      else
        ++rep.skipped;
      CloseHandle(h);
    }
    // Our own set goes last, so the "after" numbers already include it.
    K32EmptyWorkingSet(GetCurrentProcess());
  }

  // ---- 2. Flush modified pages, then purge the standby list ---------------
  if (purgeStandby) {
    if (auto fn = NtSet()) {
      ULONG cmd = kMemoryFlushModifiedList;
      fn(kSystemMemoryListInformation, &cmd, sizeof(cmd));
      cmd = kMemoryPurgeStandbyList;
      rep.standbyStatus = fn(kSystemMemoryListInformation, &cmd, sizeof(cmd));
      rep.standbyPurged = rep.standbyStatus == 0;
    } else {
      rep.standbyStatus = -1;
    }
  }

  // Let the memory manager settle before the "after" snapshot.
  Sleep(140);

  rep.after = SampleMemory();
  if (rep.before.used > rep.after.used) rep.freed = rep.before.used - rep.after.used;
  rep.seconds = std::chrono::duration<double>(clock::now() - t0).count();

  CLog::Write(L"clean: freed=%s trimmed=%u skipped=%u standby=%d status=0x%08lX %.2fs",
              FormatBytes(rep.freed).c_str(), rep.trimmed, rep.skipped, rep.standbyPurged ? 1 : 0,
              static_cast<unsigned long>(rep.standbyStatus), rep.seconds);
  return rep;
}
