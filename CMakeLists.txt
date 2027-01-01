# Prism Storm
# Copyright (C) 2026 Daniel Radtke
# SPDX-License-Identifier: GPL-3.0-or-later
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

cmake_minimum_required(VERSION 3.5)
project(PrismStorm CXX)

set(CMAKE_CXX_STANDARD 14)   # code is plain C++11/14: builds with GCC 5.x and newer
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(SOURCES
  src/main.cpp
  src/game.cpp
  src/render.cpp
  src/font.cpp
  src/audio.cpp
  src/input.cpp
)

add_executable(prismstorm ${SOURCES})

if(EMSCRIPTEN)
  # Web build: emcmake cmake -B build-web && cmake --build build-web
  set(CMAKE_EXECUTABLE_SUFFIX ".html")
  target_compile_options(prismstorm PRIVATE -sUSE_SDL=2)
  target_link_options(prismstorm PRIVATE
    -sUSE_SDL=2
    -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=64MB
    -sENVIRONMENT=web
    --shell-file ${CMAKE_SOURCE_DIR}/web/shell.html
  )
  set_target_properties(prismstorm PROPERTIES OUTPUT_NAME "index")
else()
  # SDL2: prefer SDL's CMake package, fall back to pkg-config.
  # SDL >= 2.0.18 uses SDL_RenderGeometry; older SDL (e.g. 2.0.14 on embedded/Mali boards) uses the
  # built-in OpenGL ES 2 back end, which needs libGLESv2.
  option(PRISM_FORCE_GLES2 "Use the OpenGL ES 2 renderer even with SDL >= 2.0.18" OFF)
  option(PRISM_STATIC_SDL "Link SDL2 statically when a static SDL2 package is available" OFF)
  find_package(SDL2 CONFIG QUIET)
  if(TARGET SDL2::SDL2 OR TARGET SDL2::SDL2-static)
    if(TARGET SDL2::SDL2main)
      target_link_libraries(prismstorm PRIVATE SDL2::SDL2main)
    endif()
    if(PRISM_STATIC_SDL AND TARGET SDL2::SDL2-static)
      target_link_libraries(prismstorm PRIVATE SDL2::SDL2-static)
    elseif(TARGET SDL2::SDL2)
      target_link_libraries(prismstorm PRIVATE SDL2::SDL2)
    else()
      target_link_libraries(prismstorm PRIVATE SDL2::SDL2-static)
    endif()
  else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2 REQUIRED sdl2>=2.0.4)
    target_include_directories(prismstorm PRIVATE ${SDL2_INCLUDE_DIRS})
    target_compile_options(prismstorm PRIVATE ${SDL2_CFLAGS_OTHER})
    target_link_libraries(prismstorm PRIVATE ${SDL2_LDFLAGS})
  endif()
  # Start fullscreen by default (on by default when cross-compiling, e.g. for embedded boards)
  if(CMAKE_CROSSCOMPILING)
    set(_fs_default ON)
  else()
    set(_fs_default OFF)
  endif()
  option(PRISM_FULLSCREEN "Start fullscreen (run with --windowed to override)" ${_fs_default})
  if(PRISM_FULLSCREEN)
    target_compile_definitions(prismstorm PRIVATE PRISM_DEFAULT_FULLSCREEN=1)
  endif()
  if(PRISM_FORCE_GLES2 OR (SDL2_VERSION AND SDL2_VERSION VERSION_LESS 2.0.18))
    message(STATUS "Prism Storm: using the OpenGL ES 2 renderer (SDL ${SDL2_VERSION})")
    find_library(GLESV2_LIB NAMES GLESv2)
    if(NOT GLESV2_LIB)
      message(FATAL_ERROR "OpenGL ES 2 renderer selected but libGLESv2 was not found")
    endif()
    target_compile_definitions(prismstorm PRIVATE PRISM_GLES2=1)
    target_link_libraries(prismstorm PRIVATE ${GLESV2_LIB})
  endif()
  if(UNIX AND NOT APPLE)
    target_link_libraries(prismstorm PRIVATE m)
    if(NOT CMAKE_CROSSCOMPILING)
      # look for a bundled libSDL2 next to the executable first (used by the Linux release package)
      set_target_properties(prismstorm PROPERTIES BUILD_RPATH "\$ORIGIN" INSTALL_RPATH "\$ORIGIN")
    endif()
  endif()
  if(MSVC)
    target_compile_options(prismstorm PRIVATE /W3 /D_CRT_SECURE_NO_WARNINGS)
    set_target_properties(prismstorm PROPERTIES WIN32_EXECUTABLE ON)
  else()
    target_compile_options(prismstorm PRIVATE -Wall -Wextra -Wno-unused-parameter)
  endif()
endif()
