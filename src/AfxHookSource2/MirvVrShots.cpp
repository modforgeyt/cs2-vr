#include "stdafx.h"

#include <windows.h>

#include "MirvVrShots.h"

#include "../deps/release/Detours/src/detours.h"
#include "../shared/AfxConsole.h"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace MirvVrShots {

using namespace AfxVrBarrel;

namespace {

// CS2's own words in that function, for the moments when something in it goes wrong, and for a log
// of shots that it can write. The last one is by way of the open project CS2_VibeSignatures (MIT).
const char * const kTexts[] = {
    "FX_FireBullets: GetCSWeaponDataFromItem failed for weapon %s\n",
    "FX_FireBullets: GetItemDefinition failed\n",
    "FX_FireBullets: GetWeaponEconDataFromItem failed for weapon %s\n",
    "FireBullets @ %10f [ %s ]: inaccuracy=%f  spread=%f  max dispersion=%f  mode=%2i  vel=%10f  seed=%3i  %s\n",
};
const int kTextCount = 4;

// How much of it can be read, up to the end of a page: a number is not always an address.
int ReadSome(uint64_t from, void * to, int size) {
    if (from < 0x10000 || from > 0x7fffffff0000ull) return 0;
    SIZE_T got = 0;
    if (ReadProcessMemory(GetCurrentProcess(), (const void *)from, to, (SIZE_T)size, &got) && got == (SIZE_T)size) return size;
    const int rest = (int)(0x1000 - (from & 0xfff));
    return rest < size && ReadProcessMemory(GetCurrentProcess(), (const void *)from, to, (SIZE_T)rest, &got) && got == (SIZE_T)rest ? rest : 0;
}

struct Part { const unsigned char * at; size_t size; bool code; };

std::vector<Part> PartsOf(void * module) {
    std::vector<Part> parts;
    const unsigned char * base = (const unsigned char *)module;
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    if (!base || sizeof(dos) != (size_t)ReadSome((uint64_t)base, &dos, sizeof(dos)) || IMAGE_DOS_SIGNATURE != dos.e_magic
        || sizeof(nt) != (size_t)ReadSome((uint64_t)base + dos.e_lfanew, &nt, sizeof(nt)) || IMAGE_NT_SIGNATURE != nt.Signature) return parts;
    const uint64_t first = (uint64_t)base + dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections && i < 96; i++) {
        IMAGE_SECTION_HEADER s;
        if (sizeof(s) != (size_t)ReadSome(first + i * sizeof(s), &s, sizeof(s))) break;
        const bool code = 0 != (s.Characteristics & IMAGE_SCN_MEM_EXECUTE);
        if (!(s.Characteristics & IMAGE_SCN_MEM_READ) || !s.Misc.VirtualSize || (!code && (s.Characteristics & IMAGE_SCN_MEM_WRITE))) continue;
        // Only what is really there, from end to end.
        const Part part = { base + s.VirtualAddress, s.Misc.VirtualSize, code };
        for (const unsigned char * at = part.at; at < part.at + part.size;) {
            MEMORY_BASIC_INFORMATION is = {};
            if (!VirtualQuery(at, &is, sizeof(is)) || MEM_COMMIT != is.State || (is.Protect & (PAGE_NOACCESS | PAGE_GUARD))) { at = nullptr; break; }
            const unsigned char * next = (const unsigned char *)is.BaseAddress + is.RegionSize;
            if (next >= part.at + part.size) { parts.push_back(part); break; }
            at = next;
        }
    }
    return parts;
}

