// More Save Slots (vanilla): proxy dinput8.dll, 3 save files per menu slot.
// Copyright (C) 2026 MaflaTV. GPL-2.0.
//
// The game imports dinput8.dll, so this DLL placed next to isaac-ng.exe is loaded by the game without
// REPENTOGON. It forwards DirectInput8Create to the system DLL and redirects the "slot N" save files
// (digit right before the extension) to slot N + 3 * variant, where the variant of each slot (0-2) comes
// from more_save_slots.ini next to the exe:
//   [MoreSaveSlots]
//   Slot1=0
//   Slot2=2
//   Slot3=0
#include <windows.h>
#include <GL/gl.h>
#include <xinput.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdarg>
#include <cwctype>
#include <ctime>
#include <set>
#include "font.h"
#include <map>
#include <vector>
#include <string>

// Read by the installer without loading the DLL. SupportedExe: PE TimeDateStamp (hex) of each
// isaac-ng.exe build the engine offsets below were verified on, comma separated.
extern "C" __declspec(dllexport) const char* MoreSaveSlotsVersion = "2.0.1";
extern "C" __declspec(dllexport) const char* MoreSaveSlotsSupportedExe = "6B0775BF,6B2C6AB9";  // v1.9.7.20, v1.9.7.21

namespace {

constexpr int kSlots = 3, kVariants = 3;
int g_variant[kSlots] = { 0, 0, 0 };
std::string g_dir;  // folder of this DLL (the game folder), with trailing '\\'
CRITICAL_SECTION g_cs;

void Log(const char* fmt, ...) {
	FILE* f = nullptr;
	if (fopen_s(&f, (g_dir + "more_save_slots.log").c_str(), "a") != 0 || !f) return;
	time_t now = time(nullptr);
	tm local{};
	localtime_s(&local, &now);
	fprintf(f, "[%02d:%02d:%02d] ", local.tm_hour, local.tm_min, local.tm_sec);
	va_list args;
	va_start(args, fmt);
	vfprintf(f, fmt, args);
	va_end(args);
	fputc('\n', f);
	fclose(f);
}

template <class C> C Lower(C c) { return (C)towlower((wint_t)c); }

template <class S>
bool EndsWithI(const S& s, size_t end, const char* suffix) {
	size_t n = strlen(suffix);
	if (end < n) return false;
	for (size_t i = 0; i < n; i++)
		if (Lower(s[end - n + i]) != (typename S::value_type)suffix[i]) return false;
	return true;
}

int g_logged = 0;

// Slot files: persistentgamedataN.dat, gamestateN.dat/.json, rerunstateN.dat/.json (N = 1-3).
template <class S>
bool MapSlotPath(const S& path, S& out) {
	if (path.size() < 8) return false;
	{   // the test-only fake cloud folder keeps the real names: never remap it
		static const char kTag[] = "fake_cloud";
		for (size_t i = 0; i + 10 <= path.size(); i++) {
			size_t k = 0;
			while (k < 10 && (path[i + k] | 0x20) == kTag[k]) k++;
			if (k == 10) return false;
		}
	}
	size_t slash = path.find_last_of((typename S::value_type)'/');
	size_t bslash = path.find_last_of((typename S::value_type)'\\');
	size_t nameStart = 0;
	if (slash != S::npos) nameStart = slash + 1;
	if (bslash != S::npos && bslash + 1 > nameStart) nameStart = bslash + 1;
	size_t dot = path.find_last_of((typename S::value_type)'.');
	if (dot == S::npos || dot <= nameStart + 1) return false;
	const auto digitChar = path[dot - 1];
	if (digitChar < '1' || digitChar > '3') return false;
	const int digit = (int)(digitChar - '0');
	const int shift = g_variant[digit - 1] * kSlots;
	if (shift == 0) return false;
	const bool isDat = EndsWithI(path, path.size(), ".dat");
	const bool isJson = EndsWithI(path, path.size(), ".json");
	if (!isDat && !isJson) return false;
	const size_t stemEnd = dot - 1;
	const bool match = (isDat && EndsWithI(path, stemEnd, "persistentgamedata")) ||
		EndsWithI(path, stemEnd, "gamestate") || EndsWithI(path, stemEnd, "rerunstate");
	if (!match) return false;
	out = path;
	out[stemEnd] = (typename S::value_type)('0' + digit + shift);
	return true;
}

struct MappedA {
	std::string buf; const char* p;
	explicit MappedA(const char* in) : p(in) { if (in && MapSlotPath(std::string(in), buf)) p = buf.c_str(); }
};
struct MappedW {
	std::wstring buf; const wchar_t* p;
	explicit MappedW(const wchar_t* in) : p(in) { if (in && MapSlotPath(std::wstring(in), buf)) p = buf.c_str(); }
};

#define REAL(name) decltype(&name) Real_##name = &name
REAL(CreateFileA); REAL(CreateFileW);
REAL(DeleteFileA); REAL(DeleteFileW);
REAL(MoveFileExA); REAL(MoveFileExW);
REAL(CopyFileA); REAL(CopyFileW);
REAL(GetFileAttributesA); REAL(GetFileAttributesW);
REAL(GetFileAttributesExA); REAL(GetFileAttributesExW);
REAL(FindFirstFileA); REAL(FindFirstFileW);
REAL(FindFirstFileExA); REAL(FindFirstFileExW);

void LogMap(const char* api, const MappedA& m, const char* orig) {
	if (m.p != orig && g_logged < 60) { g_logged++; Log("%s: %s -> %s", api, orig, m.p); }
}
void LogMapW(const char* api, const MappedW& m, const wchar_t* orig) {
	if (m.p != orig && g_logged < 60) { g_logged++; Log("%s: %ls -> %ls", api, orig, m.p); }
}

HANDLE WINAPI Hook_CreateFileA(LPCSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t) { MappedA m(p); LogMap("CreateFileA", m, p); return Real_CreateFileA(m.p, a, s, sa, c, f, t); }
HANDLE WINAPI Hook_CreateFileW(LPCWSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t) { MappedW m(p); LogMapW("CreateFileW", m, p); return Real_CreateFileW(m.p, a, s, sa, c, f, t); }
BOOL WINAPI Hook_DeleteFileA(LPCSTR p) { MappedA m(p); LogMap("DeleteFileA", m, p); return Real_DeleteFileA(m.p); }
BOOL WINAPI Hook_DeleteFileW(LPCWSTR p) { MappedW m(p); LogMapW("DeleteFileW", m, p); return Real_DeleteFileW(m.p); }
BOOL WINAPI Hook_MoveFileExA(LPCSTR a, LPCSTR b, DWORD f) { MappedA ma(a), mb(b); return Real_MoveFileExA(ma.p, mb.p, f); }
BOOL WINAPI Hook_MoveFileExW(LPCWSTR a, LPCWSTR b, DWORD f) { MappedW ma(a), mb(b); return Real_MoveFileExW(ma.p, mb.p, f); }
BOOL WINAPI Hook_CopyFileA(LPCSTR a, LPCSTR b, BOOL f) { MappedA ma(a), mb(b); return Real_CopyFileA(ma.p, mb.p, f); }
BOOL WINAPI Hook_CopyFileW(LPCWSTR a, LPCWSTR b, BOOL f) { MappedW ma(a), mb(b); return Real_CopyFileW(ma.p, mb.p, f); }
DWORD WINAPI Hook_GetFileAttributesA(LPCSTR p) { MappedA m(p); return Real_GetFileAttributesA(m.p); }
DWORD WINAPI Hook_GetFileAttributesW(LPCWSTR p) { MappedW m(p); return Real_GetFileAttributesW(m.p); }
BOOL WINAPI Hook_GetFileAttributesExA(LPCSTR p, GET_FILEEX_INFO_LEVELS l, LPVOID i) { MappedA m(p); return Real_GetFileAttributesExA(m.p, l, i); }
BOOL WINAPI Hook_GetFileAttributesExW(LPCWSTR p, GET_FILEEX_INFO_LEVELS l, LPVOID i) { MappedW m(p); return Real_GetFileAttributesExW(m.p, l, i); }
HANDLE WINAPI Hook_FindFirstFileA(LPCSTR p, LPWIN32_FIND_DATAA d) { MappedA m(p); return Real_FindFirstFileA(m.p, d); }
HANDLE WINAPI Hook_FindFirstFileW(LPCWSTR p, LPWIN32_FIND_DATAW d) { MappedW m(p); return Real_FindFirstFileW(m.p, d); }
HANDLE WINAPI Hook_FindFirstFileExA(LPCSTR p, FINDEX_INFO_LEVELS l, LPVOID d, FINDEX_SEARCH_OPS o, LPVOID f, DWORD x) { MappedA m(p); return Real_FindFirstFileExA(m.p, l, d, o, f, x); }
HANDLE WINAPI Hook_FindFirstFileExW(LPCWSTR p, FINDEX_INFO_LEVELS l, LPVOID d, FINDEX_SEARCH_OPS o, LPVOID f, DWORD x) { MappedW m(p); return Real_FindFirstFileExW(m.p, l, d, o, f, x); }

struct ApiHook { const char* name; void* hook; void** real; void* targets[2]; };
#define API(n) { #n, (void*)&Hook_##n, (void**)&Real_##n, { nullptr, nullptr } }
ApiHook g_apis[] = {
	API(CreateFileA), API(CreateFileW), API(DeleteFileA), API(DeleteFileW),
	API(MoveFileExA), API(MoveFileExW), API(CopyFileA), API(CopyFileW),
	API(GetFileAttributesA), API(GetFileAttributesW), API(GetFileAttributesExA), API(GetFileAttributesExW),
	API(FindFirstFileA), API(FindFirstFileW), API(FindFirstFileExA), API(FindFirstFileExW),
};

void ResolveApis() {
	HMODULE k32 = GetModuleHandleA("kernel32.dll");
	HMODULE kb = GetModuleHandleA("kernelbase.dll");
	for (ApiHook& a : g_apis) {
		a.targets[0] = k32 ? (void*)GetProcAddress(k32, a.name) : nullptr;
		a.targets[1] = kb ? (void*)GetProcAddress(kb, a.name) : nullptr;
		*a.real = a.targets[1] ? a.targets[1] : a.targets[0];
	}
}

int PatchModuleIat(HMODULE module) {
	auto base = (BYTE*)module;
	auto dos = (IMAGE_DOS_HEADER*)base;
	if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
	auto nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
	auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if (!dir.VirtualAddress) return 0;
	int patched = 0;
	for (auto imp = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); imp->Name; imp++) {
		for (auto thunk = (IMAGE_THUNK_DATA*)(base + imp->FirstThunk); thunk->u1.Function; thunk++) {
			void* fn = (void*)thunk->u1.Function;
			for (ApiHook& a : g_apis) {
				if (fn != a.targets[0] && fn != a.targets[1]) continue;
				DWORD old;
				if (VirtualProtect(&thunk->u1.Function, sizeof(void*), PAGE_READWRITE, &old)) {
					thunk->u1.Function = (DWORD_PTR)a.hook;
					VirtualProtect(&thunk->u1.Function, sizeof(void*), old, &old);
					patched++;
				}
				break;
			}
		}
	}
	return patched;
}

