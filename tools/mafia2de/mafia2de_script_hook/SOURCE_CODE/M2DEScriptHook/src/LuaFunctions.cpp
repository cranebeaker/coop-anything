// Base Application taken from Klusark (GPLv2)
// https://code.google.com/archive/p/mafia2injector/

/*
 * Copyright (c) 2010 Barzakh (martinjk 'at' outlook 'dot' com)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * 1. The origin of this software must not be misrepresented; you must not
 * claim that you wrote the original software. If you use this software
 * in a product, an acknowledgment in the product documentation would be
 * appreciated but is not required.

 * 2. Altered source versions must be plainly marked as such, and must not be
 * misrepresented as being the original software.

 * 3. This notice may not be removed or altered from any source
 * distribution.

 * 4. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include <Export.h>
#include <Common.h>
#include <sstream>
#include <cstring>
#include <LuaFunctions.h>
#include <M2DEScriptHook.h>
#include <ScriptSystem.h>
#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <hooking/hooking.h>
#include <fstream>
#include <thread>
#include "PatternScanner.h"

/************************************************************************/
/* Lua Load Buffer impl													*/
/************************************************************************/
// Build 5172789 calls this as a 5-argument luaL_loadbufferx-style function:
// FUN_1405cd470(L, buff, size, chunkname, 0) at e.g. 0x140a1e060 and
// 0x1416269c0. Pass an explicit null mode instead of leaving stack garbage.
typedef int32_t(__cdecl *luaL_loadbuffer_t)(lua_State *L, const char *buff, size_t size, const char *name, const char *mode);
luaL_loadbuffer_t		pluaL_loadbuffer = nullptr;

__declspec(dllexport) int32_t luaL_loadbuffer_(lua_State *L, char *buff, size_t size, char *name)
{
	if (!pluaL_loadbuffer || !L || !buff)
		return -1;
	return pluaL_loadbuffer(L, buff, size, name, nullptr);
}

/************************************************************************/
/* Lua pcall implementation                                             */
/************************************************************************/
typedef int32_t(__cdecl *lua_pcall_t)(lua_State *L, int32_t nargs, int32_t nresults, int32_t errfunc);
lua_pcall_t				plua_pcall2 = nullptr;

__declspec(dllexport) int32_t lua_pcall_(lua_State *L, int32_t nargs, int32_t nresults, int32_t errfunc)
{
	if (!plua_pcall2 || !L)
		return -1;
	return plua_pcall2(L, nargs, nresults, errfunc);
}

class C_ScriptMachineManager* g_scriptMachineManager;

/************************************************************************/
/* Game-thread co-op tick: lua_pcall detour								*/
/************************************************************************/
// The watcher thread used to execute coop_tick.lua directly in the live
// state, racing the engine's own script thread (two dual-instance crashes:
// 0xC0000005 and STATUS_BAD_STACK 0xC0000028). Instead, detour the game's
// lua_pcall: the engine calls it constantly from its own script thread, so
// the tick runs exactly where the engine itself executes Lua.
//
// Trampoline safety for build 5172789 (exe+0x5CB600), verified by disassembly:
// the first 22 bytes are mov [rsp+8],rbx / push rdi / sub rsp,0x40 /
// mov edi,r8d / mov r11d,edx / mov rbx,rcx / test r9d,r9d -- no RIP-relative
// operands and no relative branches, so a byte-copied trampoline is valid.
// The prologue bytes are checked before patching; on any mismatch the detour
// is refused and the watcher tick stays active (fail-visible in the log).
static int32_t __cdecl GamePcallDetour(lua_State *L, int32_t nargs, int32_t nresults, int32_t errfunc)
{
	ScriptSystem::instance()->MaybeRunTickInGameThread(L);
	// After installation plua_pcall2 points at the trampoline, so our own
	// ExecuteLua calls never re-enter this detour.
	return plua_pcall2(L, nargs, nresults, errfunc);
}