// The start of the whole function that this piece of code belongs to: a part of it that is seldom
// needed can lie somewhere else in the file.
const unsigned char * WholeFunction(const unsigned char * at) {
    DWORD64 image = 0;
    const RUNTIME_FUNCTION * entry = RtlLookupFunctionEntry((DWORD64)at, &image, nullptr);
    for (int i = 0; entry && i < 32; i++) {
        unsigned char info[4];
        if (sizeof(info) != (size_t)ReadSome(image + entry->UnwindData, info, sizeof(info))) return nullptr;
        if (!((info[0] >> 3) & UNW_FLAG_CHAININFO)) return (const unsigned char *)(image + entry->BeginAddress);
        entry = (const RUNTIME_FUNCTION *)(image + entry->UnwindData + 4 + 2 * ((info[2] + 1) & ~1));
        RUNTIME_FUNCTION there;
        if (sizeof(there) != (size_t)ReadSome((uint64_t)entry, &there, sizeof(there))) return nullptr;
    }
    return nullptr;
}

std::string Hex(const unsigned char * at, int count) {
    unsigned char bytes[64];
    std::string out;
    count = ReadSome((uint64_t)at, bytes, count);
    char text[4];
    for (int i = 0; i < count; i++) { sprintf_s(text, i ? " %02X" : "%02X", bytes[i]); out += text; }
    return out;
}

// --- the code in front ---------------------------------------------------------------------------

// What a function gets: four values in registers, with the first four numbers beside them, and the
// rest on the stack over the caller's address and the room for the four.
struct Values { uint64_t registers[4]; float numbers[4][4]; };

void Look(Values * values, uint64_t * stack);

struct Page {
    unsigned char code[160];
    void * next;
    RUNTIME_FUNCTION entry;
    unsigned char unwind[8];
};

// Shows the values to Look, puts them back as Look has left them, and goes on to `next` as if
// nothing had been in between. It keeps no registers but the ones that values come in.
unsigned char * MakeFront(void *** next) {
    Page * page = (Page *)VirtualAlloc(nullptr, sizeof(Page), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!page) return nullptr;
    std::vector<unsigned char> c;
    const auto put = [&](std::initializer_list<int> bytes) { for (int b : bytes) c.push_back((unsigned char)b); };
    const auto address = [&](const void * at) { uint64_t v = (uint64_t)at; for (int i = 0; i < 8; i++) c.push_back((unsigned char)(v >> (8 * i))); };
    put({ 0x48, 0x81, 0xEC, 0x88, 0, 0, 0 });                                   // sub rsp, 88h
    put({ 0x48, 0x89, 0x4C, 0x24, 0x20,  0x48, 0x89, 0x54, 0x24, 0x28,  0x4C, 0x89, 0x44, 0x24, 0x30,  0x4C, 0x89, 0x4C, 0x24, 0x38 });
    put({ 0x0F, 0x11, 0x44, 0x24, 0x40,  0x0F, 0x11, 0x4C, 0x24, 0x50,  0x0F, 0x11, 0x54, 0x24, 0x60,  0x0F, 0x11, 0x5C, 0x24, 0x70 });
    put({ 0x48, 0x8D, 0x4C, 0x24, 0x20,  0x48, 0x8D, 0x94, 0x24, 0x88, 0, 0, 0 });       // lea rcx, the values; lea rdx, the stack
    put({ 0x48, 0xB8 }); address((const void *)&Look);
    put({ 0xFF, 0xD0 });                                                        // call rax
    put({ 0x48, 0x8B, 0x4C, 0x24, 0x20,  0x48, 0x8B, 0x54, 0x24, 0x28,  0x4C, 0x8B, 0x44, 0x24, 0x30,  0x4C, 0x8B, 0x4C, 0x24, 0x38 });
    put({ 0x0F, 0x10, 0x44, 0x24, 0x40,  0x0F, 0x10, 0x4C, 0x24, 0x50,  0x0F, 0x10, 0x54, 0x24, 0x60,  0x0F, 0x10, 0x5C, 0x24, 0x70 });
    put({ 0x48, 0x81, 0xC4, 0x88, 0, 0, 0 });                                   // add rsp, 88h
    put({ 0x48, 0xB8 }); address(&page->next);
    put({ 0xFF, 0x20 });                                                        // jmp [rax]
    if (c.size() > sizeof(page->code)) { VirtualFree(page, 0, MEM_RELEASE); return nullptr; }
    memcpy(page->code, c.data(), c.size());
    // What Windows needs to know to walk back over it: 88h bytes are taken by the first seven.
    const unsigned char unwind[8] = { 1, 7, 2, 0, 7, 0x01, 0x11, 0 };
    memcpy(page->unwind, unwind, sizeof(unwind));
    page->entry.BeginAddress = 0;
    page->entry.EndAddress = (DWORD)c.size();
    page->entry.UnwindData = (DWORD)offsetof(Page, unwind);
    *next = &page->next;
    return page->code;
}

