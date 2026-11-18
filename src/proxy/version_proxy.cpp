// CK3 Access proxy version.dll.
//
// M0 (foothold): ck3.exe imports version.dll; placed next to the exe this loads
//   in-process and forwards all 17 real exports to a shipped version_orig.dll.
// M1 (render-thread hook): hook IDXGISwapChain::Present (vtable index 8) to get a
//   per-frame context synchronized with the engine's render thread.
// M2 (RTTI anchor): resolve the vtables of CInterfaceApplication / CPdxGuiTree /
//   CPdxGuiTextWidget by walking MSVC RTTI from their mangled type names (no
//   hardcoded offsets), then scan live memory for a CInterfaceApplication instance.
//   Runs on a worker thread so the render thread never stalls.

#define _CRT_SECURE_NO_WARNINGS 1
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "user32.lib")

// --- Export forwarders --------------------------------------------------------
#pragma comment(linker, "/export:GetFileVersionInfoA=version_orig.GetFileVersionInfoA")
#pragma comment(linker, "/export:GetFileVersionInfoByHandle=version_orig.GetFileVersionInfoByHandle")
#pragma comment(linker, "/export:GetFileVersionInfoExA=version_orig.GetFileVersionInfoExA")
#pragma comment(linker, "/export:GetFileVersionInfoExW=version_orig.GetFileVersionInfoExW")
#pragma comment(linker, "/export:GetFileVersionInfoSizeA=version_orig.GetFileVersionInfoSizeA")
#pragma comment(linker, "/export:GetFileVersionInfoSizeExA=version_orig.GetFileVersionInfoSizeExA")
#pragma comment(linker, "/export:GetFileVersionInfoSizeExW=version_orig.GetFileVersionInfoSizeExW")
#pragma comment(linker, "/export:GetFileVersionInfoSizeW=version_orig.GetFileVersionInfoSizeW")
#pragma comment(linker, "/export:GetFileVersionInfoW=version_orig.GetFileVersionInfoW")
#pragma comment(linker, "/export:VerFindFileA=version_orig.VerFindFileA")
#pragma comment(linker, "/export:VerFindFileW=version_orig.VerFindFileW")
#pragma comment(linker, "/export:VerInstallFileA=version_orig.VerInstallFileA")
#pragma comment(linker, "/export:VerInstallFileW=version_orig.VerInstallFileW")
#pragma comment(linker, "/export:VerLanguageNameA=version_orig.VerLanguageNameA")
#pragma comment(linker, "/export:VerLanguageNameW=version_orig.VerLanguageNameW")
#pragma comment(linker, "/export:VerQueryValueA=version_orig.VerQueryValueA")
#pragma comment(linker, "/export:VerQueryValueW=version_orig.VerQueryValueW")

// --- Probe log ----------------------------------------------------------------
static void probe_log(const char *fmt, ...) {
    const char *home = getenv("USERPROFILE");
    if (!home) return;
    char path[MAX_PATH];
    snprintf(path, sizeof(path),
             "%s\\Documents\\Paradox Interactive\\Crusader Kings III\\logs\\ckaccess_probe.log",
             home);
    FILE *f = fopen(path, "a");
    if (!f) return;
    time_t t = time(NULL);
    struct tm tm;
    localtime_s(&tm, &t);
    char ts[32];
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tm);
    fprintf(f, "[%s] ", ts);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fprintf(f, "\n");
    fclose(f);
}

// --- M2: RTTI anchoring -------------------------------------------------------
// MSVC x64 RTTI layout we rely on:
//   object  -> [vtable ptr] at offset 0
//   vtable  -> [-8] holds a pointer to the Complete Object Locator (COL)
//   COL     -> { u32 signature(=1); u32 off; u32 cdOff; u32 pTypeDesc(RVA);
//               u32 pClassDesc(RVA); u32 pSelf(RVA) }
//   TypeDesc-> { void* type_info_vftable; void* spare; char name[]; }  name = ".?AV<Class>@@"

struct ModuleRange { uint8_t *base; size_t size; };

static ModuleRange g_mod;

static void resolve_module() {
    HMODULE h = GetModuleHandleA(NULL);
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)h;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((uint8_t *)h + dos->e_lfanew);
    g_mod.base = (uint8_t *)h;
    g_mod.size = nt->OptionalHeader.SizeOfImage;
}