// Only the game's own modules and the C/C++ runtimes. Never Steam, never the system.
bool IsGameModule(const wchar_t* n) {
	static const wchar_t* names[] = { L"isaac-ng.exe", L"ucrtbase.dll", L"msvcp140.dll", L"msvcp140_1.dll", L"msvcp140_2.dll" };
	for (const wchar_t* x : names)
		if (!_wcsicmp(n, x)) return true;
	return false;
}

// The exe's own thunks may be bound after this DLL loads, so this is repeated (idempotent: an entry that
// already points to a hook is not a kernel32 address any more).
void PatchAllModules() {
	EnterCriticalSection(&g_cs);
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
	if (snap != INVALID_HANDLE_VALUE) {
		MODULEENTRY32W me{};
		me.dwSize = sizeof(me);
		for (BOOL ok = Module32FirstW(snap, &me); ok; ok = Module32NextW(snap, &me)) {
			if (!IsGameModule(me.szModule)) continue;
			int count = PatchModuleIat(me.hModule);
			if (count) Log("File redirect installed in %ls (%d imports)", me.szModule, count);
		}
		CloseHandle(snap);
	}
	LeaveCriticalSection(&g_cs);
}

#ifdef MSS_TEST
// Test builds only: ini Off=1 (no redirect, no hooks), Dump=1, FakeCloud=1, TestUnsupported=1.
bool g_dump = false, g_off = false, g_testUnsupported = false;
#endif
bool g_active = false;          // version supported and every hook target found
DWORD g_toastUntil = 0;         // "not supported" notice on screen until this tick