// Once `next` is in it, it is code and nothing else.
bool Seal(unsigned char * front) {
    Page * page = (Page *)front;
    DWORD was = 0;
    if (!VirtualProtect(page, sizeof(Page), PAGE_EXECUTE_READ, &was)) return false;
    FlushInstructionCache(GetCurrentProcess(), page, sizeof(Page));
    RtlAddFunctionTable(&page->entry, 1, (DWORD64)page);
    return true;
}

// --- what is known -------------------------------------------------------------------------------

std::mutex g_Mutex;                      // the engine asks and shoots on one thread, but that is its own affair
Now g_Now;
std::atomic<int> g_State(kIdle);
std::atomic<unsigned> g_Moved(0);
Learner g_Learner;
Slot g_Place, g_Way;
int g_Tries = 0, g_Doubts = 0, g_Lines = 60;
unsigned char g_Own[64][512];            // copies that CS2 reads in place of its own
unsigned g_OwnNext = 0;

std::atomic<bool> g_Found(false);        // the search is over
void * g_Function = nullptr;
std::string g_Say;

const char * NameOf(int slot, char (&text)[24]) {
    if (slot < 4) { static const char * const names[] = { "RCX", "RDX", "R8", "R9" }; return names[slot]; }
    sprintf_s(text, "stack value %i", slot + 1);
    return text;
}

// The first shot, so that a log says what the call looks like. No addresses, only what they are.
void Describe(const uint64_t values[kSlots], const Values & registers) {
    std::string line;
    for (int i = 0; i < kSlots; i++) {
        char some[4], name[24], text[64];
        const uint64_t v = values[i];
        if (v < 0x10000) sprintf_s(text, "%s %u", NameOf(i, name), (unsigned)v);
        else sprintf_s(text, "%s %s", NameOf(i, name), v == (uint32_t)v ? "32 bits" : 4 == ReadSome(v, some, 4) ? "pointer" : "other");
        line += (i ? ", " : "") + std::string(text);
    }
    advancedfx::Message("AFXVR: shots: CS2's call holds %s; numbers %.3f %.3f %.3f %.3f\n", line.c_str(),
        registers.numbers[0][0], registers.numbers[1][0], registers.numbers[2][0], registers.numbers[3][0]);
}

bool Read3(uint64_t from, Place3 & out) { return sizeof(out) == (size_t)ReadSome(from, &out, sizeof(out)); }

