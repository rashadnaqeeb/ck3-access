// What the probes know about the game's objects: Mac arm64, game 1.21.0 ONLY. Each offset names the function it was
// read from (docs/re_mac_binary.md). All memory is read through sv->read, so a wrong offset gives "?" and not a crash.
#pragma once
#include "../probe.h"
#include <cxxabi.h>
#include <cstdlib>
#include <cstring>
#include <string>

namespace game {
constexpr size_t kWidgetFlags = 0xd0;      // u16; 0x2 disabled, 0x8 hidden   [SetDisabledInternal, SetHiddenInternal]
constexpr size_t kWidgetParent = 0xe8;     // CPdxGuiWidget*                 [AccessParent]
constexpr size_t kWidgetChildren = 0xf0;   // CPdxGuiWidget**                [CountVisibleChildren]
constexpr size_t kWidgetChildCount = 0xfc; // int                            [GetChildrenCount]
constexpr size_t kWidgetName = 0x1b0;      // CString                        [GetWidgetInfo]
constexpr size_t kContextRoot = 0xb0;      // CPdxGuiWidget*: its children are the layers   [FindLayerByName]
constexpr size_t kSlotGetWidgetInfo = 21;  // virtual void GetWidgetInfo(CUTF8String&) const
constexpr size_t kSlotGetText = 75;        // virtual const CUTF8String& GetText() const, CPdxGuiTextWidget and below

template <class T> bool rd(const Services* sv, const void* base, size_t off, T* out) {
    return sv->read((const char*)base + off, out, sizeof(T));
}

// CString / CUTF8String are libc++ std::string: 24 bytes; top bit of byte 23 set = heap (pointer +0, size +8).
inline std::string str(const Services* sv, const void* s, size_t cap = 600) {
    unsigned char b[24];
    if (!s || !sv->read(s, b, 24)) return "?";
    if (b[23] & 0x80) {
        const char* p;
        uint64_t n;
        memcpy(&p, b, 8);
        memcpy(&n, b + 8, 8);
        if (n > 1u << 20) return "?";
        std::string o(n < cap ? n : cap, '\0');
        if (!sv->read(p, &o[0], o.size())) return "?";
        return n > cap ? o + "..." : o;
    }
    return b[23] <= 22 ? std::string((const char*)b, b[23]) : "?";
}

// "CPdxGuiTextbox" for an object, from its vtable pointer; "?" when the vptr is not a known vtable.
inline std::string class_of(const Services* sv, const void* object) {
    const char* m = sv->vtable_name(object);
    if (!m) return "?";
    int status = 0;
    char* d = abi::__cxa_demangle(m + 1, nullptr, nullptr, &status);       // skip the Mach-O underscore
    std::string o = d && !strncmp(d, "vtable for ", 11) ? d + 11 : m;
    free(d);
    return o;
}

inline std::string one_line(std::string s) {
    for (char& c : s) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    return s;
}

inline void* gui_context(const Services* sv) {
    auto get = (void* (*)())sv->sym("__ZN8PdxTools13GetGuiContextEv");
    return get ? get() : nullptr;
}

inline void* vslot(const Services* sv, const void* object, size_t index) {
    void** vt = nullptr;
    void* fn = nullptr;
    if (!rd(sv, object, 0, &vt) || !sv->read(vt + index, &fn, sizeof fn)) return nullptr;
    return fn;
}
}  // namespace game

extern "C" void* __dynamic_cast(const void* object, const void* src_type, const void* dst_type, std::ptrdiff_t hint);
