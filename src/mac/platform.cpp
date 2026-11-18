// platform.h for macOS.
#include "platform.h"

#include <dlfcn.h>

namespace ck3::platform {

const char* const kLibraryExtension = ".dylib";
const char* const kPrismLibrary = "libprism.dylib";

void* open_library(const std::string& path, std::string* error) {
  void* h = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!h && error) *error = dlerror();
  return h;
}

void* library_symbol(void* library, const char* name) { return dlsym(library, name); }

}  // namespace ck3::platform
