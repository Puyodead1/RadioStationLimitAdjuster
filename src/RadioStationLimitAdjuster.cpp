// RadioStationLimitAdjuster - GTA V Enhanced 1.0.1158.x
//
// Raises the radio station limit from 96 to 128.
//
// The game keeps every radio station (the wheel stations plus hidden club, TV, arcade, ... ones) in one array of
// 96 entries. The base game with all title-update DLC already registers 79 stations, so add-on packs with more than
// 17 new stations in total write past the end of the array (there is no bounds check) and the game crashes later
// while loading.
//
// The array is sized in three places, each "count = capacity = 96; allocate 96 * 8 bytes" (an inlined array resize):
// when the radio system starts, when a DLC station list is merged in and when one is removed. This rewrites those
// immediates to 128 / 0x400 in memory before the radio system starts. 128 still fits the 7-bit radio station field
// the game uses when syncing vehicles online.
//
// Every patch site must be found exactly as expected and point at the same array, otherwise nothing is patched.
// Log: RadioStationLimitAdjuster.log next to the .asi.
//
// The SiteTest configuration builds RadioStationLimitAdjuster_test.exe <decrypted GTA5_Enhanced.exe dump>, which
// checks the patterns on a dump without patching anything.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <vector>

static const uint16_t kNewMax = 128;

static char g_dir[MAX_PATH];

static void Log(const char* fmt, ...) {
    va_list va;
    va_start(va, fmt);
#ifdef SITETEST
    vprintf(fmt, va);
#else
    static bool first = true;
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%sRadioStationLimitAdjuster.log", g_dir);
    FILE* f = fopen(path, first ? "w" : "a");
    first = false;
    if (f) { vfprintf(f, fmt, va); fclose(f); }
#endif
    va_end(va);
}

struct Range { uint8_t* lo; uint8_t* hi; };
static std::vector<Range> g_exec;

struct PatByte { uint8_t v; bool any; };
static std::vector<PatByte> Parse(const char* s) {
    std::vector<PatByte> out;
    while (*s) {
        if (*s == ' ') { s++; continue; }
        if (*s == '?') { out.push_back({ 0, true }); s += s[1] == '?' ? 2 : 1; continue; }
        unsigned v = 0;
        sscanf_s(s, "%2x", &v);
        out.push_back({ (uint8_t)v, false });
        s += 2;
    }
    return out;
}

static std::vector<uint8_t*> FindAll(const char* pat) {
    auto v = Parse(pat);
    std::vector<uint8_t*> hits;
    for (auto& r : g_exec) {
        if ((size_t)(r.hi - r.lo) < v.size()) continue;
        uint8_t* end = r.hi - v.size();
        for (uint8_t* p = r.lo; p <= end; p++) {
            p = (uint8_t*)memchr(p, v[0].v, (size_t)(end - p) + 1);   // patterns start with a fixed byte
            if (!p) break;
            size_t i = 1;
            for (; i < v.size(); i++) if (!v[i].any && p[i] != v[i].v) break;
            if (i == v.size()) hits.push_back(p);
        }
    }
    return hits;
}

static uint8_t* Rip(uint8_t* ins, int len, int dispPos) { return ins + len + *(int32_t*)(ins + dispPos); }

struct Patch { uint8_t* at; int size; uint32_t from, to; };

// InitClass and MergeRadioStationList:
//   cmp word [capacity], 0 / jne +1F / mov word [capacity], 60h / mov ecx, 300h / mov edx, 8 / call alloc /
//   mov [data], rax / mov word [count], 60h
static const char* kPatInitMerge =
    "66 83 3D ?? ?? ?? ?? 00 75 1F 66 C7 05 ?? ?? ?? ?? 60 00 B9 00 03 00 00 BA 08 00 00 00 E8 ?? ?? ?? ?? "
    "48 89 05 ?? ?? ?? ?? 66 C7 05 ?? ?? ?? ?? 60 00";
// RemoveRadioStationList: mov word [capacity], 60h / mov ecx, 300h / mov edx, 8 / call alloc / mov [data], rax /
//   jmp back to "mov word [count], 60h"
static const char* kPatRemove =
    "66 C7 05 ?? ?? ?? ?? 60 00 B9 00 03 00 00 BA 08 00 00 00 E8 ?? ?? ?? ?? 48 89 05 ?? ?? ?? ?? E9";