#ifdef MSS_TEST
// Diagnostic (ini Dump=1): writes the loaded isaac-ng.exe image to dump_isaac.bin so the
// engine can be analysed offline (the on-disk exe is wrapped by Steam's .bind section).
void DumpImage() {
	HMODULE mod = GetModuleHandleA(nullptr);
	auto dos = (PIMAGE_DOS_HEADER)mod;
	auto nt = (PIMAGE_NT_HEADERS)((BYTE*)mod + dos->e_lfanew);
	const DWORD size = nt->OptionalHeader.SizeOfImage;
	FILE* f = nullptr;
	if (fopen_s(&f, (g_dir + "dump_isaac.bin").c_str(), "wb") != 0 || !f) return;
	std::vector<BYTE> zero(0x1000, 0);
	for (DWORD off = 0; off < size; off += 0x1000) {
		MEMORY_BASIC_INFORMATION mbi{};
		bool ok = VirtualQuery((BYTE*)mod + off, &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT &&
			!(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD));
		fwrite(ok ? (BYTE*)mod + off : zero.data(), 1, 0x1000, f);
	}
	fclose(f);
	Log("Image dump: base %p size 0x%X", (void*)mod, size);
}
#endif


// ---------------------------------------------------------------- engine discovery (phase 2)
// The engine has no symbols and Steam's wrapper hides the code on disk, so everything is
// found in memory by anchors that survive recompilation: text strings and the code shapes
// around them. If any anchor fails the mod does nothing (g_engine.ok stays false).
struct Engine {
	bool ok = false;
	BYTE* text = nullptr; size_t textSize = 0;
	BYTE* rdata = nullptr; size_t rdataSize = 0;
	BYTE* setSaveSlot = nullptr;      // Manager::SetSaveSlot(int)  thiscall, ret 4
	BYTE** managerPtr = nullptr;      // address of the global Manager* (slot owner)
	DWORD cloudFlagOffset = 0;        // byte inside Manager: Steam Cloud usable
	DWORD currentSlotOffset = 0;      // int inside Manager: current save slot
	BYTE* menuUpdate = nullptr;       // Menu_Save::Update  (thiscall, no args)
	BYTE* menuReset = nullptr;        // Menu_Save::Reset   (thiscall, no args)
	BYTE* optionsSave = nullptr;      // OptionsConfig::Save (thiscall, no args): writes options.ini
} g_engine;

BYTE* FindBytes(BYTE* from, size_t size, const BYTE* pat, size_t n) {
	for (size_t i = 0; i + n <= size; i++)
		if (from[i] == pat[0] && memcmp(from + i, pat, n) == 0) return from + i;
	return nullptr;
}

bool InRange(BYTE* p, BYTE* base, size_t size) { return p >= base && p < base + size; }

void DiscoverEngine() {
	HMODULE mod = GetModuleHandleA(nullptr);
	auto dos = (PIMAGE_DOS_HEADER)mod;
	auto nt = (PIMAGE_NT_HEADERS)((BYTE*)mod + dos->e_lfanew);
	auto sec = IMAGE_FIRST_SECTION(nt);
	for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
		char name[9] = {};
		memcpy(name, sec[i].Name, 8);
		if (!strcmp(name, ".text")) { g_engine.text = (BYTE*)mod + sec[i].VirtualAddress; g_engine.textSize = sec[i].Misc.VirtualSize; }
		if (!strcmp(name, ".rdata")) { g_engine.rdata = (BYTE*)mod + sec[i].VirtualAddress; g_engine.rdataSize = sec[i].Misc.VirtualSize; }
	}
	if (!g_engine.text || !g_engine.rdata) { Log("Engine: sections not found"); return; }

	// 1. SetSaveSlot = the function that logs "Loading PersistentData %d from SteamCloud!"
	static const char kAnchor[] = "Loading PersistentData %d from SteamCloud!";
	BYTE* str = FindBytes(g_engine.rdata, g_engine.rdataSize, (const BYTE*)kAnchor, sizeof(kAnchor) - 1);
	if (!str) { Log("Engine: anchor string not found"); return; }
	BYTE push[5] = { 0x68 };
	*(DWORD*)(push + 1) = (DWORD)(uintptr_t)str;
	BYTE* use = FindBytes(g_engine.text, g_engine.textSize, push, 5);
	if (!use) { Log("Engine: anchor string has no reference"); return; }
	BYTE* fn = nullptr;  // walk back to "push ebp; mov ebp,esp; push -1" (SEH prologue)
	for (BYTE* q = use; q > use - 0x400 && q > g_engine.text; q--)
		if (q[0] == 0x55 && q[1] == 0x8B && q[2] == 0xEC && q[3] == 0x6A && q[4] == 0xFF) { fn = q; break; }
	if (!fn) { Log("Engine: SetSaveSlot prologue not found"); return; }
	g_engine.setSaveSlot = fn;

	// 2. The Steam Cloud flag: "cmp byte ptr [reg+imm32], 0" (80 B8..BF imm32 00) before the anchor
	for (BYTE* q = fn; q < use; q++)
		if (q[0] == 0x80 && (q[1] & 0xF8) == 0xB8 && q[6] == 0x00 && q[7] == 0x0F) { g_engine.cloudFlagOffset = *(DWORD*)(q + 2); break; }

	// 3. Manager global: callers do "mov ecx,[global]; ... call SetSaveSlot"; take the most common global.
	std::map<DWORD, int> votes;
	for (BYTE* q = g_engine.text; q + 5 < g_engine.text + g_engine.textSize; q++) {
		if (*q != 0xE8) continue;
		if (q + 5 + *(int*)(q + 1) != fn) continue;
		for (BYTE* b = q - 1; b > q - 16; b--)
			if (b[0] == 0x8B && b[1] == 0x0D) { votes[*(DWORD*)(b + 2)]++; break; }
	}
	DWORD best = 0; int bestN = 0;
	for (auto& kv : votes) if (kv.second > bestN) { best = kv.first; bestN = kv.second; }
	g_engine.managerPtr = (BYTE**)(uintptr_t)best;

	// 4. current slot field: first "mov ecx,[ebx+imm8]" right after the caller sets up the restore value
	//    (offset found by a read-only convention: Manager+0x10 in 1.9.7.20, validated at run time)
	g_engine.currentSlotOffset = 0x10;

	// 5. Menu_Save::Update: the function holding "DeleteConfirmationAppear"
	static const char kDel[] = "DeleteConfirmationAppear";
	BYTE* dstr = FindBytes(g_engine.rdata, g_engine.rdataSize, (const BYTE*)kDel, sizeof(kDel) - 1);
	if (dstr) {
		BYTE p2[5] = { 0x68 };
		*(DWORD*)(p2 + 1) = (DWORD)(uintptr_t)dstr;
		BYTE* u = FindBytes(g_engine.text, g_engine.textSize, p2, 5);
		for (BYTE* q = u; u && q > u - 0x800 && q > g_engine.text; q--)
			if (q[0] == 0x55 && q[1] == 0x8B && q[2] == 0xEC && q[3] == 0x6A && q[4] == 0xFF) { g_engine.menuUpdate = q; break; }
	}
	// 6. Menu_Save::Reset: the function with "mov ebx, <table {1,2,3}>" (BB imm32) and prologue push ebp/mov/and esp,-8
	for (BYTE* q = g_engine.text; q + 5 < g_engine.text + g_engine.textSize && !g_engine.menuReset; q++) {
		if (*q != 0xBB) continue;
		BYTE* tbl = (BYTE*)(uintptr_t) * (DWORD*)(q + 1);
		if (!InRange(tbl, g_engine.rdata, g_engine.rdataSize - 12)) continue;
		if (((DWORD*)tbl)[0] != 1 || ((DWORD*)tbl)[1] != 2 || ((DWORD*)tbl)[2] != 3) continue;
		for (BYTE* b = q; b > q - 0x800 && b > g_engine.text; b--)
			if (b[0] == 0x55 && b[1] == 0x8B && b[2] == 0xEC && b[3] == 0x83 && b[4] == 0xE4 && b[5] == 0xF8) { g_engine.menuReset = b; break; }
	}
	// 7. OptionsConfig::Save: the function that formats "SteamCloud=%d" (prologue push ebp/mov/and esp,-64)
	static const char kOpt[] = "SteamCloud=%d\r\n";
	BYTE* ostr = FindBytes(g_engine.rdata, g_engine.rdataSize, (const BYTE*)kOpt, sizeof(kOpt) - 1);
	if (ostr) {
		BYTE p3[5] = { 0x68 };
		*(DWORD*)(p3 + 1) = (DWORD)(uintptr_t)ostr;
		BYTE* u = FindBytes(g_engine.text, g_engine.textSize, p3, 5);
		for (BYTE* q = u; u && q > u - 0x1000 && q > g_engine.text; q--)
			if (q[0] == 0x55 && q[1] == 0x8B && q[2] == 0xEC && q[3] == 0x83 && q[4] == 0xE4 && q[5] == 0xC0) { g_engine.optionsSave = q; break; }
	}

	Log("Engine: Menu_Save::Update=%p Reset=%p OptionsConfig::Save=%p", g_engine.menuUpdate, g_engine.menuReset, g_engine.optionsSave);

	g_engine.ok = g_engine.cloudFlagOffset && bestN >= 3 && g_engine.menuUpdate && g_engine.menuReset && g_engine.optionsSave;
	Log("Engine: SetSaveSlot=%p (base+0x%X), Manager global=%p (%d callers), cloud flag offset=0x%X -> %s",
		fn, (unsigned)(fn - (BYTE*)GetModuleHandleA(nullptr)), (void*)g_engine.managerPtr, bestN,
		g_engine.cloudFlagOffset, g_engine.ok ? "OK" : "FAILED (mod inactive)");
}

