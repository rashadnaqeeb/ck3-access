#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>
#include "core/loc.h"

// The tests speak through the repo's own English locale files, so a key the code uses and the files lack fails here.
int main(int argc, char** argv) {
  ck3::loc::current().log = [](std::string_view m) { MESSAGE("loc: " << std::string(m)); };
  ck3::loc::current().set_root(CK3ACCESS_SOURCE_DIR "/locale");
  doctest::Context context(argc, argv);
  return context.run();
}
