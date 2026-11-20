// What a grid's data model is: for the first shown widget named ARG (a fixedgridbox), the object at +0x410 (the
// grid's CPdxPtr<CPdxGuiDataModel> holder), the model, and the model's first 0x90 bytes as pointers, each with the
// class it points to or its file address (live minus slide). Research for reading a long list (characters) from the
// data behind a grid rather than from the few widgets it builds.
//   /probe?name=grid&arg=characters_grid
#include "game.h"

using namespace game;

static void* find_named(const Services* sv, void* w, const std::string& want, int depth) {
    uint16_t flags = 0;
    rd(sv, w, kWidgetFlags, &flags);
    if ((flags & 0x8) || depth > 60) return nullptr;
    if (str(sv, (char*)w + kWidgetName, 100) == want) return w;
    void** p = nullptr;
    int n = 0;
    rd(sv, w, kWidgetChildren, &p);
    rd(sv, w, kWidgetChildCount, &n);
    for (int i = 0; i < n && i < 5000; i++) {
        void* k = nullptr;
        if (sv->read(p + i, &k, sizeof k) && k && sv->vtable_name(k))
            if (void* r = find_named(sv, k, want, depth + 1)) return r;
    }
    return nullptr;
}

static void dump(const Services* sv, void* sink, const char* what, const void* base, size_t bytes) {
    sv->out(sink, "%s at %p (%s)\n", what, base, base ? class_of(sv, base).c_str() : "-");
    if (!base) return;
    for (size_t off = 0; off < bytes; off += 8) {
        uint64_t v = 0;
        if (!sv->read((const char*)base + off, &v, sizeof v)) { sv->out(sink, "  +0x%zx unreadable\n", off); break; }
        const char* vt = v ? sv->vtable_name((const void*)v) : nullptr;
        sv->out(sink, "  +0x%02zx %016llx  file %llx  %s\n", off, (unsigned long long)v,
                (unsigned long long)(v - (uint64_t)sv->slide), vt ? vt : "");
    }
}

extern "C" void probe_run(const Services* sv, void* sink) {
    void* ctx = gui_context(sv);
    void* root = nullptr;
    if (!ctx || !rd(sv, ctx, kContextRoot, &root) || !root) { sv->out(sink, "no GUI\n"); return; }
    std::string want = sv->arg;
    const bool items = want.rfind("items:", 0) == 0;
    if (items) want = want.substr(6);
    void* grid = find_named(sv, root, want, 0);
    if (!grid) { sv->out(sink, "no shown widget named '%s'\n", sv->arg); return; }
    sv->out(sink, "grid %p %s\n", grid, class_of(sv, grid).c_str());
    void* holder = nullptr;
    rd(sv, grid, 0x410, &holder);
    dump(sv, sink, "holder (+0x410)", holder, 0x20);
    void* model = nullptr;
    if (holder) rd(sv, holder, 0, &model);
    if (items) {
        void* arr = nullptr;
        if (model) rd(sv, model, 0x78, &arr);
        void** data = nullptr;
        int n = 0;
        if (arr) { rd(sv, arr, 0, &data); rd(sv, arr, 0xc, &n); }
        sv->out(sink, "array %p: %d entries\n", arr, n);
        auto get_char = (void* (*)(const void*))sv->sym("__ZNK18SCharacterListItem12GetCharacterEv");
        for (int i = 0; i < n && i < 40; i++) {
            void* e = nullptr;
            sv->read(data + i, &e, sizeof e);
            void* c = (e && get_char) ? get_char(e) : nullptr;
            void* list = nullptr;
            if (e) rd(sv, e, 0, &list);
            sv->out(sink, "  [%d] %p -> character %p %s (list %p %s)\n", i, e, c, c ? class_of(sv, c).c_str() : "",
                    list, list ? class_of(sv, list).c_str() : "");
        }
        return;
    }
    dump(sv, sink, "model", model, 0x90);
    // The two std::function members GetData calls through (+0x48 and +0x68 of the model hold the callable's pointer).
    for (size_t off : {0x48, 0x68}) {
        void* f = nullptr;
        if (model) rd(sv, model, off, &f);
        if (f) dump(sv, sink, off == 0x48 ? "callable at model+0x48" : "callable at model+0x68", f, 0x40);
    }
}

// Second half, `arg=items:NAME`: the entries of such a grid's CPdxGuiDataModelCollection<CPdxArray<T*,int>&, T*>
// (its array reference at +0x78: data pointer, count at +0xc; read from the collection's own lambdas), each entry's
// class, and for a SCharacterListItem the character (SCharacterListItem::GetCharacter, a pure read of the
// character database) with its class.
