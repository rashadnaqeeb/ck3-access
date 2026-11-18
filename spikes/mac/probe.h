// The contract between the research loader (loader.cpp) and a one-shot probe library. A probe is one .cpp exporting
//   extern "C" void probe_run(const Services* sv, void* sink);
// built by build.sh and run inside the live game with:  curl 'http://127.0.0.1:8772/probe?name=<probe>'
// It runs once on the game's main thread (or on the server thread with &thread=here) under a fault guard.
#pragma once
#include <cstddef>
#include <cstdint>

struct Services {
    int abi;                                                // bump on any change below
    intptr_t slide;                                         // add to a file address to get the live address
    void* (*sym)(const char* mangled);                      // live address of a symbol of the game, or null
    const char* (*vtable_name)(const void* object);         // "__ZTV13CPdxGuiWidget" for an object's vptr, or null
    bool (*read)(const void* addr, void* out, size_t n);    // copy memory without faulting; false if unreadable
    void (*out)(void* sink, const char* fmt, ...) __attribute__((format(printf, 2, 3)));   // text back to the caller
    const char* arg;                                        // the request's &arg= value ("" if none)
    const char* dir;                                        // the install folder (the loader's own)
};

typedef void (*ProbeFn)(const Services*, void*);
