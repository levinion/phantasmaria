# project
cmake_minimum_required(VERSION 3.20)
set(NAME "phantasmaria")
set(VERSION 0.3.0)
project(${NAME} VERSION ${VERSION} LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# A plain `cmake -B build` should produce a runnable binary. Hierro enables the
# Vulkan validation layer only in non-NDEBUG builds; some local loaders do not
# ship that layer, so default to Release unless the user asks otherwise.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Match hierro's exception-free build.
add_compile_options(-fno-exceptions)

# src
file(GLOB_RECURSE SRC CONFIGURE_DEPENDS
  src/phantasmaria/*.c
  src/phantasmaria/*.cpp
)
add_executable(${NAME} ${SRC})

if(CMAKE_BUILD_TYPE MATCHES 'Release')
  set_property(TARGET ${NAME} PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

# Every module header sits next to its implementation under src/.
target_include_directories(${NAME} PRIVATE src)

# define version
string(TOUPPER "${NAME}" UPPER_NAME)
string(REPLACE "-" "_" UPPER_NAME ${UPPER_NAME})
set(VERSION_MACRO_NAME "${UPPER_NAME}_PROJECT_VERSION")
target_compile_definitions(${NAME} PRIVATE ${VERSION_MACRO_NAME}="${VERSION}")

target_compile_options(${NAME} PRIVATE -Wall -Wextra
  -Wno-unused-parameter -Wno-array-bounds)

include(cmake/CPM.cmake)

# hierro: prefer the sibling checkout, otherwise fetch from GitHub.
set(HIERRO_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(HIERRO_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(HIERRO_BUILD_DEBUG_UI ON CACHE BOOL "" FORCE)
set(HIERRO_BUILD_AUDIO ON CACHE BOOL "" FORCE)
set(HIERRO_BUILD_SCENE ON CACHE BOOL "" FORCE)

# Local toolchain hint: the LunarG SDK installed under the user's home may not
# be on PATH. Explicitly locate slangc so the embedded-shader build is
# reproducible from a plain `cmake -B build`.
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

# The mana cloud uses a tiny custom additive Slang shader. The helper compiles
# both descriptor-heap and bindless variants and embeds them into the
# executable, so no .spv files need to be copied next to the binary.
include(${HIERRO_ROOT_DIR}/cmake/HierroSlang.cmake)
hierro_compile_slang(
  phantasmaria_mana_cloud
  SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/phantasmaria/mana/mana_cloud.slang
  ENTRIES vertMain fragMain
  TARGET ${NAME}
)
hierro_finalize_embedded_shaders(${NAME})
# The anchor is INTERFACE-only on library targets; executables need it as a
# direct source so the static registrar runs before the first pipeline.
target_sources(${NAME} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${NAME}_embedded_shaders.cpp)

target_link_libraries(${NAME} PRIVATE
  hierro::app
  hierro::scene
  hierro::ui
  hierro::debug
  hierro::audio
)

# hierro::app already pulls scene/ui; keep the explicit module links requested
# by the project while silencing the benign duplicate-archive warning on Apple.
if(APPLE)
  target_link_options(${NAME} PRIVATE -Wl,-no_warn_duplicate_libraries)
endif()
