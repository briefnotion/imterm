cmake_minimum_required(VERSION 3.16)
project(myapp LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Where Dear ImGui and imterm's library are.  Copy imterm_remote/ (the files beside this folder) into your project, or point at imterm's.
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui" CACHE PATH "Dear ImGui (1.89 or newer)")
set(IMTERM_REMOTE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../" CACHE PATH "imterm_remote: imgui_impl_imterm.cpp and its headers")

find_package(glfw3 REQUIRED)
find_package(OpenGL REQUIRED)

add_executable(myapp main.cpp
  ${IMTERM_REMOTE_DIR}/imgui_impl_imterm.cpp
  ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp ${IMGUI_DIR}/imgui_tables.cpp ${IMGUI_DIR}/imgui_widgets.cpp
  ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(myapp PRIVATE ${IMGUI_DIR} ${IMGUI_DIR}/backends ${IMTERM_REMOTE_DIR})
target_link_libraries(myapp PRIVATE glfw OpenGL::GL)
target_compile_options(myapp PRIVATE -Wall -Wextra)