// Find the start of a TypeDescriptor.name (the ".?AV" prefix) for a class whose
// name contains `cls`. Returns the address of the ".?AV..." string or null.
static uint8_t *find_typedesc_name(const char *cls) {
    size_t clslen = strlen(cls);
    uint8_t *p = g_mod.base;
    uint8_t *end = g_mod.base + g_mod.size - (clslen + 8);
    for (; p < end; ++p) {
        // Cheap first-byte gate, then full compare against ".?AV"+cls
        if (p[0] != '.') continue;
        if (memcmp(p, ".?AV", 4) != 0) continue;
        if (memcmp(p + 4, cls, clslen) != 0) continue;
        // Require a name-component terminator after the class so a shorter class
        // name cannot match a longer one (e.g. CPdxGuiTree vs CPdxGuiTreeFoo).
        if (p[4 + clslen] != '@') continue;
        return p; // points at ".?AV<cls>@..."
    }
    return nullptr;
}

// Resolve the vtable address for a class by mangled-name walk. Logs each step.
static void *resolve_vtable(const char *cls) {
    uint8_t *nameAddr = find_typedesc_name(cls);
    if (!nameAddr) {
        probe_log("M2 %s: type name not found", cls);
        return nullptr;
    }
    uint8_t *tdBase = nameAddr - 16; // back up over type_info vftable + spare
    uint32_t tdRVA = (uint32_t)(tdBase - g_mod.base);

    // Find the COL whose pTypeDesc (at COL+0x0C) == tdRVA and signature(+0) == 1.
    uint8_t *colAddr = nullptr;
    for (uint8_t *q = g_mod.base; q < g_mod.base + g_mod.size - 0x10; q += 4) {
        if (*(uint32_t *)q != tdRVA) continue;
        uint8_t *cand = q - 0x0C;
        if (cand < g_mod.base) continue;
        if (*(uint32_t *)cand == 1) { colAddr = cand; break; }
    }
    if (!colAddr) {
        probe_log("M2 %s: COL not found (tdRVA=0x%08X)", cls, tdRVA);
        return nullptr;
    }

    // The vtable has a pointer to the COL at [vtable-8]; find that pointer slot.
    void *vtable = nullptr;
    for (uint8_t *r = g_mod.base; r < g_mod.base + g_mod.size - 8; r += 8) {
        if (*(uint64_t *)r == (uint64_t)colAddr) { vtable = r + 8; break; }
    }
    if (!vtable) {
        probe_log("M2 %s: vtable ptr-to-COL not found (col=%p)", cls, (void *)colAddr);
        return nullptr;
    }
    probe_log("M2 %s: vtable=%p (td=%p col=%p)", cls, vtable, (void *)tdBase, (void *)colAddr);
    return vtable;
}

// Scan committed RW memory for objects whose first qword == vtable. Logs up to
// `maxHits` instance addresses. Returns the first hit (or null).
static void *scan_instances(const char *cls, void *vtable, int maxHits) {
    void *first = nullptr;
    int hits = 0;
    MEMORY_BASIC_INFORMATION mbi;
    uint8_t *addr = nullptr;
    uint64_t want = (uint64_t)vtable;
    uint64_t scannedMB = 0;
    while (VirtualQuery(addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
        uint8_t *next = (uint8_t *)mbi.BaseAddress + mbi.RegionSize;
        bool readable = (mbi.State == MEM_COMMIT) &&
                        (mbi.Protect == PAGE_READWRITE || mbi.Protect == PAGE_EXECUTE_READWRITE) &&
                        !(mbi.Protect & PAGE_GUARD);
        if (readable) {
            uint8_t *p = (uint8_t *)mbi.BaseAddress;
            uint8_t *e = next - 8;
            for (; p < e; p += 8) {
                if (*(uint64_t *)p == want) {
                    if (!first) first = p;
                    if (hits < maxHits)
                        probe_log("M2 %s: instance candidate #%d at %p", cls, hits + 1, (void *)p);
                    ++hits;
                }
            }
            scannedMB += mbi.RegionSize >> 20;
        }
        addr = next;
        if (addr < (uint8_t *)mbi.BaseAddress) break; // overflow guard
    }
    probe_log("M2 %s: %d instance candidate(s) found (scanned ~%llu MB)", cls, hits,
              (unsigned long long)scannedMB);
    return first;
}

static volatile LONG g_m2Started = 0;
static void *g_vtInterfaceApp = nullptr;
static void *g_vtGuiTree = nullptr;
static void *g_vtTextWidget = nullptr;
static void *g_interfaceApp = nullptr;

// --- M3: composed-text read ---------------------------------------------------
// Is a pointer's target committed and readable? Returns bytes readable from p up
// to the end of its region (capped at `cap`), or 0 if not readable.
static size_t readable_run(const void *p, size_t cap) {
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery(p, &mbi, sizeof(mbi)) != sizeof(mbi)) return 0;
    if (mbi.State != MEM_COMMIT) return 0;
    if (mbi.Protect & PAGE_GUARD) return 0;
    if ((mbi.Protect & 0xFF) == PAGE_NOACCESS) return 0;
    uint8_t *end = (uint8_t *)mbi.BaseAddress + mbi.RegionSize;
    size_t avail = (size_t)(end - (uint8_t *)p);
    return avail < cap ? avail : cap;
}

