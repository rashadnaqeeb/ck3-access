// platform.h for Windows.
#include "platform.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace ck3::platform {

const char* const kLibraryExtension = ".dll";
const char* const kPrismLibrary = "prism.dll";

void* open_library(const std::string& path, std::string* error) {
  HMODULE h = LoadLibraryA(path.c_str());
  if (!h && error) *error = "LoadLibrary failed for " + path + ", error " + std::to_string(GetLastError());
  return h;
}

void* library_symbol(void* library, const char* name) {
  return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(library), name));
}

}  // namespace ck3::platform
