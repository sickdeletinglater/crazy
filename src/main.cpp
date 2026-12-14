#include "core/MemoryCleaner.h"
#include "ui/App.h"

#include <objbase.h>
#include <shellapi.h>

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
  const bool elevated = RunningElevated();
  HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\Crazy.MemoryOptimizer");
  if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
    if (HWND existing = FindWindowW(ui::kWindowClass, nullptr))
      PostMessageW(existing, ui::kShowWindow, 0, 0);
    // "Restart as administrator" starts this copy before the old one is gone.
    // Only an elevated launch waits for it; a second normal launch just exits.
    if (!elevated) {
      CloseHandle(mutex);
      return 0;
    }
    const DWORD wait = WaitForSingleObject(mutex, 5000);
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) {
      CloseHandle(mutex);
      return 0;
    }
  }

  const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  if (FAILED(hr))
    CLog::Write(L"main: CoInitializeEx failed 0x%08lX", static_cast<unsigned long>(hr));

  bool hidden = false;
  int argc = 0;
  if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
    for (int i = 1; i < argc; ++i) {
      if (lstrcmpiW(argv[i], L"--hidden") == 0) hidden = true;
    }
    LocalFree(argv);
  }

  ui::App app(inst);
  int code = 1;
  if (app.Create(hidden)) code = app.Run();

  CoUninitialize();
  if (mutex) {
    ReleaseMutex(mutex);
    CloseHandle(mutex);
  }
  return code;
}