// Copy a NUL-terminated string at `s` (already known readable for `maxlen`).
static int copy_cstr(const char *s, size_t maxlen, char *out, int outsz) {
    int i = 0;
    for (; i < outsz - 1 && (size_t)i < maxlen; ++i) {
        char c = s[i];
        if (c == 0) break;
        out[i] = c;
    }
    out[i] = 0;
    return i;
}

// "Looks like real text": printable (ASCII or UTF-8 high bytes), with >=3
// consecutive ASCII letters somewhere (filters pointer/garbage runs).
static bool looks_texty(const char *s, int n) {
    if (n < 3) return false;
    int run = 0;
    for (int i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 && c != '\t') return false;       // control char => not a string
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            if (++run >= 3) return true;
        } else {
            run = 0;
        }
    }
    return false;
}

static volatile LONG g_textLogged = 0;
static const LONG kMaxTextLogged = 120;

// For one widget object, scan its first bytes for pointers to texty strings and
// log them. Returns number logged.
static int extract_widget_text(uint8_t *obj) {
    int logged = 0;
    for (size_t off = 0; off < 0x300; off += 8) {
        if (readable_run(obj + off, 8) < 8) break;
        uint64_t v = *(uint64_t *)(obj + off);
        if (v < 0x10000 || v > 0x00007FFFFFFFFFFFULL) continue; // not a user-space ptr
        size_t run = readable_run((void *)v, 256);
        if (run < 3) continue;
        char buf[256];
        int n = copy_cstr((const char *)v, run, buf, sizeof(buf));
        if (n >= 3 && looks_texty(buf, n)) {
            if (InterlockedIncrement(&g_textLogged) <= kMaxTextLogged)
                probe_log("M3 text widget %p +0x%zX -> \"%s\"", (void *)obj, off, buf);
            if (++logged >= 3) break; // a few strings per widget is plenty
        }
    }
    return logged;
}

// Resolve the RTTI class name of an object's vtable pointer `v` (a pointer into
// the module). Returns a pointer to the mangled name (past ".?AV") in module
// memory, or null. Cached by vtable address so repeated objects are cheap.
#define VT_CACHE_SZ 8192
static void *g_vtKeys[VT_CACHE_SZ];
static const char *g_vtNames[VT_CACHE_SZ];

static const char *classify_vtable(void *v) {
    uint8_t *vb = (uint8_t *)v;
    if (vb < g_mod.base + 0x1000 || vb >= g_mod.base + g_mod.size) return nullptr;
    size_t h = (((uintptr_t)v) >> 4) & (VT_CACHE_SZ - 1);
    for (int i = 0; i < 8; ++i) {
        size_t idx = (h + i) & (VT_CACHE_SZ - 1);
        if (g_vtKeys[idx] == v) return g_vtNames[idx];
        if (g_vtKeys[idx] == nullptr) break;
    }
    const char *name = nullptr;
    uint8_t *colp = *(uint8_t **)(vb - 8);
    if (colp >= g_mod.base && colp < g_mod.base + g_mod.size && *(uint32_t *)colp == 1) {
        uint32_t tdRVA = *(uint32_t *)(colp + 0x0C);
        uint8_t *td = g_mod.base + tdRVA;
        if (td >= g_mod.base && td < g_mod.base + g_mod.size - 8) {
            const char *nm = (const char *)(td + 16);
            if (nm[0] == '.' && nm[1] == '?' && nm[2] == 'A' && nm[3] == 'V')
                name = nm + 4;
        }
    }
    for (int i = 0; i < 8; ++i) {
        size_t idx = (h + i) & (VT_CACHE_SZ - 1);
        if (g_vtKeys[idx] == nullptr) { g_vtKeys[idx] = v; g_vtNames[idx] = name; break; }
    }
    return name;
}