// ---------------------------------------------------------------- phase 3: hooks, keys, overlay
BYTE* Detour(BYTE* target, void* hook, int len = 5) {  // len: whole instructions at the start, 5 to 11 bytes
	BYTE* tramp = (BYTE*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if (!tramp) return nullptr;
	memcpy(tramp, target, len);
	tramp[len] = 0xE9;
	*(int*)(tramp + len + 1) = (int)((target + len) - (tramp + len + 5));
	DWORD old = 0;
	VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &old);
	target[0] = 0xE9;
	*(int*)(target + 1) = (int)((BYTE*)hook - (target + 5));
	VirtualProtect(target, 5, old, &old);
	FlushInstructionCache(GetCurrentProcess(), target, 5);
	return tramp;
}

typedef void(__fastcall* ThisCall0)(void*, void*);
typedef void(__fastcall* ThisCall1)(void*, void*, int);
ThisCall1 g_origSetSaveSlot = nullptr;
ThisCall0 g_origMenuUpdate = nullptr;
ThisCall0 g_menuReset = nullptr;
ThisCall0 g_origOptionsSave = nullptr;
const int kOptionsCloudOffset = 0x68;  // OptionsConfig::_enableSteamCloud
BYTE* g_cloudAddr = nullptr;
bool g_cloudKnown = false;
BYTE g_cloudOrig = 0;
volatile DWORD g_menuTick = 0;   // last time Menu_Save::Update ran
volatile int g_menuState = 0, g_menuSel = 0;
int g_keyPrev = 'Q', g_keyNext = 'E';
std::string g_iniPath;

// Variants 2 and 3 live only on this PC: Steam Cloud is switched off while one of them is loaded.
void __fastcall HookSetSaveSlot(void* mgr, void* edx, int slot) {
	BYTE* flag = (BYTE*)mgr + g_engine.cloudFlagOffset;
	if (!g_cloudKnown) { g_cloudOrig = *flag; g_cloudKnown = true; Log("Steam Cloud flag at first SetSaveSlot: %d", (int)g_cloudOrig); }
	const bool local = slot >= 1 && slot <= kSlots && g_variant[slot - 1] != 0;
	g_cloudAddr = flag;
	*flag = local ? 0 : g_cloudOrig;
	g_origSetSaveSlot(mgr, edx, slot);
}

// The game saves options.ini from the same byte the mod clears: write it with the user's own value.
void __fastcall HookOptionsSave(void* options, void* edx) {
	BYTE* flag = (BYTE*)options + kOptionsCloudOffset;
	const BYTE current = *flag;
	const bool mine = g_cloudKnown && g_cloudAddr == flag;
	if (mine) *flag = g_cloudOrig;
	g_origOptionsSave(options, edx);
	if (mine) *flag = current;
}

bool GameHasFocus() {
	DWORD pid = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &pid);
	return pid == GetCurrentProcessId();
}