// One call of CS2's function, before it runs. Nothing in here may go wrong for CS2: whatever is
// read is read by way of Windows, and all that is ever written is one of the call's own values.
void Look(Values * values, uint64_t * stack) {
    const int state = g_State.load();
    if (kLooking != state && kClear != state) return;
    std::lock_guard<std::mutex> lock(g_Mutex);
    uint64_t all[kSlots];
    for (int i = 0; i < kSlots; i++) all[i] = i < 4 ? values->registers[i] : 0;
    if (sizeof(uint64_t) * (kSlots - 4) != (size_t)ReadSome((uint64_t)(stack + 5), all + 4, sizeof(uint64_t) * (kSlots - 4))) return;

    if (kLooking == state) {
        if (!g_Now.wanted || !g_Now.calm) return;
        static unsigned char blocks[kSlots][kBlock];
        int have[kSlots];
        for (int i = 0; i < kSlots; i++) have[i] = ReadSome(all[i], blocks[i], kBlock);
        const bool fits = g_Learner.Add(blocks, have, g_Now.eyes, g_Now.pitch, g_Now.yaw);
        if (g_Learner.afresh > 6) {
            advancedfx::Message("AFXVR: shots: nothing in CS2's call is the eyes and the aim every time, so your own tracers and bullet holes start at your eyes.\n");
            g_State = kUnclear;
            return;
        }
        if (!fits) return;
        if (0 == g_Tries++) Describe(all, *values);
        Slot some;
        if (g_Learner.Clear(g_Place, g_Way)) {
            char one[24], two[24];
            advancedfx::Message("AFXVR: shots: clear after %i: the place is %s and the direction %s, %i bytes on. Your own shots are drawn from the barrel now.\n", g_Tries, NameOf(g_Place.index, one), NameOf(g_Way.index, two), g_Way.offset);
            g_State = kClear;
        } else if (g_Tries >= Learner::kGiveUp) {
            char one[24];
            const bool only = Learner::Only(g_Learner.start, some);
            advancedfx::Message("AFXVR: shots: not clear after %i shots (%s %s), so your own tracers and bullet holes start at your eyes.\n", g_Tries, only ? "the place would be" : "more than one place fits", only ? NameOf(some.index, one) : "");
            g_State = kUnclear;
        }
        return;
    }

    if (!g_Now.along) return;
    Place3 from, way, to;
    if (!Read3(all[g_Place.index] + g_Place.offset, from) || !Read3(all[g_Way.index] + g_Way.offset, way)) return;
    if (Apart(from, g_Now.eyes) > 14.0f) return;                          // somebody else's
    // The kick of a long burst is in it, so it is not held against the aim closely.
    const bool angles = fabsf(sqrtf(way.x * way.x + way.y * way.y + way.z * way.z) - 1.0f) > 0.01f;
    const float yaw = angles ? way.y : atan2f(way.y, way.x) * 57.2957795f;
    if (fabsf(Turn(yaw - g_Now.yaw)) > 30.0f || !AtTheBarrel(from, g_Now.barrel, to)) {
        if (++g_Doubts >= 12) { g_State = kUnclear; advancedfx::Message("AFXVR: shots: what CS2's call holds has changed, so your own tracers and bullet holes start at your eyes again.\n"); }
        return;
    }
    // A copy of ours is what CS2 is given: its own stays as it was, for all else that looks at it.
    unsigned char * own = g_Own[g_OwnNext++ % 64];
    if (ReadSome(all[g_Place.index], own, sizeof(g_Own[0])) < (int)sizeof(to)) return;
    memcpy(own, &to, sizeof(to));
    if (g_Place.index < 4) values->registers[g_Place.index] = (uint64_t)own;
    else stack[1 + g_Place.index] = (uint64_t)own;                        // the fifth value is the sixth thing on the stack
    if (g_Doubts > 0) g_Doubts--;
    g_Moved++;
    if (g_Lines > 0) {
        g_Lines--;
        advancedfx::Message("AFXVR: shots: drawn from the barrel, %.1f %.1f %.1f from the eyes\n", g_Now.barrel[0], g_Now.barrel[1], g_Now.barrel[2]);
    }
}

void Search(void * module) {
    g_Function = Find(module, g_Say);
    g_Found = true;
}

bool Hook(void * function) {
    void ** next = nullptr;
    unsigned char * front = MakeFront(&next);
    if (!front) return false;
    void * target = function;
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    // Where the original goes on is written into the page before the page becomes code.
    PDETOUR_TRAMPOLINE trampoline = nullptr;
    LONG error = DetourAttachEx(&target, front, &trampoline, nullptr, nullptr);
    if (NO_ERROR == error && trampoline) { *next = (void *)trampoline; if (!Seal(front)) error = ERROR_ACCESS_DENIED; }
    else if (NO_ERROR == error) error = ERROR_INVALID_FUNCTION;
    if (NO_ERROR != error) { DetourTransactionAbort(); return false; }
    return NO_ERROR == DetourTransactionCommit();
}

} // namespace

