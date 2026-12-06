# project
set(NAME "phantasmaria")
set(VERSION 0.1.0)
cmake_minimum_required(VERSION 3.10)
project(${NAME} VERSION ${VERSION} LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 26)

# src
file(GLOB_RECURSE SRC src/*.c src/*.cpp)
add_executable(${NAME} ${SRC})

if(CMAKE_BUILD_TYPE MATCHES 'Release')
  set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

# include header
target_include_directories(${NAME} PRIVATE include/)

# define version
string(TOUPPER "${NAME}" UPPER_NAME)
string(REPLACE "-" "_" UPPER_NAME ${UPPER_NAME})
set(VERSION_MACRO_NAME "${UPPER_NAME}_PROJECT_VERSION")
target_compile_definitions(${NAME} PRIVATE ${VERSION_MACRO_NAME}="${VERSION}")

target_compile_options(${NAME} PRIVATE -Wall -Wextra
-Wno-unused-parameter -Wno-array-bounds )

include(cmake/CPM.cmake)

CPMAddPackage(
  URI "gh:raysan5/raylib#5.5"
  OPTIONS "GLFW_BUILD_WAYLAND OFF"
)
CPMAddPackage("gh:skypjack/entt#v3.16.0")
CPMAddPackage("gh:erincatto/box2d#v3.1.1")

# ImGui and rllmgui
message(STATUS "Include Dear ImGui")
FetchContent_Declare(
         ImGui
         GIT_REPOSITORY https://github.com/ocornut/imgui
         GIT_TAG v1.92.7)

FetchContent_MakeAvailable(ImGui)
FetchContent_GetProperties(ImGui SOURCE_DIR IMGUI_DIR)

add_library(
         imgui STATIC
         ${imgui_SOURCE_DIR}/imgui.cpp
         ${imgui_SOURCE_DIR}/imgui_draw.cpp
         ${imgui_SOURCE_DIR}/imgui_widgets.cpp
         ${imgui_SOURCE_DIR}/imgui_tables.cpp)
target_include_directories(imgui INTERFACE ${imgui_SOURCE_DIR})

FetchContent_Declare(
         rlimgui
         GIT_REPOSITORY https://github.com/raylib-extras/rlImGui
         GIT_TAG 286e11acd6c785004c9550c7ed3762add2ae3d47)
FetchContent_MakeAvailable(rlimgui)
FetchContent_GetProperties(rlimgui SOURCE_DIR RLIMGUI_DIR)

add_library(rlimgui STATIC ${rlimgui_SOURCE_DIR}/rlImGui.cpp)
target_link_libraries(rlimgui PRIVATE imgui raylib)
target_include_directories(rlimgui INTERFACE ${rlimgui_SOURCE_DIR})

target_link_libraries(${NAME} PRIVATE raylib EnTT box2d imgui rlimgui)
