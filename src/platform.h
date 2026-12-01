// The few things the core and the loader need that are spelled differently on the two platforms. Nothing about the
// game is here (that is src/game/binding.h); this is the compiler and the operating system.
#pragma once
#include <cstdlib>
#include <string>

#ifdef _WIN32
#define CK3A_EXPORT __declspec(dllexport)
#else
#define CK3A_EXPORT __attribute__((visibility("default")))
#endif

#if defined(__clang__) || defined(__GNUC__)
#define CK3A_PRINTF(format_index, first_arg) __attribute__((format(printf, format_index, first_arg)))
#else
#define CK3A_PRINTF(format_index, first_arg)
#endif

namespace ck3::platform {

// A variable of the game process's environment: how a choice outlives a reload of the core. Null: remove it.
inline void set_env(const char* name, const char* value) {
#ifdef _WIN32
  _putenv_s(name, value ? value : "");
#else
  if (value) setenv(name, value, 1);
  else unsetenv(name);
#endif
}
// Set and not empty (Windows cannot tell an empty variable from none).
inline bool has_env(const char* name) {
  const char* v = std::getenv(name);
  return v && *v;
}

// The player's own folder for the mod's settings, outside the install folder (which an update replaces, and which may
// not be writable): ~/Library/Application Support/CK3Access on the Mac, %APPDATA%\CK3Access on Windows. Empty when
// the variable it comes from is not set. Not created here.
inline std::string user_folder() {
#ifdef _WIN32
  const char* base = std::getenv("APPDATA");
  return base && *base ? std::string(base) + "\\CK3Access" : std::string();
#else
  const char* home = std::getenv("HOME");
  return home && *home ? std::string(home) + "/Library/Application Support/CK3Access" : std::string();
#endif
}

// A library loaded by path, for the one the mod loads itself (Prism). Null when it cannot be loaded; `error` says why.
void* open_library(const std::string& path, std::string* error);
void* library_symbol(void* library, const char* name);
extern const char* const kLibraryExtension;   // ".dylib", ".dll"
extern const char* const kPrismLibrary;       // Prism's file name in the install folder

}  // namespace ck3::platform
