# 3.25 is required for FetchContent_Declare(... SYSTEM) in tests/CMakeLists.txt,
# which is what keeps googletest's warnings out of our build log.
cmake_minimum_required(VERSION 3.25)

# Save the tag supplied by CI before project(CINES) sets CINES_VERSION
# to the numeric version. Keep suffixes such as -rc1 in the UI and file metadata.
if(DEFINED CINES_VERSION)
  set(CINES_FULL_VERSION "${CINES_VERSION}")
else()
  set(CINES_FULL_VERSION "0.0.0")
endif()

string(REGEX MATCH "^[0-9]+(\\.[0-9]+)*" CINES_NUMERIC_VERSION "${CINES_FULL_VERSION}")
if(NOT CINES_NUMERIC_VERSION)
  set(CINES_NUMERIC_VERSION "0.0.0")
endif()

# CMake initialises the deployment target during project(), sometimes to
# an empty string. Set the default before it selects the compiler.
if(CMAKE_HOST_APPLE AND NOT DEFINED ENV{MACOSX_DEPLOYMENT_TARGET})
  set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
endif()

project(CINES
  VERSION ${CINES_NUMERIC_VERSION}
  DESCRIPTION "Offline chess with computer play, puzzles and game review"
  HOMEPAGE_URL "https://github.com/sanketsudake/CINES"
  LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(CINES_BUILD_TESTS "Build the test suite" ON)

# The rules library needs no Qt, so the jobs that only exercise it -- coverage
# and the sanitizers -- can skip installing Qt entirely and stay fast.
option(CINES_BUILD_APP "Build the Qt application" ON)
option(CINES_BUILD_MULTIPLAYER "Build experimental private rooms and the server" OFF)
option(CINES_SLOW_TESTS "Include the deep perft levels (minutes, not seconds)" OFF)
option(CINES_WERROR "Treat compiler warnings as errors" OFF)

# Applied to every target we own. Third-party code pulled in by FetchContent
# does not link this, so its warnings stay out of our build log.
add_library(cines_warnings INTERFACE)
if(MSVC)
  target_compile_options(cines_warnings INTERFACE /W4 $<$<BOOL:${CINES_WERROR}>:/WX>)
else()
  target_compile_options(cines_warnings INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion
    $<$<BOOL:${CINES_WERROR}>:-Werror>)
endif()

add_subdirectory(src/core)

if(CINES_BUILD_MULTIPLAYER)
  find_package(Qt6 6.8 REQUIRED COMPONENTS Core Network Sql WebSockets)
  find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
  add_subdirectory(src/net)
endif()

if(CINES_BUILD_APP)
  add_subdirectory(src/app)
endif()

if(CINES_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
