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
  # /EHs, not /EHsc: the "c" tells the compiler that an extern "C" function never throws, and the core's four entry
  # points are extern "C" and may (the loader catches what a tick throws). With /EHsc that would end the game.
  string(REPLACE "/EHsc" "/EHs" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
  if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    add_compile_options(-Wno-unused-parameter)
  endif()
else()
  add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

# --- the engine-free core: navigation graph, screens, input, type-ahead, localized messages ---
# No game type and no platform header may appear here: it compiles and is unit-tested on both platforms.
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS src/core/*.cpp)
add_library(ck3core STATIC ${CORE_SOURCES})
target_include_directories(ck3core PUBLIC src)
set_target_properties(ck3core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# --- the launcher's engine-free half: installs, playsets, the files the game reads at start (src/launcher/model.h) ---
add_library(ck3launcher_model STATIC src/launcher/model.cpp src/launcher/session.cpp)
target_include_directories(ck3launcher_model PUBLIC src)
target_link_libraries(ck3launcher_model PUBLIC ck3core)

file(GLOB CORE_TESTS CONFIGURE_DEPENDS tests/*.cpp)
add_executable(ck3core_tests ${CORE_TESTS})
target_include_directories(ck3core_tests PRIVATE third_party)
target_link_libraries(ck3core_tests PRIVATE ck3launcher_model)
target_compile_definitions(ck3core_tests PRIVATE CK3ACCESS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_custom_target(check COMMAND ck3core_tests DEPENDS ck3core_tests USES_TERMINAL)

# --- the replay (tests/replay, tools/replay.py): the mod's real screens against a snapshot of the game's interface,
# with no game. src/app without its entry points and speech; of src/game, what reads the widget tree alone (scan,
# the HUD's widgets, the key names, the recorder); the rest of src/game is the stand-in in tests/replay. ---
file(GLOB REPLAY_APP_SOURCES CONFIGURE_DEPENDS src/app/*.cpp)
list(REMOVE_ITEM REPLAY_APP_SOURCES ${CMAKE_SOURCE_DIR}/src/app/core.cpp ${CMAKE_SOURCE_DIR}/src/app/speech.cpp)
file(GLOB REPLAY_SOURCES CONFIGURE_DEPENDS tests/replay/*.cpp)
add_executable(ck3replay ${REPLAY_SOURCES} ${REPLAY_APP_SOURCES} src/game/scan.cpp src/game/hud.cpp
  src/game/key_names.cpp src/game/record.cpp)
target_include_directories(ck3replay PRIVATE src tests)
target_link_libraries(ck3replay PRIVATE ck3core)
target_compile_definitions(ck3replay PRIVATE CK3ACCESS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

# --- the core library the loader puts into the game (macOS for now; the Windows loader and speech are not written) ---
if(APPLE)
  file(GLOB APP_SOURCES CONFIGURE_DEPENDS src/app/*.cpp src/game/*.cpp src/mac/platform.cpp src/mac/game_build.cpp src/mac/game_binding.cpp)
  add_library(ck3access_core SHARED ${APP_SOURCES})
  target_include_directories(ck3access_core PRIVATE src)
  target_link_libraries(ck3access_core PRIVATE ck3core)
  # Only the four ck3a_ entry points are visible; they are marked in the source.
  set_target_properties(ck3access_core PROPERTIES OSX_ARCHITECTURES arm64)

  # The launcher app (src/launcher/mac): "CK3 Access.app". tools/mac/build.sh copies locale/ into it.
  enable_language(OBJCXX)
  add_executable(ck3access_launcher MACOSX_BUNDLE src/launcher/mac/main.mm)
  target_link_libraries(ck3access_launcher PRIVATE ck3launcher_model "-framework AppKit")
  target_compile_options(ck3access_launcher PRIVATE -fobjc-arc)
  set_target_properties(ck3access_launcher PROPERTIES OUTPUT_NAME "CK3 Access" OSX_ARCHITECTURES arm64
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/src/launcher/mac/Info.plist)
endif()

# --- Windows: the core library and the loader (tools/win/build.ps1 configures for x64 clang-cl) ---
if(WIN32)
  file(GLOB APP_SOURCES CONFIGURE_DEPENDS src/app/*.cpp src/game/*.cpp)
  add_library(ck3access_core SHARED ${APP_SOURCES} src/win/platform.cpp src/win/game_build.cpp src/win/game_binding.cpp)
  target_include_directories(ck3access_core PRIVATE src)
  target_link_libraries(ck3access_core PRIVATE ck3core)
  add_library(ck3access_loader SHARED src/win/loader.cpp src/loader/shared.cpp)
  target_include_directories(ck3access_loader PRIVATE src)
  add_executable(ck3access_launch src/win/launch.cpp)
  # The console probe (dev runs only; tools/win/build.ps1 puts it in the install folder's probes\).
  add_library(ck3probe_console SHARED probes/win/console.cpp)
  target_include_directories(ck3probe_console PRIVATE src)
  # The launcher app (src/launcher/win): CK3Access.exe. tools/win/build.ps1 puts locale\ beside it.
  add_executable(ck3access_launcher WIN32 src/launcher/win/main.cpp)
  target_link_libraries(ck3access_launcher PRIVATE ck3launcher_model)
  set_target_properties(ck3access_launcher PROPERTIES OUTPUT_NAME "CK3Access")
endif()