static bool FindPatches(std::vector<Patch>& out) {
    uint8_t *data = nullptr, *count = nullptr, *cap = nullptr;
    bool ok = true;
    auto same = [&](uint8_t* d, uint8_t* n, uint8_t* c) {
        if (!data) { data = d; count = n; cap = c; }
        if (d != data || n != count || c != cap || n != d + 8 || c != d + 10) ok = false;
    };
    auto a = FindAll(kPatInitMerge);
    Log("InitClass/MergeRadioStationList sites: %zu (want 2)\n", a.size());
    if (a.size() != 2) return false;
    for (auto p : a) {
        same(Rip(p + 34, 7, 3), Rip(p + 41, 9, 3), Rip(p + 10, 9, 3));
        out.push_back({ p + 17, 2, 0x60, kNewMax });
        out.push_back({ p + 20, 4, 0x300, kNewMax * 8u });
        out.push_back({ p + 48, 2, 0x60, kNewMax });
    }
    auto r = FindAll(kPatRemove);
    Log("RemoveRadioStationList sites: %zu (want 1)\n", r.size());
    if (r.size() != 1) return false;
    uint8_t* p = r[0];
    uint8_t* back = Rip(p + 31, 5, 1);
    static const uint8_t kSetCount[] = { 0x66, 0xC7, 0x05 };
    if (memcmp(back, kSetCount, 3) || back[7] != 0x60 || back[8] != 0) { Log("jump target is not 'mov word [count], 60h'\n"); return false; }
    same(Rip(p + 24, 7, 3), Rip(back, 9, 3), Rip(p, 9, 3));
    out.push_back({ p + 7, 2, 0x60, kNewMax });
    out.push_back({ p + 10, 4, 0x300, kNewMax * 8u });
    out.push_back({ back + 7, 2, 0x60, kNewMax });
    if (!ok) { Log("the sites do not all point at one station array\n"); return false; }
    return true;
}

static void Init(uint8_t* base, size_t imageSize, bool apply) {
    (void)imageSize;
    auto nt = (IMAGE_NT_HEADERS64*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        uint32_t off = apply ? sec->VirtualAddress : sec->PointerToRawData;
        uint32_t size = apply ? (sec->Misc.VirtualSize ? sec->Misc.VirtualSize : sec->SizeOfRawData) : sec->SizeOfRawData;
        g_exec.push_back({ base + off, base + off + size });
    }
    std::vector<Patch> patches;
    if (!FindPatches(patches)) { Log("NOT PATCHED: the station limit stays at 96\n"); return; }
    for (auto& pt : patches) {
        uint32_t cur = pt.size == 2 ? *(uint16_t*)pt.at : *(uint32_t*)pt.at;
        if (cur != pt.from) { Log("unexpected value %X at +%llX, NOT PATCHED\n", cur, (unsigned long long)(pt.at - base)); return; }
    }
    for (auto& pt : patches) {
        Log("  +%llX: %X -> %X%s\n", (unsigned long long)(pt.at - base), pt.from, pt.to, apply ? "" : " (test, not written)");
        if (!apply) continue;
        DWORD old;
        VirtualProtect(pt.at, pt.size, PAGE_EXECUTE_READWRITE, &old);
        if (pt.size == 2) *(uint16_t*)pt.at = (uint16_t)pt.to; else *(uint32_t*)pt.at = pt.to;
        VirtualProtect(pt.at, pt.size, old, &old);
        FlushInstructionCache(GetCurrentProcess(), pt.at, pt.size);
    }
    Log("radio station limit 96 -> %u (%zu immediates)\n", kNewMax, patches.size());
}

#ifdef SITETEST
int main(int argc, char** argv) {
    if (argc < 2) { printf("usage: %s <decrypted GTA5_Enhanced.exe dump>\n", argv[0]); return 2; }
    FILE* f = nullptr;
    fopen_s(&f, argv[1], "rb");
    if (!f) { printf("cannot open %s\n", argv[1]); return 2; }
    std::vector<uint8_t> buf;
    fseek(f, 0, SEEK_END); buf.resize(ftell(f)); fseek(f, 0, SEEK_SET);
    fread(buf.data(), 1, buf.size(), f);
    fclose(f);
    // file layout: rip targets in other sections come out shifted, but all sites shift the same way
    Init(buf.data(), buf.size(), false);
    return 0;
}
#else
BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        GetModuleFileNameA(self, g_dir, MAX_PATH);
        if (char* slash = strrchr(g_dir, '\\')) slash[1] = 0; else g_dir[0] = 0;
        Init((uint8_t*)GetModuleHandleW(nullptr), 0, true);
    }
    return TRUE;
}
#endif