// XInput pads (Xbox, and any pad Steam Input presents as one). Loaded at run time: no hard dependency.
typedef DWORD(WINAPI* XInputGetStateFn)(DWORD, XINPUT_STATE*);
XInputGetStateFn g_xinput = nullptr;
volatile bool g_padUsed = false;  // last device touched in the menu: picks the key caps shown

void LoadXInput() {
	for (const char* name : { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" })
		if (HMODULE m = LoadLibraryA(name))
			if ((g_xinput = (XInputGetStateFn)GetProcAddress(m, "XInputGetState")) != nullptr) { Log("Gamepad: %s", name); return; }
	Log("Gamepad: XInput not available");
}

// Buttons of every connected pad, and whether any of them is being used. Asking an empty port is slow, so
// those are only asked again every two seconds.
WORD PadButtons(bool& active) {
	static DWORD retry[4] = {};
	WORD buttons = 0;
	active = false;
	for (DWORD i = 0; g_xinput && i < 4; i++) {
		if (GetTickCount() < retry[i]) continue;
		XINPUT_STATE st{};
		if (g_xinput(i, &st) != ERROR_SUCCESS) { retry[i] = GetTickCount() + 2000; continue; }
		buttons |= st.Gamepad.wButtons;
		if (st.Gamepad.wButtons || abs((int)st.Gamepad.sThumbLX) > 16000 || abs((int)st.Gamepad.sThumbLY) > 16000) active = true;
	}
#ifdef MSS_TEST
	// no pad at hand: F7 / F8 stand in for LB / RB
	if (GetAsyncKeyState(VK_F7) & 0x8000) { buttons |= XINPUT_GAMEPAD_LEFT_SHOULDER; active = true; }
	if (GetAsyncKeyState(VK_F8) & 0x8000) { buttons |= XINPUT_GAMEPAD_RIGHT_SHOULDER; active = true; }
#endif
	return buttons;
}

bool KeyDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

void __fastcall HookMenuUpdate(void* menu, void* edx) {
	g_origMenuUpdate(menu, edx);
	int* m = (int*)menu;
	const bool entering = GetTickCount() - g_menuTick > 200;  // a button already held on entry is not a press
	g_menuTick = GetTickCount();
	g_menuState = m[0];
	g_menuSel = m[1];

	bool padActive = false;
	const WORD pad = PadButtons(padActive);
	const bool focus = GameHasFocus();
	if (focus) {
		if (padActive) g_padUsed = true;
		for (int vk : { g_keyPrev, g_keyNext, VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_RETURN, VK_ESCAPE, VK_SPACE })
			if (KeyDown(vk)) g_padUsed = false;
#ifdef MSS_TEST
		if (KeyDown(VK_F7) || KeyDown(VK_F8)) g_padUsed = true;
#endif
	}

	static bool prevDown[2] = {};
	const bool down[2] = { KeyDown(g_keyPrev) || (pad & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0,
		KeyDown(g_keyNext) || (pad & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0 };
	for (int k = 0; k < 2; k++) {
		const bool pressed = down[k] && !prevDown[k] && !entering;
		prevDown[k] = down[k];
		if (!pressed || !focus || m[0] != 0 || m[1] < 0 || m[1] >= kSlots) continue;
		const int sel = m[1], dir = k == 0 ? -1 : 1;
		g_variant[sel] = (g_variant[sel] + dir + kVariants) % kVariants;
		WritePrivateProfileStringA("MoreSaveSlots", ("Slot" + std::to_string(sel + 1)).c_str(), std::to_string(g_variant[sel]).c_str(), g_iniPath.c_str());
		Log("Slot %d -> file variant %d", sel + 1, g_variant[sel] + 1);
		g_menuReset(menu, nullptr);
		m[1] = sel;
		g_menuState = m[0];
	}
}

// ---- tabs: painted on the CPU, then drawn by the game's own OpenGL context just before each frame is shown
// Software renderer in the game's own style: TeamMeat bitmap font, ink colour and the menu's
// fly sprites, scaled by whole-pixel nearest neighbour like the engine does (base height 270).
struct Canvas {
	int W = 0, H = 0;
	uint32_t* px = nullptr;  // premultiplied BGRA
	void Clear() { memset(px, 0, (size_t)W * H * 4); }
	void Put(int x, int y, int r, int g, int b, int a) {
		if (x < 0 || y < 0 || x >= W || y >= H || a <= 0) return;
		uint32_t& d = px[(size_t)y * W + x];
		const int ia = 255 - a;
		const int dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255, da = d >> 24;
		d = (uint32_t)(((a + da * ia / 255) << 24) | ((r * a / 255 + dr * ia / 255) << 16) | ((g * a / 255 + dg * ia / 255) << 8) | (b * a / 255 + db * ia / 255));
	}
	void Rect(int x0, int y0, int x1, int y1, int r, int g, int b, int a) {
		for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) Put(x, y, r, g, b, a);
	}
	void Sprite(const uint8_t* rgba, int sw, int sh, int cx, int cy, double scale, int alpha) {
		const int dw = (int)(sw * scale), dh = (int)(sh * scale);
		for (int y = 0; y < dh; y++) for (int x = 0; x < dw; x++) {
			const uint8_t* q = rgba + ((size_t)(int)(y / scale) * sw + (int)(x / scale)) * 4;
			Put(cx - dw / 2 + x, cy - dh / 2 + y, q[0], q[1], q[2], q[3] * alpha / 255);
		}
	}
};

font::Font g_font;
volatile bool g_fontReady = false;
DWORD WINAPI LoadFontThread(LPVOID) {
	const char* src = font::Load(g_dir, g_font);
	Log("Font: %s", src ? src : "game font not readable, using a Windows font");
	g_fontReady = true;
	return 0;
}

int TextWidth(const wchar_t* t, double sc) {
	double w = 0;
	for (; *t; t++) w += g_font.glyphs[*t < 128 ? *t : '?'].xa * sc;
	return (int)w;
}
void DrawText12(Canvas& c, const wchar_t* t, int x, int y, double sc, int r, int g, int b) {
	double pen = x;
	for (; *t; t++) {
		const font::Glyph& gl = g_font.glyphs[*t < 128 ? *t : '?'];
		const int dw = (int)(gl.w * sc + 0.5), dh = (int)(gl.h * sc + 0.5);
		const int ox = (int)(pen + gl.xo * sc), oy = y + (int)(gl.yo * sc);
		for (int yy = 0; yy < dh; yy++) for (int xx = 0; xx < dw; xx++) {
			const int a = g_font.alpha[(size_t)(gl.y + (int)(yy / sc)) * font::kAtlasW + gl.x + (int)(xx / sc)];
			if (a) c.Put(ox + xx, oy + yy, r, g, b, a);
		}
		pen += gl.xa * sc;
	}
}
// A paper tab (ink border, paper or ink fill) with its label centred. Returns its width.
int DrawTab(Canvas& c, const wchar_t* label, int x, int bottom, int h, bool active, double u, double ts, int padU) {
	const int b = (int)(u + 0.5), w = TextWidth(label, ts) + 2 * (int)(padU * u);
	const int y0 = bottom - h;
	c.Rect(x + b, y0 + b, x + w + b, bottom + b, 90, 80, 82, 110);               // soft paper shadow
	c.Rect(x, y0, x + w, bottom, 54, 41, 40, 255);                              // ink border
	if (active) c.Rect(x + b, y0 + b, x + w - b, bottom, 54, 41, 40, 255);       // inked tab
	else        c.Rect(x + b, y0 + b, x + w - b, bottom, 233, 221, 224, 255);    // paper tab
	const int capH = (int)(13 * ts);
	const int ty = y0 + (h - capH) / 2 - (int)(4 * ts) + (int)(u * 0.5);
	if (active) DrawText12(c, label, x + (w - TextWidth(label, ts)) / 2, ty, ts, 233, 221, 224);
	else        DrawText12(c, label, x + (w - TextWidth(label, ts)) / 2, ty, ts, 54, 41, 40);
	return w;
}

// Folder tabs above each save card (the game's paper/ink look and its own TeamMeat Ex font).
void DrawOverlay(Canvas& c) {
	c.Clear();
	const double u = c.H / 270.0;                 // one base pixel of the engine
	const double ts = u * 0.75;
	const double cx[3] = { 0.198, 0.5, 0.797 };
	const double top[3] = { 0.080, 0.112, 0.122 };   // card top edge, as fraction of the height
	for (int card = 0; card < kSlots; card++) {
		const int act = g_variant[card];
		const wchar_t* big[3] = { L"ORIGINAL", L"COPY 2", L"COPY 3" };
		const wchar_t* shortL[3] = { L"ORIG.", L"2", L"3" };
		const wchar_t* lab[3];
		int w[3], tot = 0;
		const int gap = (int)(2 * u);
		for (int v = 0; v < kVariants; v++) { lab[v] = v == act ? big[v] : shortL[v]; w[v] = TextWidth(lab[v], ts) + 2 * (int)(5 * u); tot += w[v] + gap; }
		tot -= gap;
		int x = (int)(c.W * cx[card]) - tot / 2;
		const int bottom = (int)(c.H * top[card]) + (int)u;
		for (int v = 0; v < kVariants; v++) {
			const bool on = v == act;
			x += DrawTab(c, lab[v], x, bottom, (int)((on ? 19 : 14) * u), on, u, ts, 5) + gap;
		}
		if (card == g_menuSel) {    // key caps flanking the selected card's tab row: keyboard or pad
			wchar_t q[3] = { (wchar_t)g_keyPrev, 0, 0 }, e[3] = { (wchar_t)g_keyNext, 0, 0 };
			if (g_padUsed) { wcscpy_s(q, L"LB"); wcscpy_s(e, L"RB"); }
			const int kh = (int)(14 * u), ky = bottom - (int)(18 * u);
			const int wq = TextWidth(q, ts) + (int)(6 * u), we = TextWidth(e, ts) + (int)(6 * u);
			const int kw = wq > we ? (wq > kh ? wq : kh) : (we > kh ? we : kh);
			const int xl = (int)(c.W * cx[card]) - tot / 2 - (int)(4 * u) - kw, xr = x + (int)(2 * u);
			for (int k = 0; k < 2; k++) {
				const int kx = k ? xr : xl, b = (int)(u + 0.5);
				const wchar_t* t = k ? e : q;
				c.Rect(kx + b, ky + b, kx + kw + b, ky + kh + b, 90, 80, 82, 110);
				c.Rect(kx, ky, kx + kw, ky + kh, 54, 41, 40, 255);
				c.Rect(kx + b, ky + b, kx + kw - b, ky + kh - b, 233, 221, 224, 255);
				DrawText12(c, t, kx + (kw - TextWidth(t, ts)) / 2, ky + (kh - (int)(13 * ts)) / 2 - (int)(4 * ts) + (int)(u * 0.5), ts, 54, 41, 40);
			}
		}
	}
}

// Unsupported game version: a short paper notice at the top, then nothing else.
void DrawToast(Canvas& c) {
	c.Clear();
	const double u = c.H / 270.0, ts = u * 0.75;
	const wchar_t* line1 = L"MORE SAVE SLOTS IS OFF";
	const wchar_t* line2 = L"This game version is not supported yet";
	const int w = TextWidth(line2, ts) + (int)(16 * u), h = (int)(34 * u);
	const int x = (c.W - w) / 2, y = (int)(8 * u), b = (int)(u + 0.5);
	c.Rect(x, y, x + w, y + h, 54, 41, 40, 255);
	c.Rect(x + b, y + b, x + w - b, y + h - b, 233, 221, 224, 255);
	DrawText12(c, line1, (c.W - TextWidth(line1, ts)) / 2, y + (int)(3 * u), ts, 54, 41, 40);
	DrawText12(c, line2, (c.W - TextWidth(line2, ts)) / 2, y + (int)(17 * u), ts, 54, 41, 40);
}

// ---------------------------------------------------------------- drawing inside the game
// Drawn into the back buffer, so it shows in a window, borderless and exclusive fullscreen alike.
typedef void(APIENTRY* GlUint)(unsigned);
typedef void(APIENTRY* GlEnumUint)(unsigned, unsigned);
struct GlExt {
	GlUint useProgram, activeTexture, bindVertexArray;
	GlEnumUint bindBuffer, bindFramebuffer, bindSampler;
} g_gl{};
Canvas g_canvas;
std::vector<uint32_t> g_pixels;
GLuint g_tex = 0;
HGLRC g_context = nullptr;   // the texture belongs to this context
int g_texSig = -1;

void LoadGlExt() {
	g_gl.useProgram = (GlUint)wglGetProcAddress("glUseProgram");
	g_gl.activeTexture = (GlUint)wglGetProcAddress("glActiveTexture");
	g_gl.bindVertexArray = (GlUint)wglGetProcAddress("glBindVertexArray");
	g_gl.bindBuffer = (GlEnumUint)wglGetProcAddress("glBindBuffer");
	g_gl.bindFramebuffer = (GlEnumUint)wglGetProcAddress("glBindFramebuffer");
	g_gl.bindSampler = (GlEnumUint)wglGetProcAddress("glBindSampler");
}

// Draws the canvas over the whole window and leaves every piece of GL state as the game had it.
void Blit(int W, int H, int sig) {
	GLint program = 0, unit = 0, vao = 0, vbo = 0, pbo = 0, fbo = 0, sampler = 0, tex = 0;
	if (g_gl.useProgram) { glGetIntegerv(0x8B8D, &program); g_gl.useProgram(0); }
	if (g_gl.activeTexture) { glGetIntegerv(0x84E0, &unit); g_gl.activeTexture(0x84C0); }
	if (g_gl.bindVertexArray) { glGetIntegerv(0x85B5, &vao); g_gl.bindVertexArray(0); }
	if (g_gl.bindBuffer) {
		glGetIntegerv(0x8894, &vbo); glGetIntegerv(0x88EF, &pbo);
		g_gl.bindBuffer(0x8892, 0); g_gl.bindBuffer(0x88EC, 0);
	}
	if (g_gl.bindFramebuffer) { glGetIntegerv(0x8CA6, &fbo); g_gl.bindFramebuffer(0x8CA9, 0); }
	if (g_gl.bindSampler) { glGetIntegerv(0x8919, &sampler); g_gl.bindSampler(0, 0); }
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
	glPushAttrib(GL_ALL_ATTRIB_BITS);
	glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);

	if (!g_tex) glGenTextures(1, &g_tex);
	glBindTexture(GL_TEXTURE_2D, g_tex);
	if (sig != g_texSig) {
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
		glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
		glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, 0x80E1 /*BGRA*/, GL_UNSIGNED_BYTE, g_canvas.px);
		g_texSig = sig;
	}

	glViewport(0, 0, W, H);
	glDisable(GL_DEPTH_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_SCISSOR_TEST); glDisable(GL_CULL_FACE);
	glDisable(GL_LIGHTING); glDisable(GL_ALPHA_TEST); glDisable(GL_FOG); glDisable(GL_COLOR_LOGIC_OP);
	glDisable(0x8DB9 /*FRAMEBUFFER_SRGB*/);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);  // the canvas is premultiplied
	glEnable(GL_TEXTURE_2D);
	glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
	glMatrixMode(GL_TEXTURE); glPushMatrix(); glLoadIdentity();
	glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
	glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
	glColor4f(1, 1, 1, 1);
	glBegin(GL_QUADS);  // canvas row 0 is the top of the screen
	glTexCoord2f(0, 0); glVertex2f(-1, 1);
	glTexCoord2f(1, 0); glVertex2f(1, 1);
	glTexCoord2f(1, 1); glVertex2f(1, -1);
	glTexCoord2f(0, 1); glVertex2f(-1, -1);
	glEnd();
	glPopMatrix();
	glMatrixMode(GL_PROJECTION); glPopMatrix();
	glMatrixMode(GL_TEXTURE); glPopMatrix();

	glPopClientAttrib();
	glPopAttrib();
	glBindTexture(GL_TEXTURE_2D, tex);
	if (g_gl.bindSampler) g_gl.bindSampler(0, sampler);
	if (g_gl.bindFramebuffer) g_gl.bindFramebuffer(0x8CA9, fbo);
	if (g_gl.bindBuffer) { g_gl.bindBuffer(0x8892, vbo); g_gl.bindBuffer(0x88EC, pbo); }
	if (g_gl.bindVertexArray) g_gl.bindVertexArray(vao);
	if (g_gl.activeTexture) g_gl.activeTexture(unit);
	if (g_gl.useProgram) g_gl.useProgram(program);
}

