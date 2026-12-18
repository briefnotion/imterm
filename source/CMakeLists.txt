cmake_minimum_required(VERSION 3.18.0)
set(CMAKE_CXX_STANDARD 20)

set(OpenGL_GL_PREFERENCE GLVND)
set(CMAKE_POLICY_DEFAULT_CMP0072 NEW)

set(BUILD_RELEASE ON)

if(BUILD_RELEASE)
      set(CMAKE_BUILD_TYPE Release)
else()
      set(CMAKE_BUILD_TYPE Debug)
endif()

project(imterm)

if(WIN32)
  enable_language(RC)
  # The C runtime goes into imterm.exe (and GLFW), so that it runs on a PC that has no Visual C++ runtime installed.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
endif()

if(WIN32)
  # GLFW: one installed (vcpkg, say) if cmake finds it, else GLFW 3.4 is fetched and built with imterm.
  find_package(glfw3 QUIET)
  if(NOT glfw3_FOUND)
    include(FetchContent)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(glfw)
  endif()
else()
  find_package(glfw3 REQUIRED)
endif()
find_package(OpenGL REQUIRED)

if(NOT WIN32)
  find_library(PTHREAD_LIBRARIES NAMES pthread)
  find_library(UTIL_LIBRARIES NAMES util)       # forkpty
endif()

add_executable(imterm)

# Dear ImGui is a git submodule (../third_party/imgui, pinned).  To build against another copy:  cmake -DIMGUI_DIR=/path/to/imgui ...
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/imgui" CACHE PATH "Dear ImGui (1.92 or newer)")
if(NOT EXISTS "${IMGUI_DIR}/imgui.h")
  message(FATAL_ERROR "Dear ImGui not found in ${IMGUI_DIR}.  Run:  git submodule update --init --depth 1")
endif()

target_include_directories(imterm PRIVATE
  ${IMGUI_DIR}
  ${IMGUI_DIR}/backends
  ${CMAKE_CURRENT_SOURCE_DIR}/../imterm_remote       # imterm_wire.h: what an ImGui app and imterm say to each other
)

target_sources(imterm PRIVATE
  ${IMGUI_DIR}/imgui.cpp
  ${IMGUI_DIR}/imgui_draw.cpp
  ${IMGUI_DIR}/imgui_tables.cpp
  ${IMGUI_DIR}/imgui_widgets.cpp
  ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
  ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
  screen4.cpp
  screen4_helper.cpp
  terminal.cpp
  ../engine/src/vtparser.cpp
  ../engine/src/emulator.cpp
  ../engine/src/width.cpp
  widgets_terminal.cpp
  radial_menu.cpp
  radial_config.cpp
  radial_editor.cpp
  imgui_layer.cpp
  main.cpp
)

target_link_libraries(imterm PRIVATE
  glfw
  OpenGL::GL
  ${PTHREAD_LIBRARIES}
  ${UTIL_LIBRARIES}
  ${CMAKE_DL_LIBS}
)

if(WIN32)
  target_sources(imterm PRIVATE imterm.rc)       # the icon
  target_link_libraries(imterm PRIVATE shell32 user32 dwmapi)   # (CommandLineToArgvW, MessageBox, the dark title bar)
  target_compile_definitions(imterm PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
  # A window program, so that no console box opens behind it when it is started from Explorer.  (Its messages go to
  #  %LOCALAPPDATA%\imterm\imterm.log: see main.cpp.)  main() stays the entry point.
  set_target_properties(imterm PROPERTIES WIN32_EXECUTABLE ON)
  if(MSVC)
    target_link_options(imterm PRIVATE /ENTRY:mainCRTStartup)
  endif()
endif()

# A load generator to run inside the terminal (./imterm_stress --help).  It stands on its own: nothing of imterm's, no libraries.
#  (Unix only: it uses termios.)
if(NOT WIN32)
  add_executable(imterm_stress ../tools/imterm_stress.cpp)
endif()

# Warnings are errors, with the flags rasfled2 uses for GCC (this code is to move there).  Clang gets the same set, not rasfled2's
#  -Weverything, which would stop the build on style alone.
if(MSVC)
  # Visual C++ (Windows): /utf-8 for the source, and /W3; not yet warnings as errors.
  target_compile_options(imterm PRIVATE /utf-8 /W3 /EHsc)
else()
  set(IMTERM_WARNINGS -Wall -Wextra -Werror -Wno-volatile)
  target_compile_options(imterm PRIVATE ${IMTERM_WARNINGS})
  target_compile_options(imterm_stress PRIVATE ${IMTERM_WARNINGS})
endif()