struct ClassTally { const char *name; int count; void *sample; };
#define MAX_CLASSES 512
static ClassTally g_classes[MAX_CLASSES];
static int g_classCount = 0;

static void tally_class(const char *name, void *obj) {
    for (int i = 0; i < g_classCount; ++i) {
        if (g_classes[i].name == name) { g_classes[i].count++; return; }
    }
    if (g_classCount < MAX_CLASSES) {
        g_classes[g_classCount].name = name;
        g_classes[g_classCount].count = 1;
        g_classes[g_classCount].sample = obj;
        g_classCount++;
    }
}

static volatile LONG g_scanRunning = 0;

// Try to read an MSVC std::string at `at`. Returns text length on success.
// MSVC x64 std::string: [0..15] union(buf16 | char* ptr); [16] size_t size; [24] size_t cap.
// cap==15 => SSO (data inline); cap>15 => data via the pointer at offset 0.
static int read_msvc_string(uint8_t *at, char *out, int outsz) {
    if (readable_run(at, 32) < 32) return 0;
    uint64_t size = *(uint64_t *)(at + 16);
    uint64_t cap = *(uint64_t *)(at + 24);
    if (cap < 15 || cap > 0x40000) return 0;
    if (size == 0 || size > cap || size > (uint64_t)(outsz - 1)) return 0;
    const char *data;
    if (cap == 15) {
        data = (const char *)at; // SSO inline
    } else {
        data = *(const char **)at;
        if (readable_run(data, size + 1) < size + 1) return 0;
    }
    for (uint64_t i = 0; i < size; ++i) {
        unsigned char c = (unsigned char)data[i];
        if (c == 0) return 0;     // embedded NUL before declared size => not this string
        if (c < 0x20 && c != '\t') return 0; // control char => not display text
        out[i] = (char)c;
    }
    out[size] = 0;
    if (data[size] != 0) return 0; // must be NUL-terminated at declared size
    return (int)size;
}

