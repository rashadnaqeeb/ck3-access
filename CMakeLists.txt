cmake_minimum_required(VERSION 3.24)
project(ck3access LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Hidden by default: the core is loaded into the game more than once in a dev session (each reload is a new copy),
# and no C++ symbol of one copy may be merged with another's.
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
if(MSVC)
  add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
  add_compile_options(/utf-8 /W4 /permissive- /Zc:__cplusplus)
else()
  add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

# --- the engine-free core: navigation graph, screens, input, type-ahead, localized messages ---
# No game type and no platform header may appear here: it compiles and is unit-tested on both platforms.
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS src/core/*.cpp)
add_library(ck3core STATIC ${CORE_SOURCES})
target_include_directories(ck3core PUBLIC src)
set_target_properties(ck3core PROPERTIES POSITION_INDEPENDENT_CODE ON)

file(GLOB CORE_TESTS CONFIGURE_DEPENDS tests/*.cpp)
add_executable(ck3core_tests ${CORE_TESTS})
target_include_directories(ck3core_tests PRIVATE third_party)
target_link_libraries(ck3core_tests PRIVATE ck3core)
target_compile_definitions(ck3core_tests PRIVATE CK3ACCESS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_custom_target(check COMMAND ck3core_tests DEPENDS ck3core_tests USES_TERMINAL)

# --- the core library the loader puts into the game (macOS for now; the Windows loader and speech are not written) ---
if(APPLE)
  file(GLOB APP_SOURCES CONFIGURE_DEPENDS src/app/*.cpp src/game/*.cpp src/mac/platform.cpp src/mac/game_build.cpp src/mac/game_binding.cpp)
  add_library(ck3access_core SHARED ${APP_SOURCES})
  target_include_directories(ck3access_core PRIVATE src)
  target_link_libraries(ck3access_core PRIVATE ck3core)
  # Only the four ck3a_ entry points are visible; they are marked in the source.
  set_target_properties(ck3access_core PROPERTIES OSX_ARCHITECTURES arm64)
endif()
