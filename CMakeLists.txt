# project
cmake_minimum_required(VERSION 3.20)
set(NAME "phantasmaria")
set(VERSION 0.5.0)
project(${NAME} VERSION ${VERSION} LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# RelWithDebInfo keeps iteration fast and useful while avoiding the Vulkan
# validation layer on this machine. An explicit Release build trims all debug
# tools through hierro's AUTO policy.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

add_compile_options(-fno-exceptions)

file(GLOB_RECURSE SRC CONFIGURE_DEPENDS
  src/phantasmaria/*.c
  src/phantasmaria/*.cpp
)
add_executable(${NAME} ${SRC})

# Deliberately no IPO/LTO in the default profile.
set(HIERRO_ENABLE_LTO OFF CACHE BOOL "" FORCE)
set(HIERRO_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(HIERRO_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(HIERRO_BUILD_SCENE OFF CACHE BOOL "" FORCE)
set(HIERRO_BUILD_PHYSICS2D ON CACHE BOOL "" FORCE)
set(HIERRO_BUILD_AUDIO ON CACHE BOOL "" FORCE)
# HIERRO_BUILD_DEBUG_UI / HIERRO_DEBUG_TOOLS stay on AUTO.

target_include_directories(${NAME} PRIVATE src)

string(TOUPPER "${NAME}" UPPER_NAME)
string(REPLACE "-" "_" UPPER_NAME ${UPPER_NAME})
set(VERSION_MACRO_NAME "${UPPER_NAME}_PROJECT_VERSION")
target_compile_definitions(${NAME} PRIVATE ${VERSION_MACRO_NAME}="${VERSION}")

target_compile_options(${NAME} PRIVATE -Wall -Wextra
  -Wno-unused-parameter -Wno-array-bounds)

include(cmake/CPM.cmake)

if(NOT HIERRO_SLANGC_EXECUTABLE)
  find_program(
    PHANTASMARIA_SLANGC
    NAMES slangc
    HINTS
      "$ENV{HOME}/.local/opt/vulkan-sdk/bin"
      "$ENV{HOME}/.local/opt/bin"
      /opt/homebrew/bin
      /usr/local/bin
  )
  if(PHANTASMARIA_SLANGC)
    set(HIERRO_SLANGC_EXECUTABLE "${PHANTASMARIA_SLANGC}" CACHE FILEPATH "slangc executable used to compile Hierro shaders" FORCE)
  endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../hierro/CMakeLists.txt")
  add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../hierro" "${CMAKE_BINARY_DIR}/hierro")
else()
  CPMAddPackage("gh:levinion/hierro#main")
endif()

include(${HIERRO_ROOT_DIR}/cmake/HierroSlang.cmake)
hierro_compile_slang(
  phantasmaria_tower_bg
  SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/phantasmaria/arena/tower_bg.slang
  ENTRIES vertMain fragMain
  TARGET ${NAME}
)
hierro_compile_slang(
  phantasmaria_atmosphere_fg
  SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/phantasmaria/arena/atmosphere_fg.slang
  ENTRIES vertMain fragMain
  TARGET ${NAME}
)
hierro_compile_slang(
  phantasmaria_mana_field
  SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/phantasmaria/mana/mana_field.slang
  ENTRIES vertMain fragMain
  TARGET ${NAME}
)
hierro_compile_slang(
  phantasmaria_post_2d
  SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/phantasmaria/arena/post_2d.slang
  ENTRIES vertMain fragMain
  TARGET ${NAME}
)
hierro_finalize_embedded_shaders(${NAME})
target_sources(${NAME} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${NAME}_embedded_shaders.cpp)

target_link_libraries(${NAME} PRIVATE
  hierro::core
  hierro::window
  hierro::render
  hierro::scene2d
  hierro::physics2d
  hierro::ui
  hierro::audio
)

# Release builds skip hierro_debug entirely; RelWithDebInfo AOUto builds it.
if(TARGET hierro::debug)
  target_link_libraries(${NAME} PRIVATE hierro::debug)
  target_compile_definitions(${NAME} PRIVATE PHANTASMARIA_HAS_DEBUG_UI=1)
else()
  target_compile_definitions(${NAME} PRIVATE PHANTASMARIA_HAS_DEBUG_UI=0)
endif()

if(APPLE)
  target_link_options(${NAME} PRIVATE -Wl,-no_warn_duplicate_libraries)
endif()