void DrawFrame(HDC dc) {
	const bool toast = g_toastUntil != 0 && GetTickCount() < g_toastUntil;
	const bool menuOn = toast || (g_menuTick && GetTickCount() - g_menuTick < 300 && g_menuState != 3);
	if (!menuOn || !g_fontReady) return;
	const HGLRC context = wglGetCurrentContext();
	HWND window = WindowFromDC(dc);
	RECT cr{};
	if (!context || !window || !GetClientRect(window, &cr)) return;
	const int W = cr.right, H = cr.bottom;
	if (W < 64 || H < 64) return;
	if (context != g_context) { g_context = context; g_tex = 0; g_texSig = -1; LoadGlExt(); }
	if (W != g_canvas.W || H != g_canvas.H) {
		g_pixels.assign((size_t)W * H, 0);
		g_canvas.W = W; g_canvas.H = H; g_canvas.px = g_pixels.data();
		g_texSig = -1;
	}
	const int state = (toast ? 100000 : 0) + g_variant[0] + g_variant[1] * 3 + g_variant[2] * 9 + (g_menuSel + 1) * 27 + (g_padUsed ? 1000 : 0);
	if (state != g_texSig) { if (toast) DrawToast(g_canvas); else DrawOverlay(g_canvas); }
	Blit(W, H, state);
}