void * Find(void * module, std::string & say) {
    const std::vector<Part> parts = PartsOf(module);
    const unsigned char * texts[kTextCount] = {};
    for (const Part & p : parts) {
        if (p.code) continue;
        for (int i = 0; i < kTextCount; i++) {
            const size_t size = strlen(kTexts[i]) + 1;
            for (const unsigned char * at = p.at, * end = p.at + p.size; !texts[i] && at + size <= end;) {
                at = (const unsigned char *)memchr(at, kTexts[i][0], (size_t)(end - at) - size + 1);
                if (!at) break;
                if (0 == memcmp(at, kTexts[i], size)) texts[i] = at;
                at++;
            }
        }
    }
    // Which function has the address of each: lea register, [rip + distance].
    std::vector<const unsigned char *> functions[kTextCount];
    for (const Part & p : parts) {
        if (!p.code || p.size < 8) continue;
        const unsigned char * const last = p.at + p.size - 6;
        for (const unsigned char * at = p.at + 1; at < last; at++) {
            at = (const unsigned char *)memchr(at, 0x8D, (size_t)(last - at));
            if (!at) break;
            if ((at[-1] & 0xFB) != 0x48 || (at[1] & 0xC7) != 0x05) continue;
            int32_t distance;
            memcpy(&distance, at + 2, sizeof(distance));
            const unsigned char * to = at + 6 + distance;
            for (int i = 0; i < kTextCount; i++) if (texts[i] && to == texts[i]) {
                const unsigned char * whole = WholeFunction(at);
                bool has = !whole;
                for (const unsigned char * f : functions[i]) has = has || f == whole;
                if (!has) functions[i].push_back(whole);
            }
        }
    }
    int found = 0, used = 0;
    const unsigned char * best = nullptr;
    int most = 0;
    bool same = false;
    for (int i = 0; i < kTextCount; i++) {
        found += nullptr != texts[i];
        used += !functions[i].empty();
        for (const unsigned char * f : functions[i]) {
            int with = 0;
            for (int k = 0; k < kTextCount; k++) for (const unsigned char * o : functions[k]) with += o == f;
            if (with > most) { most = with; best = f; same = false; }
            else if (with == most && f != best) same = true;
        }
    }
    char text[160];
    sprintf_s(text, "%i of %i texts there, %i used, %i by one function", found, kTextCount, used, most);
    say = text;
    if (most < 2 || same || !best) return nullptr;
    sprintf_s(text, "; it is at 0x%llX and begins with ", (unsigned long long)(best - (const unsigned char *)module));
    say += text + Hex(best, 32);
    return (void *)best;
}

void * InFront(void * target) {
    void ** next = nullptr;
    unsigned char * front = MakeFront(&next);
    if (!front) return nullptr;
    *next = target;
    return Seal(front) ? front : nullptr;
}

State Get() { return (State)g_State.load(); }
unsigned Moved() { return g_Moved.load(); }

void Tell(const Now & now) {
    { std::lock_guard<std::mutex> lock(g_Mutex); g_Now = now; }
    if (kIdle == g_State && now.wanted) {
        // Reading all of a file that size takes a while, so not while a frame waits for it.
        HMODULE client = GetModuleHandleW(L"client.dll");
        if (!client) return;
        g_State = kSearching;
        std::thread(Search, (void *)client).detach();
    } else if (kSearching == g_State && g_Found) {
        const bool hooked = g_Function && Hook(g_Function);
        advancedfx::Message("AFXVR: shots: in CS2's client.dll, %s%s\n", g_Say.c_str(),
            hooked ? "" : g_Function ? ". It could not be caught, so your own tracers and bullet holes start at your eyes" : ". So your own tracers and bullet holes start at your eyes");
        g_State = hooked ? kLooking : kMissing;
    }
}

} // namespace MirvVrShots