// One re-runnable scan: dump the string-shaped members of the first N live
// CPdxGuiTextbox objects, so the display-text offset reveals itself by consistency.
// Triggered on demand (Ctrl+Alt+S) with the HUD up.
static DWORD WINAPI ScanWorker(LPVOID) {
    probe_log("=== scan start ===");
    if (!g_mod.base) resolve_module();
    static void *vtTextbox = nullptr;
    static void *vtGfxTextbox = nullptr;
    if (!vtTextbox)    vtTextbox    = resolve_vtable("CPdxGuiTextbox");
    if (!vtGfxTextbox) vtGfxTextbox = resolve_vtable("CPdxGuiGfxTypeTextbox");
    InterlockedExchange(&g_textLogged, 0);

    // M5: across ALL CPdxGuiTextbox instances, read the name (+0x1B8) and the first
    // non-empty text string in the text region [0x380,0x420) (display text observed
    // at +0x390), and log the pairs that actually carry text. This dumps the live
    // on-screen text corpus rather than just the first few framework widgets.
    int textboxes = 0, withText = 0;
    if (vtTextbox) {
        uint64_t want = (uint64_t)vtTextbox;
        MEMORY_BASIC_INFORMATION mbi;
        uint8_t *addr = nullptr;
        while (VirtualQuery(addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
            uint8_t *next = (uint8_t *)mbi.BaseAddress + mbi.RegionSize;
            bool rw = (mbi.State == MEM_COMMIT) &&
                      (mbi.Protect == PAGE_READWRITE || mbi.Protect == PAGE_EXECUTE_READWRITE) &&
                      !(mbi.Protect & PAGE_GUARD);
            if (rw) {
                for (uint8_t *p = (uint8_t *)mbi.BaseAddress; p < next - 8; p += 8) {
                    if (*(uint64_t *)p != want) continue;
                    ++textboxes;
                    char name[128] = "", text[256] = "";
                    read_msvc_string(p + 0x1B8, name, sizeof(name));
                    for (size_t off = 0x380; off < 0x420; off += 8) {
                        if (read_msvc_string(p + off, text, sizeof(text)) >= 1) break;
                        text[0] = 0;
                    }
                    if (text[0]) {
                        ++withText;
                        if (InterlockedIncrement(&g_textLogged) <= 200)
                            probe_log("M5 [%s] = \"%s\"", name[0] ? name : "?", text);
                    }
                }
            }
            addr = next;
            if (addr < (uint8_t *)mbi.BaseAddress) break;
        }
    } else {
        probe_log("M5: CPdxGuiTextbox vtable not resolved");
    }
    probe_log("M5 done: %d textboxes, %d with text (logged up to 200)", textboxes, withText);
    probe_log("=== scan done ===");
    InterlockedExchange(&g_scanRunning, 0);
    return 0;
}

static void trigger_scan() {
    if (InterlockedCompareExchange(&g_scanRunning, 1, 0) == 0)
        CreateThread(nullptr, 0, ScanWorker, nullptr, 0, nullptr);
}

// --- Present hook -------------------------------------------------------------
typedef HRESULT(STDMETHODCALLTYPE *Present_t)(IDXGISwapChain *, UINT, UINT);
static Present_t g_origPresent = nullptr;
static volatile LONG g_presentCount = 0;

static HRESULT STDMETHODCALLTYPE HookedPresent(IDXGISwapChain *sc, UINT sync, UINT flags) {
    LONG n = InterlockedIncrement(&g_presentCount);
    if (n == 1)
        probe_log("M1 Present hook: first Present, thread=%lu swapchain=%p",
                  GetCurrentThreadId(), (void *)sc);
    // On-demand: trigger a scan on the rising edge of Ctrl+Alt+S, so the player
    // can position the game on the screen they want read before scanning.
    static int prevScan = 0;
    bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    bool alt  = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
    int curScan = (ctrl && alt && (GetAsyncKeyState('S') & 0x8000)) ? 1 : 0;
    if (curScan && !prevScan) trigger_scan();
    prevScan = curScan;
    return g_origPresent(sc, sync, flags);
}

static bool InstallPresentHook() {
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "CkAccessDummyWnd";
    if (!RegisterClassExA(&wc)) {
        probe_log("M1 ERROR: RegisterClassExA failed (%lu)", GetLastError());
        return false;
    }
    HWND hwnd = CreateWindowExA(0, wc.lpszClassName, "", WS_OVERLAPPEDWINDOW,
                                0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) {
        probe_log("M1 ERROR: CreateWindowExA failed (%lu)", GetLastError());
        UnregisterClassA(wc.lpszClassName, wc.hInstance);
        return false;
    }
    DXGI_SWAP_CHAIN_DESC scd = {};
    scd.BufferCount = 1;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    IDXGISwapChain *swap = nullptr;
    ID3D11Device *dev = nullptr;
    ID3D11DeviceContext *ctx = nullptr;
    D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &fl, 1,
        D3D11_SDK_VERSION, &scd, &swap, &dev, nullptr, &ctx);
    if (FAILED(hr) || !swap) {
        probe_log("M1 ERROR: D3D11CreateDeviceAndSwapChain failed (0x%08lX)", (unsigned long)hr);
        if (hwnd) DestroyWindow(hwnd);
        UnregisterClassA(wc.lpszClassName, wc.hInstance);
        return false;
    }

    void **vtable = *reinterpret_cast<void ***>(swap);
    void *presentAddr = vtable[8];
    DWORD oldProt = 0;
    if (!VirtualProtect(&vtable[8], sizeof(void *), PAGE_EXECUTE_READWRITE, &oldProt)) {
        probe_log("M1 ERROR: VirtualProtect failed (%lu)", GetLastError());
    } else {
        g_origPresent = reinterpret_cast<Present_t>(presentAddr);
        vtable[8] = reinterpret_cast<void *>(&HookedPresent);
        VirtualProtect(&vtable[8], sizeof(void *), oldProt, &oldProt);
        probe_log("M1 Present hook installed: orig Present=%p vtable=%p", presentAddr, (void *)vtable);
    }
    if (ctx) ctx->Release();
    if (swap) swap->Release();
    if (dev) dev->Release();
    DestroyWindow(hwnd);
    UnregisterClassA(wc.lpszClassName, wc.hInstance);
    return g_origPresent != nullptr;
}

static DWORD WINAPI InitThread(LPVOID) {
    Sleep(3000);
    InstallPresentHook();
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst);
        char exe[MAX_PATH] = {0};
        GetModuleFileNameA(nullptr, exe, sizeof(exe));
        probe_log("M0 foothold: proxy version.dll loaded in-process (host=%s)", exe);
        CreateThread(nullptr, 0, InitThread, nullptr, 0, nullptr);
    }
    return TRUE;
}