typedef BOOL(WINAPI* SwapFn)(HDC);
SwapFn g_realSwap = nullptr;
BOOL WINAPI HookSwapBuffers(HDC dc) {
	DrawFrame(dc);
	return g_realSwap(dc);
}

// The game calls SwapBuffers through its own import table; matched by name, on any game build.
bool HookFrames() {
	auto base = (BYTE*)GetModuleHandleA(nullptr);
	auto nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
	auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	for (auto imp = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); dir.VirtualAddress && imp->Name; imp++) {
		if (_stricmp((const char*)(base + imp->Name), "gdi32.dll") || !imp->OriginalFirstThunk) continue;
		auto names = (IMAGE_THUNK_DATA*)(base + imp->OriginalFirstThunk);
		auto slots = (IMAGE_THUNK_DATA*)(base + imp->FirstThunk);
		for (; names->u1.AddressOfData; names++, slots++) {
			if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
			if (strcmp((const char*)((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name, "SwapBuffers")) continue;
			DWORD old;
			if (!VirtualProtect(&slots->u1.Function, sizeof(void*), PAGE_READWRITE, &old)) return false;
			g_realSwap = (SwapFn)slots->u1.Function;
			slots->u1.Function = (DWORD_PTR)HookSwapBuffers;
			VirtualProtect(&slots->u1.Function, sizeof(void*), old, &old);
			CreateThread(nullptr, 0, LoadFontThread, nullptr, 0, nullptr);
			return true;
		}
	}
	return false;
}

void InstallHooks() {
	g_menuReset = (ThisCall0)g_engine.menuReset;
	LoadXInput();
	g_origSetSaveSlot = (ThisCall1)Detour(g_engine.setSaveSlot, (void*)HookSetSaveSlot);
	g_origMenuUpdate = (ThisCall0)Detour(g_engine.menuUpdate, (void*)HookMenuUpdate);
	g_origOptionsSave = (ThisCall0)Detour(g_engine.optionsSave, (void*)HookOptionsSave, 6);
	if (!HookFrames()) Log("SwapBuffers not found: the tabs will not be drawn");
	Log("Hooks installed on SetSaveSlot, Menu_Save::Update and OptionsConfig::Save");
}

bool SupportedExe() {
	auto base = (BYTE*)GetModuleHandleA(nullptr);
	auto nt = (PIMAGE_NT_HEADERS)(base + ((PIMAGE_DOS_HEADER)base)->e_lfanew);
	char stamp[16];
	sprintf_s(stamp, "%08X", (unsigned)nt->FileHeader.TimeDateStamp);
	bool ok = strstr(MoreSaveSlotsSupportedExe, stamp) != nullptr;
#ifdef MSS_TEST
	if (g_testUnsupported) ok = false;
#endif
	Log("Game build %s: %s", stamp, ok ? "supported" : "NOT supported");
	return ok;
}

DWORD WINAPI Watcher(LPVOID) {
	for (int i = 0; i < 240; i++) {  // first minute: modules that load late
		Sleep(250);
		if (g_active) PatchAllModules();
#ifdef MSS_TEST
		if (i == 100 && g_dump) DumpImage();
#endif
	}
	return 0;
}

// Runs once, inside the game's own DirectInput8Create call: the code is already unwrapped by then
// and no save file has been read yet. Either everything is installed or nothing is.
void Start() {
	static bool done = false;
	if (done) return;
	done = true;
#ifdef MSS_TEST
	if (g_off) { Log("Off=1: mod disabled (no redirect, no hooks)"); return; }
#endif
	if (SupportedExe()) {
		DiscoverEngine();
		g_active = g_engine.ok;
	}
	if (g_active) {
		PatchAllModules();
		InstallHooks();
	} else {
		Log("Mod inactive: the game runs with its original save files");
		g_toastUntil = GetTickCount() + 20000;
#ifdef MSS_TEST
		g_toastUntil += 100000;  // long enough to take a screenshot
#endif
		if (!HookFrames()) Log("SwapBuffers not found: no notice on screen");
	}
	CreateThread(nullptr, 0, Watcher, nullptr, 0, nullptr);
}

// ---------------------------------------------------------------- dinput8 forwarding
typedef HRESULT(WINAPI* DI8Create)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
HMODULE g_realDinput = nullptr;
DI8Create g_realCreate = nullptr;

}  // namespace

