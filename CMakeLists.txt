# PS4 Stuffentials - host (Windows) development build.
# The PS4 build is driven by Makefile.ps4 (cross toolchain, see docs/BUILDING.md).
# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.20)
project(Stuffentials LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(APP_SOURCES
  app/main.cpp
  app/app.cpp
  app/app_screens.cpp
  # core
  app/core/util.cpp
  app/core/json.cpp
  app/core/sha256.cpp
  app/core/version.cpp
  app/core/log.cpp
  app/core/settings.cpp
  app/core/http.cpp
  # gfx
  app/gfx/canvas.cpp
  app/gfx/font.cpp
  app/gfx/icons.cpp
  app/gfx/image.cpp
  # ui
  app/ui/ui.cpp
  app/ui/keyboard.cpp
  # modules
  app/modules/media.cpp
  app/modules/browser.cpp
  app/modules/files.cpp
  app/modules/downloads.cpp
  app/modules/updates.cpp
  # platform
  app/platform/platform_sdl.cpp
)

if(WIN32)
  list(APPEND APP_SOURCES app/platform/platform_http_winhttp.cpp)
else()
  list(APPEND APP_SOURCES app/platform/platform_http_ps4.cpp)
endif()

add_executable(stuffentials ${APP_SOURCES})

target_include_directories(stuffentials PRIVATE
  app
  third_party
  third_party/stb
  third_party/miniaudio)

if(WIN32)
  # SDL2 mingw development kit. Override with -DSDL2_DIR=<path> when needed.
  set(SDL2_DIR "" CACHE PATH "SDL2 development kit root (with include/ and lib/)")
  if(NOT SDL2_DIR)
    foreach(cand
        "$ENV{STF_SDL2_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/SDL2")
      if(cand AND EXISTS "${cand}/include/SDL.h")
        set(SDL2_DIR "${cand}")
        break()
      endif()
    endforeach()
  endif()
  if(NOT SDL2_DIR)
    message(FATAL_ERROR "Set -DSDL2_DIR=<SDL2 dev kit root> (needs include/SDL.h)")
  endif()
  message(STATUS "Using SDL2 from ${SDL2_DIR}")

  if(EXISTS "${SDL2_DIR}/lib/x64")
    set(SDL2_LIBDIR "${SDL2_DIR}/lib/x64")
  elseif(EXISTS "${SDL2_DIR}/lib/x86_64-w64-mingw32")
    set(SDL2_LIBDIR "${SDL2_DIR}/lib/x86_64-w64-mingw32")
  else()
    set(SDL2_LIBDIR "${SDL2_DIR}/lib")
  endif()

  target_include_directories(stuffentials PRIVATE
    "${SDL2_DIR}/include/SDL2"
    "${SDL2_DIR}/include")
  target_link_directories(stuffentials PRIVATE "${SDL2_LIBDIR}")
  target_link_libraries(stuffentials PRIVATE SDL2 winhttp iphlpapi ws2_32)
  target_compile_options(stuffentials PRIVATE -Wall -Wextra -Wno-unused-parameter)
  if(MINGW)
    target_link_options(stuffentials PRIVATE -mconsole)
  endif()

  # Run-time assets next to the executable.
  add_custom_command(TARGET stuffentials POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:stuffentials>/assets)
endif()