static void InstallGamePcallDetour()
{
	static const unsigned char expected[] = {
		0x48, 0x89, 0x5C, 0x24, 0x08,       // mov [rsp+8], rbx
		0x57,                               // push rdi
		0x48, 0x83, 0xEC, 0x40,             // sub rsp, 0x40
		0x41, 0x8B, 0xF8,                   // mov edi, r8d
		0x44, 0x8B, 0xDA,                   // mov r11d, edx
		0x48, 0x8B, 0xD9,                   // mov rbx, rcx
		0x45, 0x85, 0xC9                    // test r9d, r9d (ends at +22)
	};
	constexpr size_t kPrologue = sizeof(expected); // 22, instruction boundary

	auto* target = reinterpret_cast<unsigned char*>(plua_pcall2);
	if (memcmp(target, expected, kPrologue) != 0)
	{
		M2DEScriptHook::instance()->Log("game-thread tick: lua_pcall prologue mismatch, watcher tick remains");
		return;
	}

	auto* tramp = static_cast<unsigned char*>(VirtualAlloc(
		nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	if (!tramp)
	{
		M2DEScriptHook::instance()->Log("game-thread tick: VirtualAlloc failed, watcher tick remains");
		return;
	}
	memcpy(tramp, target, kPrologue);
	tramp[kPrologue] = 0x48;                       // mov rax, imm64
	tramp[kPrologue + 1] = 0xB8;
	*reinterpret_cast<uintptr_t*>(tramp + kPrologue + 2) =
		reinterpret_cast<uintptr_t>(target) + kPrologue;
	tramp[kPrologue + 10] = 0xFF;                  // jmp rax
	tramp[kPrologue + 11] = 0xE0;

	unsigned char patch[12] = { 0x48, 0xB8 };      // mov rax, &GamePcallDetour
	*reinterpret_cast<void**>(patch + 2) = reinterpret_cast<void*>(&GamePcallDetour);
	patch[10] = 0xFF;                              // jmp rax
	patch[11] = 0xE0;

	DWORD oldProtect = 0;
	if (!VirtualProtect(target, kPrologue, PAGE_EXECUTE_READWRITE, &oldProtect))
	{
		M2DEScriptHook::instance()->Log("game-thread tick: VirtualProtect failed, watcher tick remains");
		VirtualFree(tramp, 0, MEM_RELEASE);
		return;
	}
	memcpy(target, patch, sizeof(patch));
	VirtualProtect(target, kPrologue, oldProtect, &oldProtect);
	FlushInstructionCache(GetCurrentProcess(), target, kPrologue);

	// Internal calls (ExecuteLua, script loading) use the trampoline directly,
	// so only the engine's own pcall traffic passes through the detour.
	plua_pcall2 = reinterpret_cast<lua_pcall_t>(tramp);
	ScriptSystem::MarkGameTickHookActive();
	M2DEScriptHook::instance()->Log("game-thread tick: lua_pcall detour installed");
}


/************************************************************************/
/* Lua tolstring implementation                                         */
/************************************************************************/
typedef const char *	(__cdecl *lua_tostring_t) (lua_State *L, int32_t idx, uintptr_t*);
lua_tostring_t			plua_tostring = nullptr;

__declspec(dllexport) const char *lua_tostring_(lua_State *L, int32_t idx)
{
	if (!plua_tostring || !L)
		return nullptr;
	return plua_tostring(L, idx, nullptr);
}

/************************************************************************/
/* Lua isstring implementation                                         */
/************************************************************************/
typedef uint32_t(__cdecl *lua_isstring_t) (lua_State *L, int32_t idx);
lua_isstring_t			plua_isstring = nullptr;

__declspec(dllexport) uint32_t lua_isstring_(lua_State *L, int32_t idx)
{
	if (!plua_isstring || !L)
		return 0;
	return plua_isstring(L, idx);
}

/************************************************************************/
/* Lua newthread implementation                                         */
/************************************************************************/
typedef	lua_State *		(__cdecl *lua_newthread_t) (lua_State *L);
lua_newthread_t		plua_newthread = nullptr;

__declspec(dllexport) lua_State *lua_newthread_(lua_State *L)
{
	return plua_newthread(L);
}

/************************************************************************/
/* Lua pushcclosure implementation                                      */
/************************************************************************/
typedef	lua_State *		(__cdecl *lua_pushcclosure_t) (lua_State *L, lua_CFunction fn, int n);
lua_pushcclosure_t		plua_pushcclosure = nullptr;

__declspec(dllexport) lua_State *lua_pushcclosure_(lua_State *L, lua_CFunction fn, int n)
{
	return plua_pushcclosure(L, fn, n);
}

/************************************************************************/
/* Lua setglobal implementation		                                    */
/************************************************************************/
typedef	lua_State *		(__cdecl *lua_setglobal_t) (lua_State *L, const char *var);
lua_setglobal_t		  plua_setglobal = nullptr;

__declspec(dllexport) lua_State *lua_setglobal_(lua_State *L, const char *var)
{
	return plua_setglobal(L, var);
}

/************************************************************************/
/* Lua setfield implementation		                                    */
/************************************************************************/
typedef	lua_State *		(__cdecl *lua_setfield_t) (lua_State *L, int idx, const char *k);
lua_setfield_t		  plua_setfield = nullptr;

__declspec(dllexport) lua_State *lua_setglobal_(lua_State *L, int idx, const char *k)
{
	return plua_setfield(L, idx, k);
}

/************************************************************************/
/* (Havok) Lua gettop implementation			                        */
/************************************************************************/
int32_t lua_gettop_(lua_State *L)
{
	return (int32_t)((*(uintptr_t *)((uintptr_t)L + 72) - *(uintptr_t *)((uintptr_t)L + 80)) >> 4);
}

//

__declspec(dllexport) void logPointer(std::string name, void* pointer)
{
	if (pointer == NULL)
	{
		std::stringstream ss;
		ss << name << "Failed to find: " << name;
		M2DEScriptHook::instance()->Log(ss.str());
		return;
	}

	// Get the base address of the main module
	uint64_t baseAddress = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
	uint64_t pointerAddress = reinterpret_cast<uint64_t>(pointer);

	// Calculate the offset
	uint64_t offset = pointerAddress - baseAddress;

	// Format the log message
	std::stringstream ss;
	ss << name << " Mafia II Definitive Edition.exe+0x" << std::hex << std::uppercase << offset;

	// Log the message
	M2DEScriptHook::instance()->Log(ss.str().c_str());
}

//
lua_State* GetL()
{
	class C_ScriptGameMachine
	{
	public:
		char pad0[0x70];
		lua_State* luaState;

	public:
		inline lua_State* GetLuaState()
		{
			return luaState;
		}
	};

	class C_ScriptMachineManager
	{
	public:
		// Verified against build 5172789 (Ghidra, Mafia2DE_stage2):
		//   FUN_140458a10(manager) = *(u64 *)(**(u64 **)(manager + 8))
		//   FUN_140458a00(manager, i) = *(u64 *)(**(u64 **)(manager + 8) + i * 8)
		// The manager itself is only 0x38 bytes (FUN_1404547c0); the machines
		// are pointers in a separate table, NOT an inline member at +0xD8.
		static C_ScriptMachineManager* GetInstance()
		{
			return g_scriptMachineManager
				? *(C_ScriptMachineManager**)g_scriptMachineManager
				: nullptr;
		}
		C_ScriptGameMachine* GetScriptMachine(int32_t idx)
		{
			auto table = *(uintptr_t**)((uintptr_t)this + 8);
			if (!table)
				return nullptr;
			auto entries = *(uintptr_t**)table;
			if (!entries)
				return nullptr;
			return (C_ScriptGameMachine*)entries[idx];
		}
		C_ScriptGameMachine* GetFirstScriptMachine()
		{
			return GetScriptMachine(0);
		}
	};

	if (auto* mgr = C_ScriptMachineManager::GetInstance())
	{
		if (auto* machine = mgr->GetFirstScriptMachine())
		{
			return machine->GetLuaState();
		}
	}
	return nullptr;
}

int32_t LuaFunctions::PrintToLog(lua_State *L)
{
	const char *logFile = nullptr;
	const char *message = nullptr;

	if (plua_isstring(L, 1)) {
		logFile = plua_tostring(L, 1, nullptr);
	}

	if (plua_isstring(L, 2)) {
		message = plua_tostring(L, 2, nullptr);
	}

	if (!logFile || !message || !*logFile) {
		M2DEScriptHook::instance()->Log("printToLog: expected (filename, message) strings");
		return 0;
	}

	M2DEScriptHook::instance()->LogToFile(logFile, "%s", message);
	return 0;
}

int32_t LuaFunctions::BindKey(lua_State *L)
{
	const char *key = "";
	const char *context = "";

	if (plua_isstring(L, 1)) {
		key = plua_tostring(L, 1, nullptr);
	}

	if (plua_isstring(L, 2)) {
		context = plua_tostring(L, 2, nullptr);
	}

	M2DEScriptHook::instance()->CreateKeyBind(key, context);
	return 0;
}

int32_t LuaFunctions::UnbindKey(lua_State *L)
{
	const char *key = "";

	if (plua_isstring(L, 1)) {
		key = plua_tostring(L, 1, nullptr);
	}

	M2DEScriptHook::instance()->DestroyKeyBind(key);
	return 0;
}

int32_t LuaFunctions::DelayBuffer(lua_State *L)
{
	M2DEScriptHook::instance()->Log(__FUNCTION__);
	const char *time = "";
	const char *context = "";

	if (plua_isstring(L, 1)) {
		time = plua_tostring(L, 1, nullptr);
	}

	if (plua_isstring(L, 2)) {
		context = plua_tostring(L, 2, nullptr);
	}

	// Pretty hacky implementation, we should consider using a Job queue instead and checking time?
	// Copy the Lua strings: their storage is owned by the Lua state and the
	// detached thread must not read them after this C function returns.
	std::string timeCopy = time ? time : "";
	std::string contextCopy = context ? context : "";
	std::thread th = std::thread([L, timeCopy, contextCopy]() {
		try {
			M2DEScriptHook::instance()->Log(__FUNCTION__);
			auto mtime = std::stoi(timeCopy);
			std::this_thread::sleep_for(std::chrono::milliseconds(mtime));
			M2DEScriptHook::instance()->ExecuteLua(L, contextCopy);
		}
		catch (const std::exception& e) {
			M2DEScriptHook::instance()->Log("setTimeout failed: %s", e.what());
		}
	});
	th.detach();

	return 0;
}

int32_t LuaFunctions::FNV32a(lua_State *L)
{
	M2DEScriptHook::instance()->Log(__FUNCTION__);
	const char *toHash = "";

	if (plua_isstring(L, 1)) {
		toHash = plua_tostring(L, 1, nullptr);
	}

	static auto fnvHash = [](const char* str)
	{
		const size_t length = strlen(str) + 1;
		unsigned int hash = 2166136261u;
		for (size_t i = 0; i < length; ++i)
		{
			hash ^= *str++;
			hash *= 16777619u;
		}
		return hash;
	};

	return fnvHash(toHash);
}

/************************************************************************/
/* M4: native entity enumeration (read-only, build 5172789)             */
/************************************************************************/
// Enumerates the engine's global EntityManager to learn which entity
// class-ids exist and how many of each are live. Layout from Ghidra
// (Mafia2DE_stage2), see games/mafia-ii-definitive-edition/NOTES.md:
//   em       = *(u64 *)(imageBase + 0x1caf788)   // DAT_141caf788
//   table    = em + 8
//   buckets  = *(i16 **)table              // short[4096], hash slot & 0xFFF
//   chains   = *(u8 **)(table + 8)         // 8-byte { i32 slot; i16 next; .. }
//   entities = (u64 *)table + 6            // entity* parallel to chains
// class-id = *(u8 *)(entity + 0x24). This probe performs ONLY memory reads
// (no engine calls) and writes results through LogToFile, so it needs no
// additional Lua API and cannot disturb game state.
static void EmLog(const char* fmt, ...)
{
	char buf[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	M2DEScriptHook::instance()->LogToFile("hook_m0_markers/em_stats.log", "%s", buf);
}

static uint64_t g_emSamples[256] = {};
static bool g_emProbed = false;

int32_t LuaFunctions::ProbeEntities(lua_State *L)
{
	g_emProbed = false;
	memset(g_emSamples, 0, sizeof(g_emSamples));
	const uint64_t base = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
	const uint64_t em = *reinterpret_cast<uint64_t*>(base + 0x1caf788);
	if (!em)
	{
		EmLog("EM null (not in gameplay yet?)");
		return 0;
	}

	const uint64_t table = em + 8;
	auto* buckets = *reinterpret_cast<int16_t**>(table);        // table[0]
	auto* chains = *reinterpret_cast<uint8_t**>(table + 8);      // table[1]
	auto* entities = reinterpret_cast<uint64_t*>(table) + 6;     // table[6..]
	if (!buckets || !chains)
	{
		EmLog("EM table null buckets=%p chains=%p", buckets, chains);
		return 0;
	}

	uint32_t counts[256] = {};
	uint64_t sample[256] = {};
	uint32_t total = 0;
	uint32_t iter = 0;
	for (int b = 0; b < 4096; ++b)
	{
		int idx = buckets[b];
		int guard = 0;
		while (idx >= 0)
		{
			if (idx > 0x400000 || ++guard > 200000 || ++iter > 4000000)
			{
				EmLog("ABORT guard idx=%d bucket=%d iter=%u (bad layout?)", idx, b, iter);
				return 0;
			}
			const uint64_t entity = entities[idx];
			if (entity > 0x10000 && entity < 0x00007fffffffffffULL)
			{
				const uint8_t cid = *reinterpret_cast<uint8_t*>(entity + 0x24);
				counts[cid]++;
				if (!sample[cid]) sample[cid] = entity;
				total++;
			}
			idx = *reinterpret_cast<int16_t*>(chains + (uint64_t)idx * 8 + 4);
		}
	}

	EmLog("EM total=%u", total);
	for (int c = 0; c < 256; ++c)
		if (counts[c])
			EmLog("class 0x%02x (%3d) count=%u sample=0x%llx", c, c, counts[c],
				(unsigned long long)sample[c]);
	memcpy(g_emSamples, sample, sizeof(g_emSamples));
	g_emProbed = true;
	EmLog("EM samples cached for same-process wrapping");
	return 0;
}

// M4 diagnostic: turn one entity found by ProbeEntities into the same Lua
// wrapper the engine's GetEntityByName returns. CreateWrapper's first argument
// is unused by the function itself (decompile_createwrapper.log), so pass zero.
// Its normal caller adds one wrapper reference before the vtable+0x20 Lua push;
// mirror that sequence exactly. Samples never cross process boundaries.
int32_t LuaFunctions::WrapSample(lua_State *L)
{
	if (!L || !plua_tostring || !g_emProbed)
	{
		EmLog("WRAP rejected: state/API missing or ProbeEntities not completed");
		return 0;
	}

	const char* text = plua_tostring(L, 1, nullptr);
	if (!text)
	{
		EmLog("WRAP rejected: class-id argument is not numeric");
		return 0;
	}
	char* end = nullptr;
	const unsigned long cid = strtoul(text, &end, 0);
	if (end == text || !end || *end != '\0' || cid > 255)
	{
		EmLog("WRAP rejected: invalid class-id '%s'", text);
		return 0;
	}

	const uint64_t entity = g_emSamples[cid];
	if (!entity)
	{
		EmLog("WRAP cid=0x%02lx: no sample", cid);
		return 0;
	}

	const uint64_t base = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
	using CreateWrapperFn = uint64_t(__fastcall *)(uint64_t, uint64_t);
	using PushLuaFn = uint64_t(__fastcall *)(uint64_t, lua_State*, int32_t, int32_t);
	auto createWrapper = reinterpret_cast<CreateWrapperFn>(base + 0x10cdc90);

	EmLog("WRAP begin cid=0x%02lx entity=0x%llx", cid,
		(unsigned long long)entity);
	const uint64_t wrapper = createWrapper(0, entity);
	if (!wrapper)
	{
		EmLog("WRAP cid=0x%02lx: CreateWrapper returned null", cid);
		return 0;
	}
	++*reinterpret_cast<int32_t*>(wrapper + 8);
	EmLog("WRAP created cid=0x%02lx wrapper=0x%llx", cid,
		(unsigned long long)wrapper);

	const uint64_t vtable = *reinterpret_cast<uint64_t*>(wrapper);
	auto pushLua = *reinterpret_cast<PushLuaFn*>(vtable + 0x20);
	pushLua(wrapper, L, 0, 1);
	EmLog("WRAP pushed cid=0x%02lx", cid);
	return 1;
}

//
LuaFunctions::LuaFunctions()
{
	M2DEScriptHook::instance()->Log(__FUNCTION__);
	// The patterns live in the executable image, so a few short retries are
	// enough. Never spin/log forever on an incompatible build: stay disabled.
	bool ready = false;
	for (int attempt = 0; attempt < 10 && !ready; ++attempt)
	{
		ready = LoadPointers();
		if (!ready)
		{
			M2DEScriptHook::instance()->Log(__FUNCTION__ " required Lua pointers unresolved, retry");
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
			std::this_thread::yield();
		}
	}
	if (!ready)
		M2DEScriptHook::instance()->Log(__FUNCTION__ " Lua API unavailable, hook disabled");
} 

bool LuaFunctions::IsMainScriptMachineReady()
{
	return plua_pcall2 && pluaL_loadbuffer && plua_pushcclosure && plua_setfield && GetL() != nullptr;
}

bool LuaFunctions::LoadPointers()
{
	M2DEScriptHook::instance()->Log(__FUNCTION__);
	bool resolved = true;

	if (auto scriptMachineManager = PatternScanner::Scan("48 89 05 ? ? ? ? 80 78", "g_scriptMachineManager"))
	{
		g_scriptMachineManager = scriptMachineManager.GetRef(3).To<C_ScriptMachineManager*>();
		logPointer("g_scriptMachineManager", g_scriptMachineManager);
	}

	if (auto pCall = PatternScanner::Scan("E8 ? ? ? ? 85 C0 0F 45 FF", "lua_pcall"))
	{
		plua_pcall2 = pCall.GetCall().To<lua_pcall_t>();
		logPointer("lua_pcall", plua_pcall2);
	}

	if (auto toString = PatternScanner::Scan("E8 ? ? ? ? 48 8B D8 4C 8B CE", "lua_tostring"))
	{
		plua_tostring = toString.GetCall().To<lua_tostring_t>();
		logPointer("lua_tostring", plua_tostring);
	}

	if (auto isString = PatternScanner::Scan("E8 ? ? ? ? 49 8B CE 85 C0 75", "lua_isstring"))
	{
		plua_isstring = isString.GetCall().To<lua_isstring_t>();
		logPointer("lua_isstring", plua_isstring);
	}

	if (auto loadBuffer = PatternScanner::Scan("E8 ? ? ? ? 48 8B 4F ? 85 C0 0F 85", "lua_loadBuffer"))
	{
		pluaL_loadbuffer = loadBuffer.GetCall().To<luaL_loadbuffer_t>();
		logPointer("lua_loadBuffer", pluaL_loadbuffer);
	}

	if (auto pushClosure = PatternScanner::Scan("E8 ? ? ? ? 4D 8B 06 41 8B D7", "lua_pushcclosure"))
	{
		plua_pushcclosure = pushClosure.GetCall().To<lua_pushcclosure_t>();
		logPointer("lua_pushcclosure", plua_pushcclosure);
	}

	if (auto setField = PatternScanner::Scan("E8 ? ? ? ? 8B 56 ? 85 D2", "lua_pushcclosure"))
	{
		plua_setfield = setField.GetCall().To<lua_setfield_t>();
		logPointer("lua_setfield", plua_setfield);
	}

	resolved = resolved && g_scriptMachineManager && plua_pcall2 && plua_tostring
		&& plua_isstring && pluaL_loadbuffer && plua_pushcclosure && plua_setfield;

	if (resolved && plua_pcall2 && !ScriptSystem::GameTickHookActive())
		InstallGamePcallDetour();

	M2DEScriptHook::instance()->Log(resolved
		? __FUNCTION__ " Finished: all pointers resolved"
		: __FUNCTION__ " Incomplete: required pointers missing");

	return resolved;
}

bool LuaFunctions::Setup()
{
	M2DEScriptHook::instance()->Log(__FUNCTION__);

	auto L = GetL();
	if (!L || !plua_pushcclosure || !plua_setfield) {
		M2DEScriptHook::instance()->Log(__FUNCTION__ " no Lua state/API, skipping");
		return false;
	}

	static auto SetupGlobalLuaFunction = [](lua_State *L, const char *n, lua_CFunction f) {
		M2DEScriptHook::instance()->Log(__FUNCTION__);
		plua_pushcclosure(L, f, 0);
		//plua_setglobal(L, n);
		plua_setfield(L, -10002, (n));
	};

	SetupGlobalLuaFunction(L, "printToLog", LuaFunctions::PrintToLog);
	SetupGlobalLuaFunction(L, "bindKey", LuaFunctions::BindKey);
	SetupGlobalLuaFunction(L, "unbindKey", LuaFunctions::UnbindKey);
	SetupGlobalLuaFunction(L, "setTimeout", LuaFunctions::DelayBuffer);
	SetupGlobalLuaFunction(L, "fnv32", LuaFunctions::FNV32a);
	SetupGlobalLuaFunction(L, "coopProbeEntities", LuaFunctions::ProbeEntities);
	SetupGlobalLuaFunction(L, "coopWrapSample", LuaFunctions::WrapSample);

	return true;
}