extern "C" HRESULT WINAPI DirectInput8Create(HINSTANCE h, DWORD v, REFIID r, LPVOID* out, LPUNKNOWN u) {
	Start();
	if (!g_realCreate) return E_FAIL;
	return g_realCreate(h, v, r, out, u);
}

BOOL APIENTRY DllMain(HMODULE self, DWORD reason, LPVOID) {
	if (reason == DLL_PROCESS_ATTACH) {
		DisableThreadLibraryCalls(self);
		InitializeCriticalSection(&g_cs);
		char path[MAX_PATH] = {};
		GetModuleFileNameA(self, path, MAX_PATH);
		g_dir = path;
		g_dir = g_dir.substr(0, g_dir.find_last_of("\\/") + 1);
		{ FILE* f = nullptr; if (fopen_s(&f, (g_dir + "more_save_slots.log").c_str(), "w") == 0 && f) fclose(f); }

		char sys[MAX_PATH] = {};
		GetSystemDirectoryA(sys, MAX_PATH);
		g_realDinput = LoadLibraryA((std::string(sys) + "\\dinput8.dll").c_str());
		if (g_realDinput) g_realCreate = (DI8Create)GetProcAddress(g_realDinput, "DirectInput8Create");

		const std::string ini = g_dir + "more_save_slots.ini";
		for (int i = 0; i < kSlots; i++) {
			int v = GetPrivateProfileIntA("MoreSaveSlots", ("Slot" + std::to_string(i + 1)).c_str(), 0, ini.c_str());
			g_variant[i] = (v >= 0 && v < kVariants) ? v : 0;
		}
		Log("More Save Slots %s - real dinput8 %s - files per slot %d / %d / %d", MoreSaveSlotsVersion,
			g_realCreate ? "loaded" : "MISSING", g_variant[0] + 1, g_variant[1] + 1, g_variant[2] + 1);
		g_iniPath = ini;
		g_keyPrev = GetPrivateProfileIntA("MoreSaveSlots", "KeyPrev", 'Q', ini.c_str());
		g_keyNext = GetPrivateProfileIntA("MoreSaveSlots", "KeyNext", 'E', ini.c_str());
		ResolveApis();
#ifdef MSS_TEST
		g_dump = GetPrivateProfileIntA("MoreSaveSlots", "Dump", 0, ini.c_str()) != 0;
		g_off = GetPrivateProfileIntA("MoreSaveSlots", "Off", 0, ini.c_str()) != 0;
		g_testUnsupported = GetPrivateProfileIntA("MoreSaveSlots", "TestUnsupported", 0, ini.c_str()) != 0;
		if (GetPrivateProfileIntA("MoreSaveSlots", "FakeCloud", 0, ini.c_str()) != 0) {
			// TEST ONLY: keeps every Steam Cloud read/write of this process in partidas_pruebas_vanilla\fake_cloud.
			// If the harness cannot install itself, the game is closed before it can touch the real cloud.
			typedef int (*InitFn)(int, char**);
			HMODULE fc = LoadLibraryA((g_dir + "fakecloud\\zhlFakeCloud.dll").c_str());
			InitFn init = fc ? (InitFn)GetProcAddress(fc, "ModInit") : nullptr;
			const int rc = init ? init(0, nullptr) : -1;
			Log("Fake cloud harness: %s", rc == 0 ? "installed" : "FAILED - closing the game");
			if (rc != 0) ExitProcess(1);
		}
#endif
	}
	return TRUE;
}
