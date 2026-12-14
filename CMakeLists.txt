cmake_minimum_required(VERSION 3.20)
project(crazy VERSION 1.0.0 LANGUAGES CXX RC)

# ---------------------------------------------------------------------------
# crazy - a low-footprint Windows memory optimizer.
#   Win32 shell, Direct2D + DirectComposition rendering, static CRT, no deps.
# ---------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT MSVC)
  message(FATAL_ERROR "crazy targets MSVC (Visual Studio 2022 or newer) with the Windows 10/11 SDK.")
endif()

# Static CRT: the shipped exe needs no VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_library(crazy_core STATIC
  src/core/Common.cpp
  src/core/MemoryCleaner.cpp
  src/core/Settings.cpp
  src/core/Autostart.cpp
  src/core/GameGuard.cpp
)
target_include_directories(crazy_core PUBLIC src)
target_compile_definitions(crazy_core PUBLIC
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
target_compile_options(crazy_core PRIVATE /W4 /permissive- /utf-8 /EHsc /MP /Zc:__cplusplus)
target_link_libraries(crazy_core PUBLIC shell32 ole32 advapi32 psapi comdlg32)

add_executable(crazy WIN32
  src/main.cpp
  src/ui/Renderer.cpp
  src/ui/Clay.cpp
  src/ui/Tray.cpp
  src/ui/App.cpp
  src/ui/AppPaint.cpp
  src/resource.rc
)
target_link_libraries(crazy PRIVATE
  crazy_core
  user32 gdi32 shell32 ole32 advapi32 psapi dwmapi comdlg32
  d2d1 d3d11 dxgi dwrite dcomp
)
target_compile_options(crazy PRIVATE /W4 /permissive- /utf-8 /EHsc /MP /Zc:__cplusplus)
target_compile_definitions(crazy PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

# The manifest is embedded from src/resource.rc; stop the linker emitting another.
target_link_options(crazy PRIVATE /MANIFEST:NO)

set_target_properties(crazy PROPERTIES OUTPUT_NAME "crazy")
