// The game process's environment, where the core keeps what must survive a reload of its library.
//   /probe?name=env&arg=NAME          prints the variable
//   /probe?name=env&arg=NAME=VALUE    sets it (an empty VALUE unsets it)
#include "host.h"
#include <cstdlib>
#include <string>

extern "C" void probe_run(const Services* sv, void* sink) {
    const std::string arg = sv->arg;
    const size_t eq = arg.find('=');
    const std::string name = arg.substr(0, eq);
    if (name.empty()) { sv->out(sink, "arg=NAME or arg=NAME=VALUE\n"); return; }
    if (eq != std::string::npos) {
        const std::string value = arg.substr(eq + 1);
        if (value.empty()) unsetenv(name.c_str()); else setenv(name.c_str(), value.c_str(), 1);
    }
    const char* now = getenv(name.c_str());
    sv->out(sink, "%s %s\n", name.c_str(), now ? now : "(not set)");
}
