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
#include <atomic>
#include <mutex>
#include <dbghelp.h>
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

// M4 step 2: wrap the ordinal-th live entity of one class-id, chosen by a
// FRESH EntityManager walk on every call - pointers are never cached across
// calls or processes (M4_HANDOFF_20261207.md). Arguments: class-id (number,
// parsed with strtoul base 0), ordinal (1-based number). The selected native
// address and its chain slot go to em_stats.log so Lua-side GetGuid values
// can be correlated against named story entities.
int32_t LuaFunctions::WrapEntity(lua_State *L)
{
	if (!L || !plua_tostring)
	{
		EmLog("ENT rejected: state/API missing");
		return 0;
	}

	const char* text = plua_tostring(L, 1, nullptr);
	if (!text)
	{
		EmLog("ENT rejected: class-id argument is not numeric");
		return 0;
	}
	char* end = nullptr;
	const unsigned long cid = strtoul(text, &end, 0);
	if (end == text || !end || *end != '\0' || cid > 255)
	{
		EmLog("ENT rejected: invalid class-id '%s'", text);
		return 0;
	}

	const char* ordText = plua_tostring(L, 2, nullptr);
	if (!ordText)
	{
		EmLog("ENT rejected: ordinal argument is not numeric");
		return 0;
	}
	end = nullptr;
	const unsigned long ordinal = strtoul(ordText, &end, 10);
	if (end == ordText || !end || *end != '\0' || ordinal == 0 || ordinal > 65535)
	{
		EmLog("ENT rejected: invalid ordinal '%s'", ordText);
		return 0;
	}

	const uint64_t base = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
	const uint64_t em = *reinterpret_cast<uint64_t*>(base + 0x1caf788);
	if (!em)
	{
		EmLog("ENT cid=0x%02lx ordinal=%lu: EM null (not in gameplay yet?)", cid,
			ordinal);
		return 0;
	}

	const uint64_t table = em + 8;
	auto* buckets = *reinterpret_cast<int16_t**>(table);        // table[0]
	auto* chains = *reinterpret_cast<uint8_t**>(table + 8);      // table[1]
	auto* entities = reinterpret_cast<uint64_t*>(table) + 6;     // table[6..]
	if (!buckets || !chains)
	{
		EmLog("ENT table null buckets=%p chains=%p", buckets, chains);
		return 0;
	}

	uint64_t chosen = 0;
	int chosenSlot = -1;
	uint32_t seen = 0;
	uint32_t iter = 0;
	for (int b = 0; b < 4096; ++b)
	{
		int idx = buckets[b];
		int guard = 0;
		while (idx >= 0)
		{
			if (idx > 0x400000 || ++guard > 200000 || ++iter > 4000000)
			{
				EmLog("ENT ABORT guard idx=%d bucket=%d iter=%u (bad layout?)", idx, b, iter);
				return 0;
			}
			const uint64_t entity = entities[idx];
			if (entity > 0x10000 && entity < 0x00007fffffffffffULL
				&& *reinterpret_cast<uint8_t*>(entity + 0x24) == static_cast<uint8_t>(cid))
			{
				++seen;
				if (seen == ordinal)
				{
					chosen = entity;
					chosenSlot = idx;
				}
			}
			idx = *reinterpret_cast<int16_t*>(chains + (uint64_t)idx * 8 + 4);
		}
	}

	if (!chosen)
	{
		EmLog("ENT cid=0x%02lx ordinal=%lu: not found (seen=%u)", cid, ordinal, seen);
		return 0;
	}

	EmLog("ENT cid=0x%02lx ordinal=%lu slot=%d entity=0x%llx seen=%u", cid,
		ordinal, chosenSlot, (unsigned long long)chosen, seen);

	using CreateWrapperFn = uint64_t(__fastcall *)(uint64_t, uint64_t);
	using PushLuaFn = uint64_t(__fastcall *)(uint64_t, lua_State*, int32_t, int32_t);
	auto createWrapper = reinterpret_cast<CreateWrapperFn>(base + 0x10cdc90);
	const uint64_t wrapper = createWrapper(0, chosen);
	if (!wrapper)
	{
		EmLog("ENT cid=0x%02lx ordinal=%lu: CreateWrapper returned null", cid, ordinal);
		return 0;
	}
	++*reinterpret_cast<int32_t*>(wrapper + 8);

	const uint64_t vtable = *reinterpret_cast<uint64_t*>(wrapper);
	auto pushLua = *reinterpret_cast<PushLuaFn*>(vtable + 0x20);
	pushLua(wrapper, L, 0, 1);
	EmLog("ENT wrapped cid=0x%02lx ordinal=%lu wrapper=0x%llx", cid, ordinal,
		(unsigned long long)wrapper);
	return 1;
}

// M5b player-model experiment (owner request): give an ambient human an input
// controller so its AI stops driving DesireMainScript goals (the puppet currently
// flees on story gunfire even under SetPos). Decoded from Ghidra read-only:
//   entity+0xf0  = AI controller (GetAIType/SetReactions/ScriptControl target)
//   entity+0xf10 = input controller (CreateController writes it, EscapeMode and
//                  the AI-mode switch FUN_140e1e2a0 require it != 0)
//   FUN_140e003f0(entity, int type) creates the input controller.
// This is a probe: it logs both slots before/after and never runs blind - the
// target signature was decompiled first. Returns 0 (logs carry the result).
// M5b.3a: overflow view of the EntityManager. Static proof in
// M5B3A_EM_OVERFLOW_20261210.md: FUN_1403d8e80 (register: directCounter==6000
// -> push_back {entity*, u32 serial} at EM+0x20), FUN_1403e9340
// (GetCount = (end-begin)>>4 + directCounter), FUN_1403e92b0 (GetBySerial
// serial>=6000 -> begin + (serial-6000)*0x10), FUN_1403f6600 (unregister:
// reverse scan by entry+8, swap-remove, shrink 0x10). Pure reads only.
struct CoopEmOverflowView
{
	uint64_t begin = 0;
	uint32_t count = 0;
	bool valid = false;
};

static CoopEmOverflowView CoopEmOverflow(uint64_t em)
{
	CoopEmOverflowView v;
	auto rd = [em](uint64_t off) { return *reinterpret_cast<uint64_t*>(em + off); };
	const uint64_t begin = rd(0x20);
	const uint64_t end = rd(0x28);
	const uint64_t cap = rd(0x30);
	if (begin == 0 && end == 0)
	{
		v.valid = true;   // empty vector, never grown
		return v;
	}
	if (begin == 0 || end < begin || cap < end || ((end - begin) & 0xf) != 0)
		return v;
	const uint64_t count = (end - begin) >> 4;
	if (count > 0x100000)
		return v;
	v.begin = begin;
	v.count = static_cast<uint32_t>(count);
	v.valid = true;
	return v;
}

// Generic read-only walker over the WHOLE EntityManager: hash/direct part
// first (every registered entity is linked into exactly one of the 4096
// bucket chains - FUN_1403d93f0), then the overflow vector. fn(entity,
// serialField, part) with part 0 = hash (serialField = chain key), 1 =
// overflow (serialField = entry serial). fn returns false to stop the walk.
// entity may be a stale pointer - callers must range-check before deref.
template <typename F>
static void CoopEmForEach(uint64_t em, F fn)
{
	const uint64_t table = em + 8;
	auto* buckets = *reinterpret_cast<int16_t**>(table);
	auto* chains = *reinterpret_cast<uint8_t**>(table + 8);
	auto* entities = reinterpret_cast<uint64_t*>(table) + 6;
	if (buckets && chains)
	{
		uint32_t iter = 0;
		for (int b = 0; b < 4096; ++b)
		{
			int idx = buckets[b];
			int guard = 0;
			while (idx >= 0)
			{
				if (idx > 0x400000 || ++guard > 200000 || ++iter > 4000000)
				{
					// build9 returned 0 SILENTLY here; that could have been
					// the M5b.3 S1 false negative. Always log it now.
					EmLog("EMWALK guard abort bucket=%d idx=%d iter=%u", b, idx, iter);
					return;
				}
				const uint64_t entity = entities[idx];
				const uint32_t key = *reinterpret_cast<uint32_t*>(chains + (uint64_t)idx * 8);
				if (!fn(entity, key, 0)) return;
				idx = *reinterpret_cast<int16_t*>(chains + (uint64_t)idx * 8 + 4);
			}
		}
	}
	const CoopEmOverflowView ov = CoopEmOverflow(em);
	if (!ov.valid)
	{
		EmLog("EMWALK overflow invalid begin=0x%llx end=0x%llx cap=0x%llx",
			(unsigned long long)*reinterpret_cast<uint64_t*>(em + 0x20),
			(unsigned long long)*reinterpret_cast<uint64_t*>(em + 0x28),
			(unsigned long long)*reinterpret_cast<uint64_t*>(em + 0x30));
		return;
	}
	for (uint32_t i = 0; i < ov.count; ++i)
	{
		const uint64_t entity = *reinterpret_cast<uint64_t*>(ov.begin + (uint64_t)i * 0x10);
		const uint32_t serial = *reinterpret_cast<uint32_t*>(ov.begin + (uint64_t)i * 0x10 + 8);
		if (!fn(entity, serial, 1)) return;
	}
}

static bool CoopOkPtr(uint64_t p)
{
	return p > 0x10000 && p < 0x00007fffffffffffULL;
}

// Overflow-aware census (M5b.3a). Behavior for hash-only entities is
// unchanged; entities registered in the overflow vector (serials 6000+ when
// the direct part is full) are now visible as well.
static uint64_t CoopFindEntity(unsigned long cid, unsigned long ordinal)
{
	const uint64_t base = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
	const uint64_t em = *reinterpret_cast<uint64_t*>(base + 0x1caf788);
	if (!em) return 0;
	uint32_t seen = 0;
	uint64_t found = 0;
	CoopEmForEach(em, [&](uint64_t entity, uint32_t, int) -> bool {
		if (CoopOkPtr(entity)
			&& *reinterpret_cast<uint8_t*>(entity + 0x24) == static_cast<uint8_t>(cid))
		{
			++seen;
			if (seen == ordinal)
			{
				found = entity;
				return false;
			}
		}
		return true;
	});
	return found;
}

// Membership census of cid=0x10 over BOTH EM parts (order-independent, the
// overflow order is not stable across swap-remove). Pure reads. Returns the
// total number of live Players; fills `out` (capacity `cap`) in walk order.
static uint32_t CoopCensusPlayers(uint64_t base, uint64_t* out, uint32_t cap)
{
	const uint64_t em = *reinterpret_cast<uint64_t*>(base + 0x1caf788);
	if (!em) return 0;
	uint32_t total = 0;
	uint32_t kept = 0;
	CoopEmForEach(em, [&](uint64_t entity, uint32_t, int) -> bool {
		if (!CoopOkPtr(entity)
			|| *reinterpret_cast<uint8_t*>(entity + 0x24) != 0x10)
			return true;
		++total;
		if (kept < cap)
			out[kept++] = entity;
		return true;
	});
	return total;
}

// M5b.3a read-only EntityManager census (native coopEmCensus): proves the
// hash/overflow structure against live memory. NO game function is called,
// nothing is written to game memory - this cannot change game state.
static void CoopEmCensusDump(const char* tag)
{
	const uint64_t base = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
	auto rd64 = [](uint64_t a) { return *reinterpret_cast<uint64_t*>(a); };
	auto rd32 = [](uint64_t a) { return *reinterpret_cast<uint32_t*>(a); };
	EmLog("%s em=0x%llx activeEM=0x%llx mode=0x%llx activePlayer=0x%llx",
		tag, (unsigned long long)rd64(base + 0x1caf788),
		(unsigned long long)rd64(base + 0x1cae1d8),
		(unsigned long long)rd64(base + 0x1caf798),
		(unsigned long long)rd64(base + 0x1ca1de0));
	const uint64_t em = rd64(base + 0x1caf788);
	if (!CoopOkPtr(em))
	{
		EmLog("%s abort: em invalid (not in gameplay?)", tag);
		return;
	}
	const uint32_t directCounter = rd32(em + 0x18);
	const uint32_t nextSerial = rd32(base + 0x1c2d450);
	const CoopEmOverflowView ov = CoopEmOverflow(em);
	EmLog("%s directCounter=%u nextSerial=%u(0x%x) nextTarget=%s "
		"overflow begin=0x%llx end=0x%llx cap=0x%llx valid=%d count=%u",
		tag, directCounter, nextSerial, nextSerial,
		directCounter == 6000 ? "overflow" : "hash",
		(unsigned long long)rd64(em + 0x20), (unsigned long long)rd64(em + 0x28),
		(unsigned long long)rd64(em + 0x30), (int)ov.valid, ov.count);

	uint32_t hashLive = 0, hashBad = 0, keyMismatch = 0, hashHighSerial = 0;
	uint32_t maxSerialHash = 0;
	uint32_t ovLive = 0, ovBad = 0, ovSerialMismatch = 0, ovIndexMismatch = 0;
	uint32_t cidHash[256] = {}, cidOv[256] = {};
	uint32_t players = 0;
	uint32_t ovIdx = 0;
	CoopEmForEach(em, [&](uint64_t e, uint32_t serialField, int part) -> bool {
		if (!CoopOkPtr(e))
		{
			if (part == 0) ++hashBad; else ++ovBad;
			return true;
		}
		const uint32_t handle = rd32(e + 0x24);
		const uint32_t cid = handle & 0xff;
		const uint32_t serial = handle >> 8;
		if (part == 0)
		{
			++hashLive;
			++cidHash[cid];
			if (serialField != serial) ++keyMismatch;
			if (serial >= 6000) ++hashHighSerial;
			if (serial > maxSerialHash) maxSerialHash = serial;
		}
		else
		{
			const uint32_t i = ovIdx++;
			++ovLive;
			++cidOv[cid];
			if (serialField != serial) ++ovSerialMismatch;
			if (serialField != 6000 + i) ++ovIndexMismatch;   // info: swap-remove reorders
			if (i < 8 || cid == 0x10)
				EmLog("%s ov[%u] entity=0x%llx serialField=%u entitySerial=%u cid=0x%02x vtable=0x%llx",
					tag, i, (unsigned long long)e, serialField, serial, cid,
					(unsigned long long)rd64(e));
		}
		if (cid == 0x10)
		{
			++players;
			EmLog("%s player part=%d entity=0x%llx handle=0x%08x serial=%u vtable=0x%llx ctrl=0x%llx",
				tag, part, (unsigned long long)e, handle, serial,
				(unsigned long long)rd64(e), (unsigned long long)rd64(e + 0xf10));
		}
		return true;
	});
	EmLog("%s hash: live=%u badPtr=%u keyMismatch=%u highSerial=%u maxSerial=%u",
		tag, hashLive, hashBad, keyMismatch, hashHighSerial, maxSerialHash);
	EmLog("%s overflow: live=%u badPtr=%u serialMismatch=%u indexMismatch=%u "
		"(indexMismatch informational: swap-remove reorders)",
		tag, ovLive, ovBad, ovSerialMismatch, ovIndexMismatch);
	char line[400];
	for (int half = 0; half < 2; ++half)
	{
		const uint32_t* cnt = half ? cidOv : cidHash;
		size_t pos = 0;
		for (int c = 0; c < 256; ++c)
		{
			if (!cnt[c]) continue;
			if (pos && pos < sizeof(line) - 16)
				line[pos++] = ' ';
			pos += (size_t)snprintf(line + pos, sizeof(line) - pos, "%02x=%u",
				c, (unsigned)cnt[c]);
			if (pos >= sizeof(line) - 16) break;
		}
		line[pos] = '\0';
		EmLog("%s %s cid histogram: %s", tag, half ? "overflow" : "hash", line);
	}
	EmLog("%s totals: players=%u liveTotal=%u getCountFormula=%u "
		"(directCounter + overflowCount)", tag, players,
		hashLive + ovLive, directCounter + ov.count);
}

int32_t LuaFunctions::EmCensus(lua_State *L)
{
	if (!L)
	{
		EmLog("CENSUS rejected: no state");
		return 0;
	}
	CoopEmCensusDump("CENSUS");
	return 0;
}

int32_t LuaFunctions::MakeController(lua_State *L)
{
	if (!L || !plua_tostring)
	{
		EmLog("MAKECTRL rejected: state/API missing");
		return 0;
	}
	char* end = nullptr;
	const char* cidText = plua_tostring(L, 1, nullptr);
	const char* ordText = plua_tostring(L, 2, nullptr);
	const char* typeText = plua_tostring(L, 3, nullptr);
	if (!cidText || !ordText || !typeText)
	{
		EmLog("MAKECTRL rejected: need cid, ordinal, type");
		return 0;
	}
	const unsigned long cid = strtoul(cidText, &end, 0);
	if (end == cidText || !end || *end != '\0' || cid > 255)
	{
		EmLog("MAKECTRL rejected: invalid class-id '%s'", cidText);
		return 0;
	}
	const unsigned long ordinal = strtoul(ordText, &end, 10);
	if (end == ordText || !end || *end != '\0' || ordinal == 0 || ordinal > 65535)
	{
		EmLog("MAKECTRL rejected: invalid ordinal '%s'", ordText);
		return 0;
	}
	const unsigned long type = strtoul(typeText, &end, 0);
	if (end == typeText || !end || *end != '\0' || type > 16)
	{
		EmLog("MAKECTRL rejected: invalid type '%s'", typeText);
		return 0;
	}

	const uint64_t entity = CoopFindEntity(cid, ordinal);
	if (!entity)
	{
		EmLog("MAKECTRL cid=0x%02lx ordinal=%lu: entity not found", cid, ordinal);
		return 0;
	}
	const uint64_t ai = *reinterpret_cast<uint64_t*>(entity + 0xf0);
	const uint64_t ctrlBefore = *reinterpret_cast<uint64_t*>(entity + 0xf10);
	EmLog("MAKECTRL cid=0x%02lx ordinal=%lu entity=0x%llx ai=0x%llx ctrl_before=0x%llx type=%lu",
		cid, ordinal, (unsigned long long)entity, (unsigned long long)ai,
		(unsigned long long)ctrlBefore, type);
	if (ctrlBefore != 0)
	{
		EmLog("MAKECTRL skipped: input controller already present");
		return 0;
	}

	const uint64_t base = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
	using MakeControllerFn = void(__fastcall *)(uint64_t, int);
	auto makeController = reinterpret_cast<MakeControllerFn>(base + 0xe003f0);
	makeController(entity, static_cast<int>(type));

	const uint64_t ctrlAfter = *reinterpret_cast<uint64_t*>(entity + 0xf10);
	EmLog("MAKECTRL done entity=0x%llx ctrl_after=0x%llx", (unsigned long long)entity,
		(unsigned long long)ctrlAfter);
	return 0;
}

// M5b second-player research (owner request: the second player must BE Vito, a
// real player entity, not an NPC with its AI silenced). Read-only structural
// probe: walk the GetActivePlayer path decoded from FUN_140c6ff70 and log the
// player entity's class fields so they can be compared against an ambient
// human (cid 0x0e). Never calls anything - pure reads.
int32_t LuaFunctions::InspectPlayer(lua_State *L)
{
	const uint64_t base = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
	const uint64_t gameObjPtr = *reinterpret_cast<uint64_t*>(base + 0x1caf770);
	if (!gameObjPtr)
	{
		EmLog("INSPECT: game object null (not in gameplay yet)");
		return 0;
	}
	const uint64_t playerObj = *reinterpret_cast<uint64_t*>(gameObjPtr + 0x180);
	if (!playerObj)
	{
		EmLog("INSPECT: player object null");
		return 0;
	}
	const uint32_t pindex = *reinterpret_cast<uint32_t*>(playerObj + 0x24);
	const uint64_t mgr = *reinterpret_cast<uint64_t*>(base + 0x31360f8);
	if (!mgr)
	{
		EmLog("INSPECT: wrapper manager null");
		return 0;
	}
	using GetWrapperFn = uint64_t(__fastcall *)(uint64_t, uint32_t);
	auto getWrapper = reinterpret_cast<GetWrapperFn>(base + 0x10c6e60);
	const uint64_t wrapper = getWrapper(mgr, pindex);
	if (!wrapper)
	{
		EmLog("INSPECT: player wrapper null");
		return 0;
	}
	const uint64_t entity = *reinterpret_cast<uint64_t*>(wrapper + 0x10);
	if (entity < 0x10000)
	{
		EmLog("INSPECT: player entity bad 0x%llx", (unsigned long long)entity);
		return 0;
	}
	const uint8_t cid = *reinterpret_cast<uint8_t*>(entity + 0x24);
	const uint64_t vtable = *reinterpret_cast<uint64_t*>(entity);
	const uint64_t ai = *reinterpret_cast<uint64_t*>(entity + 0xf0);
	const uint64_t ctrl = *reinterpret_cast<uint64_t*>(entity + 0xf10);
	const uint64_t vt28 = vtable ? *reinterpret_cast<uint64_t*>(vtable + 0x28) : 0;
	const uint64_t vt48 = vtable ? *reinterpret_cast<uint64_t*>(vtable + 0x48) : 0;
	const uint64_t aiv = ai ? *reinterpret_cast<uint64_t*>(ai) : 0;
	EmLog("INSPECT player entity=0x%llx cid=0x%02x vtable=0x%llx vt28=0x%llx vt48=0x%llx ai=0x%llx aiv=0x%llx ctrl=0x%llx index=%u",
		(unsigned long long)entity, (unsigned)cid, (unsigned long long)vtable,
		(unsigned long long)vt28, (unsigned long long)vt48, (unsigned long long)ai,
		(unsigned long long)aiv, (unsigned long long)ctrl, pindex);
	return 0;
}

// Structural read of an ambient human (same fields as InspectPlayer) so the
// player entity can be diffed against an NPC of class-id cid/ordinal.
int32_t LuaFunctions::InspectEntity(lua_State *L)
{
	if (!L || !plua_tostring)
	{
		EmLog("INSPECTENT rejected: state/API missing");
		return 0;
	}
	const char* cidText = plua_tostring(L, 1, nullptr);
	const char* ordText = plua_tostring(L, 2, nullptr);
	if (!cidText || !ordText)
	{
		EmLog("INSPECTENT rejected: need cid, ordinal");
		return 0;
	}
	char* end = nullptr;
	const unsigned long cid = strtoul(cidText, &end, 0);
	const unsigned long ordinal = strtoul(ordText, &end, 10);
	const uint64_t entity = CoopFindEntity(cid, ordinal);
	if (!entity)
	{
		EmLog("INSPECTENT cid=0x%02lx ordinal=%lu: entity not found", cid, ordinal);
		return 0;
	}
	const uint8_t ecid = *reinterpret_cast<uint8_t*>(entity + 0x24);
	const uint64_t vtable = *reinterpret_cast<uint64_t*>(entity);
	const uint64_t ai = *reinterpret_cast<uint64_t*>(entity + 0xf0);
	const uint64_t ctrl = *reinterpret_cast<uint64_t*>(entity + 0xf10);
	const uint64_t vt28 = vtable ? *reinterpret_cast<uint64_t*>(vtable + 0x28) : 0;
	const uint64_t vt48 = vtable ? *reinterpret_cast<uint64_t*>(vtable + 0x48) : 0;
	const uint64_t aiv = ai ? *reinterpret_cast<uint64_t*>(ai) : 0;
	EmLog("INSPECT human entity=0x%llx cid=0x%02x vtable=0x%llx vt28=0x%llx vt48=0x%llx ai=0x%llx aiv=0x%llx ctrl=0x%llx ordinal=%lu",
		(unsigned long long)entity, (unsigned)ecid, (unsigned long long)vtable,
		(unsigned long long)vt28, (unsigned long long)vt48, (unsigned long long)ai,
		(unsigned long long)aiv, (unsigned long long)ctrl, ordinal);
	return 0;
}

// M5b.2 stage-A runtime preflight (owner-approved read-only inspection).
// Verifies the STATIC spawn-recipe assumptions against the live game BEFORE any
// creation is attempted elsewhere:
//   - game-mode object DAT_141caf798: +8 player-SDS wrapper (name at +0x88,
//     mission pack at +0x218), +0x20 the player entity, +0x28 the world-object
//     template, +0x30 the model controller (FUN_1403f0fb0/FUN_1403ddda0).
//   - player fields the spawn recipe touches: +0x24 handle, +0x28 flags,
//     +0x30 name hash, +0x78 world object (template at spawn, per-entity
//     instance after actor activation), +0xa0 mission pack, +0xa8 stats block,
//     +0xb0 resource pointer, +0xf0 AI, +0xf10 input controller, +0x168 the
//     actor-activation argument, +0x2e8 the cid==0x10 activation sub-object,
//     +0x3b0 the field whose null dereference crashed run 11.
//   - globals: DAT_141ca1de0 (active player), DAT_141c2c3c8 / DAT_141c2ed38
//     (render-create gate / world-init flag), render manager DAT_141cabe20
//     vtable slots +0x178 (create instance) and +0x290 (readiness).
//   - entity manager census of cid=0x10 (must be exactly one before any spawn).
// PURE READS: no game function is called (CoopFindEntity only walks memory).
int32_t LuaFunctions::SpawnPreflight(lua_State *L)
{
	const uint64_t base = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
	auto rd64 = [](uint64_t a) -> uint64_t { return *reinterpret_cast<uint64_t*>(a); };
	auto rd32 = [](uint64_t a) -> uint32_t { return *reinterpret_cast<uint32_t*>(a); };
	auto rd8 = [](uint64_t a) -> uint8_t { return *reinterpret_cast<uint8_t*>(a); };
	auto ok = [](uint64_t p) { return p > 0x10000 && p < 0x00007fffffffffffULL; };
	auto readName = [](uint64_t addr, char* out, size_t cap) {
		size_t i = 0;
		for (; i + 1 < cap; ++i) {
			char c = *reinterpret_cast<char*>(addr + i);
			if (!c) break;
			out[i] = (c >= 32 && c <= 126) ? c : '?';
		}
		out[i] = '\0';
	};

	const uint64_t mode = rd64(base + 0x1caf798);
	EmLog("PREFLIGHT mode=0x%llx", (unsigned long long)mode);
	if (!ok(mode))
	{
		EmLog("PREFLIGHT abort: game-mode object missing (not in gameplay yet)");
		return 0;
	}
	const uint64_t wrapper = rd64(mode + 8);
	const uint64_t player = rd64(mode + 0x20);
	const uint64_t worldTemplate = rd64(mode + 0x28);
	const uint64_t modelCtrl = rd64(mode + 0x30);
	EmLog("PREFLIGHT mode: sdsWrapper=0x%llx player=0x%llx worldTemplate=0x%llx modelCtrl=0x%llx",
		(unsigned long long)wrapper, (unsigned long long)player,
		(unsigned long long)worldTemplate, (unsigned long long)modelCtrl);
	char modelName[33] = {0};
	readName(mode + 0x4c, modelName, sizeof(modelName));
	EmLog("PREFLIGHT mode modelName='%s'", modelName);
	if (ok(wrapper))
	{
		char sdsName[97] = {0};
		readName(wrapper + 0x88, sdsName, sizeof(sdsName));
		EmLog("PREFLIGHT sds: name='%s' missionPack=0x%x objects=0x%llx..0x%llx",
			sdsName, rd32(wrapper + 0x218),
			(unsigned long long)rd64(wrapper + 0x140), (unsigned long long)rd64(wrapper + 0x148));
	}
	if (ok(player))
	{
		EmLog("PREFLIGHT player: vtable=0x%llx handle=0x%08x flags=0x%08x nameHash=0x%llx",
			(unsigned long long)rd64(player), rd32(player + 0x24), rd32(player + 0x28),
			(unsigned long long)rd64(player + 0x30));
		const uint64_t pWorld = rd64(player + 0x78);
		EmLog("PREFLIGHT player: world=0x%llx (template=0x%llx same=%d worldVtable=0x%llx) mission=0x%x stats=0x%llx resource=0x%llx",
			(unsigned long long)pWorld, (unsigned long long)worldTemplate,
			(int)(pWorld == worldTemplate), ok(pWorld) ? (unsigned long long)rd64(pWorld) : 0,
			rd32(player + 0xa0), (unsigned long long)rd64(player + 0xa8),
			(unsigned long long)rd64(player + 0xb0));
		EmLog("PREFLIGHT player: ai=0x%llx ctrl=0x%llx f168=0x%llx f2e8=0x%llx f3b0=0x%llx",
			(unsigned long long)rd64(player + 0xf0), (unsigned long long)rd64(player + 0xf10),
			(unsigned long long)rd64(player + 0x168), (unsigned long long)rd64(player + 0x2e8),
			(unsigned long long)rd64(player + 0x3b0));
	}
	if (ok(worldTemplate))
	{
		EmLog("PREFLIGHT worldTemplate: vtable=0x%llx", (unsigned long long)rd64(worldTemplate));
	}
	EmLog("PREFLIGHT globals: activePlayer=0x%llx noCreateFlag=0x%x worldInitFlag=0x%x",
		(unsigned long long)rd64(base + 0x1ca1de0), (unsigned)rd8(base + 0x1c2c3c8),
		rd32(base + 0x1c2ed38));
	const uint64_t rmVt = rd64(base + 0x1cabe20);
	EmLog("PREFLIGHT renderMgr: vtable=0x%llx createInstance(+0x178)=0x%llx readiness(+0x290)=0x%llx",
		(unsigned long long)rmVt, ok(rmVt) ? (unsigned long long)rd64(rmVt + 0x178) : 0,
		ok(rmVt) ? (unsigned long long)rd64(rmVt + 0x290) : 0);
	const uint64_t em = rd64(base + 0x1caf788);
	if (ok(em))
	{
		EmLog("PREFLIGHT em=0x%llx activeEM=0x%llx countDirect=%d overflow=0x%llx..0x%llx",
			(unsigned long long)em, (unsigned long long)rd64(base + 0x1cae1d8),
			(int)rd32(em + 0x18), (unsigned long long)rd64(em + 0x20),
			(unsigned long long)rd64(em + 0x28));
	}
	for (unsigned long ord = 1; ord <= 8; ++ord)
	{
		const uint64_t e = CoopFindEntity(0x10, ord);
		if (!e)
		{
			EmLog("PREFLIGHT census: cid=0x10 total=%lu", ord - 1);
			break;
		}
		EmLog("PREFLIGHT census: player[%lu]=0x%llx vtable=0x%llx handle=0x%08x ctrl=0x%llx",
			ord, (unsigned long long)e, (unsigned long long)rd64(e), rd32(e + 0x24),
			(unsigned long long)rd64(e + 0xf10));
	}
	return 0;
}

// ---------------------------------------------------------------------------
// M5b.3 controlled second-Player spawn (owner-approved single experiment).
// Implements M5B2_SPAWN_PLAN_20261210.md exactly: S0-S9 atomically inside one
// game-thread tick, one spawn per process, no activation virtual +0x20, no
// generic helpers, no FUN_140e003f0, shared world template is never freed.
//   phase 1 = S0 preconditions + S1 factory + S2 flags + S3 mission pack +
//             S4 name hash ("coop2") + S5 attach + S6 resource lookup +
//             S7 Init (exactly once) + S9 verification
//   phase 2 = survival verify (pure reads)
//   phase 3 = S11 cleanup via canonical destroy FUN_1403b7750
//   phase 4 = post-cleanup observation (pure reads)
// Fail-fast: any check failure during S1-S7 destroys the (partially built)
// second entity and halts; a failure during S9/S10/S11 HALTS the experiment
// WITHOUT blind repair calls (owner rule 9). All results go to em_stats.log.
// ---------------------------------------------------------------------------
namespace
{
	struct CoopSpawnBaseline
	{
		uint64_t vtable = 0;
		uint32_t handle = 0;
		uint32_t flags = 0;
		uint64_t nameHash = 0;
		uint64_t world = 0;
		uint32_t mission = 0;
		uint64_t stats = 0;
		uint64_t resource = 0;
		uint64_t ai = 0;
		uint64_t ctrl = 0;
		uint64_t f168 = 0;
		uint64_t f2e8 = 0;
		uint64_t f3b0 = 0;
	};

	bool g_spawnAttempted = false;   // one-shot: factory called at most once
	bool g_spawnHalted = false;      // after any violation: no more work
	bool g_spawnInited = false;      // S7 completed -> cleanup uses full dtor
	uint64_t g_spawnEntity = 0;
	uint64_t g_spawnMode = 0;
	uint64_t g_spawnPlayer1 = 0;
	uint64_t g_spawnTemplate = 0;
	CoopSpawnBaseline g_spawnBase;

	uint64_t SpawnRd64(uint64_t a) { return *reinterpret_cast<uint64_t*>(a); }
	uint32_t SpawnRd32(uint64_t a) { return *reinterpret_cast<uint32_t*>(a); }
	bool SpawnOkPtr(uint64_t p) { return p > 0x10000 && p < 0x00007fffffffffffULL; }

	CoopSpawnBaseline SpawnSnapshot(uint64_t p)
	{
		CoopSpawnBaseline b;
		b.vtable = SpawnRd64(p);
		b.handle = SpawnRd32(p + 0x24);
		b.flags = SpawnRd32(p + 0x28);
		b.nameHash = SpawnRd64(p + 0x30);
		b.world = SpawnRd64(p + 0x78);
		b.mission = SpawnRd32(p + 0xa0);
		b.stats = SpawnRd64(p + 0xa8);
		b.resource = SpawnRd64(p + 0xb0);
		b.ai = SpawnRd64(p + 0xf0);
		b.ctrl = SpawnRd64(p + 0xf10);
		b.f168 = SpawnRd64(p + 0x168);
		b.f2e8 = SpawnRd64(p + 0x2e8);
		b.f3b0 = SpawnRd64(p + 0x3b0);
		return b;
	}

	void SpawnLogBaseline(const char* tag, const CoopSpawnBaseline& b)
	{
		EmLog("%s vtable=0x%llx handle=0x%08x flags=0x%08x nameHash=0x%llx world=0x%llx "
			"mission=0x%x stats=0x%llx resource=0x%llx ai=0x%llx ctrl=0x%llx "
			"f168=0x%llx f2e8=0x%llx f3b0=0x%llx",
			tag, (unsigned long long)b.vtable, b.handle, b.flags,
			(unsigned long long)b.nameHash, (unsigned long long)b.world, b.mission,
			(unsigned long long)b.stats, (unsigned long long)b.resource,
			(unsigned long long)b.ai, (unsigned long long)b.ctrl,
			(unsigned long long)b.f168, (unsigned long long)b.f2e8,
			(unsigned long long)b.f3b0);
	}

	// Hard invariants of player 1 (active player must stay exactly this object,
	// with its vtable, handle, shared template world and input controller).
	bool SpawnPlayer1Intact(uint64_t base, const char* tag)
	{
		if (SpawnRd64(base + 0x1ca1de0) != g_spawnPlayer1)
		{
			EmLog("%s FAIL: activePlayer changed 0x%llx != 0x%llx", tag,
				(unsigned long long)SpawnRd64(base + 0x1ca1de0),
				(unsigned long long)g_spawnPlayer1);
			return false;
		}
		if (SpawnRd64(g_spawnMode + 0x20) != g_spawnPlayer1)
		{
			EmLog("%s FAIL: mode+0x20 changed 0x%llx != 0x%llx", tag,
				(unsigned long long)SpawnRd64(g_spawnMode + 0x20),
				(unsigned long long)g_spawnPlayer1);
			return false;
		}
		const CoopSpawnBaseline now = SpawnSnapshot(g_spawnPlayer1);
		if (now.vtable != g_spawnBase.vtable || now.handle != g_spawnBase.handle
			|| now.world != g_spawnBase.world || now.ctrl != g_spawnBase.ctrl)
		{
			SpawnLogBaseline("M5B3 P1 baseline", g_spawnBase);
			SpawnLogBaseline("M5B3 P1 now     ", now);
			EmLog("%s FAIL: player1 vtable/handle/world/ctrl drifted", tag);
			return false;
		}
		return true;
	}

	// M5b.3a: membership census instead of traversal-order ordinals. Matches
	// by entity pointer over BOTH EM parts (overflow order is not stable).
	// p2 == 0 means "exactly player1" is expected. Pure reads + log.
	bool SpawnCensusExactly(uint64_t base, uint64_t p1, uint64_t p2, const char* tag)
	{
		uint64_t found[4] = {};
		const uint32_t total = CoopCensusPlayers(base, found, 4);
		bool has1 = false, has2 = false;
		for (uint32_t i = 0; i < total && i < 4; ++i)
		{
			if (found[i] == p1) has1 = true;
			if (p2 && found[i] == p2) has2 = true;
		}
		const uint32_t expect = p2 ? 2 : 1;
		const bool ok = total == expect && has1 && (!p2 || has2);
		EmLog("%s census total=%u expect=%u p1=%d p2=%d", tag, total, expect,
			(int)has1, (int)has2);
		return ok;
	}

	void SpawnHalt(const char* reason)
	{
		g_spawnHalted = true;
		EmLog("M5B3_HALTED reason='%s' - no further phases will execute", reason);
	}

	// Canonical destroy (EM broadcast, flags |= 0x400, optional +0x28 only when
	// bit5 set - ours never sets it - then the deleting destructor chain).
	void SpawnDestroySecond(uint64_t base, const char* tag)
	{
		if (!SpawnOkPtr(g_spawnEntity))
			return;
		const uint32_t flags = SpawnRd32(g_spawnEntity + 0x28);
		if (flags & 0x800)
		{
			// Never free the shared template through the dtor's 0x800 branch.
			EmLog("%s REFUSED: second entity flags=0x%08x has 0x800; leaving object "
				"in place for analysis (no blind repair)", tag, flags);
			g_spawnEntity = 0;
			return;
		}
		EmLog("%s destroy second=0x%llx flags=0x%08x (inited=%d)",
			tag, (unsigned long long)g_spawnEntity, flags, (int)g_spawnInited);
		using DestroyFn = void(__fastcall *)(uint64_t);
		reinterpret_cast<DestroyFn>(base + 0x3b7750)(g_spawnEntity);
		EmLog("%s destroy returned", tag);
		g_spawnEntity = 0;
	}

	int SpawnFail(uint64_t base, const char* stage, const char* why, bool destroySecond)
	{
		EmLog("M5B3_ABORT stage=%s why='%s'", stage, why);
		if (destroySecond)
			SpawnDestroySecond(base, "M5B3_ABORT_CLEANUP");
		SpawnHalt(stage);
		return 0;
	}

	int SpawnPhaseSpawn(lua_State* L)
	{
		(void)L;
		const uint64_t base = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
		EmLog("M5B3_SPAWN begin (one-shot=%d halted=%d)", (int)g_spawnAttempted, (int)g_spawnHalted);
		if (!ScriptSystem::InGameThreadTickScope())
			return SpawnFail(base, "S0", "not in game-thread detour tick", false);
		if (g_spawnAttempted)
			return SpawnFail(base, "S0", "one-shot: spawn already attempted in this process", false);
		g_spawnAttempted = true;

		// ---- S0 preconditions (pure reads, nothing created yet) ----
		const uint64_t mode = SpawnRd64(base + 0x1caf798);
		if (!SpawnOkPtr(mode)) return SpawnFail(base, "S0", "game-mode object missing", false);
		const uint64_t player = SpawnRd64(mode + 0x20);
		if (!SpawnOkPtr(player)) return SpawnFail(base, "S0", "mode+0x20 player missing", false);
		if (SpawnRd64(player) != base + 0x184c060)
			return SpawnFail(base, "S0", "player1 vtable is not the Player vtable", false);
		if (SpawnRd64(base + 0x1ca1de0) != player)
			return SpawnFail(base, "S0", "activePlayer != mode+0x20", false);
		const uint64_t em = SpawnRd64(base + 0x1caf788);
		if (!SpawnOkPtr(em) || SpawnRd64(base + 0x1cae1d8) != em)
			return SpawnFail(base, "S0", "EntityManager/activeEM mismatch", false);
		if (!SpawnCensusExactly(base, player, 0, "M5B3_S0"))
			return SpawnFail(base, "S0", "census: expected exactly player1 (membership)", false);
		EmLog("M5B3_S0 em directCounter=%u nextSerial=%u overflowCount=%u",
			SpawnRd32(em + 0x18), SpawnRd32(base + 0x1c2d450),
			CoopEmOverflow(em).count);
		const uint64_t wrapper = SpawnRd64(mode + 8);
		const uint64_t worldTemplate = SpawnRd64(mode + 0x28);
		if (!SpawnOkPtr(wrapper) || !SpawnOkPtr(worldTemplate))
			return SpawnFail(base, "S0", "SDS wrapper or world template missing", false);
		const uint32_t missionPack = SpawnRd32(wrapper + 0x218);
		if (SpawnRd64(player + 0x78) != worldTemplate)
			return SpawnFail(base, "S0", "player1 world != mode template (layout changed)", false);

		g_spawnMode = mode;
		g_spawnPlayer1 = player;
		g_spawnTemplate = worldTemplate;
		g_spawnBase = SpawnSnapshot(player);
		SpawnLogBaseline("M5B3_S0 player1", g_spawnBase);
		EmLog("M5B3_S0 mode=0x%llx template=0x%llx missionPack=0x%x modelName='%s'",
			(unsigned long long)mode, (unsigned long long)worldTemplate, missionPack,
			reinterpret_cast<const char*>(mode + 0x4c));

		// ---- S1 factory: entity = FUN_1403a4de0(0x10) ----
		using FactoryFn = uint64_t(__fastcall *)(int);
		const uint64_t entity = reinterpret_cast<FactoryFn>(base + 0x3a4de0)(0x10);
		EmLog("M5B3_S1 factory returned entity=0x%llx", (unsigned long long)entity);
		if (!SpawnOkPtr(entity)) return SpawnFail(base, "S1", "factory returned null", false);
		g_spawnEntity = entity;
		if (SpawnRd64(entity) != base + 0x184c060)
			return SpawnFail(base, "S1", "second entity vtable != Player vtable", true);
		if (*reinterpret_cast<uint8_t*>(entity + 0x24) != 0x10)
			return SpawnFail(base, "S1", "second entity cid != 0x10", true);
		const uint32_t handle2 = SpawnRd32(entity + 0x24);
		EmLog("M5B3_S1 second handle=0x%08x serial=%u cid=0x%02x nextSerialAfter=%u",
			handle2, handle2 >> 8, handle2 & 0xff, SpawnRd32(base + 0x1c2d450));
		if (handle2 == g_spawnBase.handle)
			return SpawnFail(base, "S1", "second handle duplicates player1 (serial not unique)", true);
		CoopEmCensusDump("M5B3_S1 census");
		if (!SpawnCensusExactly(base, player, entity, "M5B3_S1"))
			return SpawnFail(base, "S1", "second entity not registered (membership census)", true);
		if (!SpawnPlayer1Intact(base, "M5B3_S1"))
			return SpawnFail(base, "S1", "player1 invariant after factory", true);
		EmLog("M5B3_S1 OK entity=0x%llx vtable=0x%llx handle=0x%08x (p1 handle=0x%08x)",
			(unsigned long long)entity, (unsigned long long)SpawnRd64(entity),
			handle2, g_spawnBase.handle);

		// ---- S2 flags: (flags & ~0x40) | 0x10000, never 0x800 ----
		const uint32_t flagsBefore = SpawnRd32(entity + 0x28);
		if (flagsBefore & 0x800)
			return SpawnFail(base, "S2", "ctor set flag 0x800 (template-free branch) - refusing", true);
		const uint32_t flagsNew = (flagsBefore & 0xffffffbfu) | 0x10000u;
		*reinterpret_cast<uint32_t*>(entity + 0x28) = flagsNew;
		if (SpawnRd32(entity + 0x28) != flagsNew)
			return SpawnFail(base, "S2", "flags readback mismatch", true);
		if (flagsNew & 0x800)
			return SpawnFail(base, "S2", "0x800 set by our own mask (impossible) - refusing", true);
		EmLog("M5B3_S2 OK flags 0x%08x -> 0x%08x", flagsBefore, flagsNew);

		// ---- S3 mission pack id ----
		*reinterpret_cast<uint32_t*>(entity + 0xa0) = missionPack;
		if (SpawnRd32(entity + 0xa0) != missionPack)
			return SpawnFail(base, "S3", "mission pack readback mismatch", true);
		EmLog("M5B3_S3 OK missionPack=0x%x mode+0x48=0x%llx (re-handle NOT called)",
			missionPack, (unsigned long long)SpawnRd64(mode + 0x48));

		// ---- S4 name hash via the game's own path (unique name "coop2") ----
		using SetNameFn = void(__fastcall *)(uint64_t, const char*);
		reinterpret_cast<SetNameFn>(base + 0x3b9570)(entity, "coop2");
		const uint64_t nameHash2 = SpawnRd64(entity + 0x30);
		if (nameHash2 == 0 || nameHash2 == g_spawnBase.nameHash)
			return SpawnFail(base, "S4", "name hash zero or collides with player1", true);
		if (!SpawnPlayer1Intact(base, "M5B3_S4"))
			return SpawnFail(base, "S4", "player1 invariant after rename", true);
		EmLog("M5B3_S4 OK nameHash=0x%llx (p1=0x%llx)",
			(unsigned long long)nameHash2, (unsigned long long)g_spawnBase.nameHash);

		// ---- S5 attach shared world template (9-byte setter) ----
		using AttachFn = uint64_t(__fastcall *)(uint64_t, uint64_t);
		const uint64_t oldWorld = reinterpret_cast<AttachFn>(base + 0x3b91b0)(entity, worldTemplate);
		if (SpawnRd64(entity + 0x78) != worldTemplate)
			return SpawnFail(base, "S5", "world attach readback mismatch", true);
		EmLog("M5B3_S5 OK world=0x%llx oldWorld=0x%llx",
			(unsigned long long)worldTemplate, (unsigned long long)oldWorld);

		// ---- S6 resource lookup (read-only; null resource is legal) ----
		using LookupFn = uint64_t(__fastcall *)(uint64_t, int, const char*);
		const uint64_t resMgrRoot = SpawnRd64(base + 0x1caf760);
		if (!SpawnOkPtr(resMgrRoot))
			return SpawnFail(base, "S6", "resource manager root missing", true);
		const uint64_t resMgr = SpawnRd64(resMgrRoot + 0xa0);
		if (!SpawnOkPtr(resMgr))
			return SpawnFail(base, "S6", "resource manager +0xa0 missing", true);
		uint64_t resource = reinterpret_cast<LookupFn>(base + 0x3e9350)(
			resMgr, 0x10, reinterpret_cast<const char*>(mode + 0x4c));
		EmLog("M5B3_S6 lookup modelName -> resource=0x%llx", (unsigned long long)resource);
		if (!SpawnOkPtr(resource))
		{
			resource = reinterpret_cast<LookupFn>(base + 0x3e9350)(resMgr, 0x10, "VITPRA");
			EmLog("M5B3_S6 fallback VITPRA -> resource=0x%llx", (unsigned long long)resource);
		}
		if (SpawnRd64(entity + 0xa8) == 0)
			return SpawnFail(base, "S6", "stats block +0xa8 missing before Init", true);

		// ---- S7 Init exactly once: FUN_140dac9c0(entity, resource) ----
		using InitFn = void(__fastcall *)(uint64_t, uint64_t);
		reinterpret_cast<InitFn>(base + 0xdac9c0)(entity, resource);
		g_spawnInited = true;
		EmLog("M5B3_S7 Init returned entity=0x%llx resource=0x%llx b0=0x%llx",
			(unsigned long long)entity, (unsigned long long)resource,
			(unsigned long long)SpawnRd64(entity + 0xb0));
		const uint64_t expectB0 = SpawnOkPtr(resource) ? resource + 8 : SpawnRd64(entity + 0xa8);
		if (SpawnRd64(entity + 0xb0) != expectB0)
			EmLog("M5B3_S7 WARN: +0xb0=0x%llx differs from expected 0x%llx (logged, not fatal)",
				(unsigned long long)SpawnRd64(entity + 0xb0), (unsigned long long)expectB0);
		if (!SpawnPlayer1Intact(base, "M5B3_S7"))
			return SpawnFail(base, "S7", "player1 invariant after Init", true);

		// ---- S9 post-spawn verification (pure reads) ----
		const CoopSpawnBaseline b2 = SpawnSnapshot(entity);
		SpawnLogBaseline("M5B3_S9 player2", b2);
		if (!SpawnCensusExactly(base, player, entity, "M5B3_S9"))
			return SpawnFail(base, "S9", "census != exactly {player1, player2} (membership)", false);
		if (b2.vtable != base + 0x184c060 || b2.handle == g_spawnBase.handle
			|| b2.world != worldTemplate || (b2.flags & 0x800))
			return SpawnFail(base, "S9", "player2 fields inconsistent", false);
		if (!SpawnPlayer1Intact(base, "M5B3_S9"))
			return SpawnFail(base, "S9", "player1 invariant after full spawn", false);
		EmLog("M5B3_SPAWN_OK entity=0x%llx handle=0x%08x nameHash=0x%llx ctrl=0x%llx f3b0=0x%llx",
			(unsigned long long)entity, b2.handle, (unsigned long long)b2.nameHash,
			(unsigned long long)b2.ctrl, (unsigned long long)b2.f3b0);
		return 0;
	}

	int SpawnPhaseVerify(uint64_t base, int phase)
	{
		// Survival / post-cleanup observation: pure reads only.
		if (!SpawnPlayer1Intact(base, phase == 2 ? "M5B3_VERIFY" : "M5B3_POST"))
		{
			SpawnHalt(phase == 2 ? "survival player1 invariant" : "post-cleanup player1 invariant");
			return 0;
		}
		const CoopSpawnBaseline p1 = SpawnSnapshot(g_spawnPlayer1);
		if (phase == 2)
		{
			if (!SpawnOkPtr(g_spawnEntity))
				return SpawnFail(base, "S10", "second entity pointer lost", false);
			const CoopSpawnBaseline b2 = SpawnSnapshot(g_spawnEntity);
			const bool censusOk = SpawnCensusExactly(base, g_spawnPlayer1, g_spawnEntity,
				"M5B3_VERIFY");
			const bool ok = b2.vtable == base + 0x184c060
				&& *reinterpret_cast<uint8_t*>(g_spawnEntity + 0x24) == 0x10
				&& b2.handle != p1.handle && b2.world == g_spawnTemplate
				&& (b2.flags & 0x800) == 0
				&& censusOk;
			EmLog("M5B3_VERIFY ok=%d p2 flags=0x%08x handle=0x%08x world=0x%llx ctrl=0x%llx "
				"p1 flags=0x%08x pos-unchanged-fields=%d",
				(int)ok, b2.flags, b2.handle, (unsigned long long)b2.world,
				(unsigned long long)b2.ctrl, p1.flags, (int)(p1.flags == g_spawnBase.flags));
			if (!ok)
			{
				SpawnLogBaseline("M5B3_VERIFY p2", b2);
				SpawnHalt("survival second-entity invariant");
			}
			return 0;
		}
		// phase 4: second entity must be gone, census exactly one, template alive.
		const bool censusOk = SpawnCensusExactly(base, g_spawnPlayer1, 0, "M5B3_POST");
		const uint64_t tv = SpawnRd64(g_spawnTemplate);
		const bool ok = censusOk
			&& p1.world == g_spawnTemplate && tv == 0x14188e270;
		EmLog("M5B3_POST ok=%d p1.world=0x%llx templateVtable=0x%llx",
			(int)ok, (unsigned long long)p1.world, (unsigned long long)tv);
		if (!ok)
			SpawnHalt("post-cleanup census/template invariant");
		return 0;
	}

	int SpawnPhaseCleanup(uint64_t base)
	{
		if (!SpawnOkPtr(g_spawnEntity))
			return SpawnFail(base, "S11", "no second entity to clean up", false);
		if (!g_spawnInited)
			return SpawnFail(base, "S11", "spawn never completed S7 - refusing scheduled cleanup", false);
		// Re-verify player 1 before touching anything.
		if (!SpawnPlayer1Intact(base, "M5B3_S11_pre"))
			return SpawnFail(base, "S11", "player1 invariant before cleanup", false);
		const CoopSpawnBaseline b2 = SpawnSnapshot(g_spawnEntity);
		if (b2.vtable != base + 0x184c060 || b2.world != g_spawnTemplate || (b2.flags & 0x800))
			return SpawnFail(base, "S11", "second entity changed unexpectedly - no blind destroy", false);
		SpawnDestroySecond(base, "M5B3_CLEANUP");
		const bool censusOk = SpawnCensusExactly(base, g_spawnPlayer1, 0, "M5B3_CLEANUP_census");
		const bool p1Ok = SpawnPlayer1Intact(base, "M5B3_CLEANUP_post");
		const uint64_t tv = SpawnRd64(g_spawnTemplate);
		EmLog("M5B3_CLEANUP_%s templateVtable=0x%llx",
			(censusOk && p1Ok && tv == 0x14188e270) ? "OK" : "FAIL",
			(unsigned long long)tv);
		if (!(censusOk && p1Ok && tv == 0x14188e270))
			SpawnHalt("cleanup verification");
		return 0;
	}
}

// ---------------------------------------------------------------------------
// M5c.4 runtime tick discovery + stock-producer input snapshots.
//
// Diagnostic-only build for the owner-approved M5c.4 experiment. There is NO
// call into Player update/producer except the original trampoline reached by
// the engine's own call, and no write to any game object. In particular this
// code never synthesizes S, never changes +0x3dc, never activates an entity,
// and never drives p2. The M5b.3b spawn schedule/protocol remains unchanged.
//
// Hot paths use fixed storage and atomics; file output is deferred to the 2 Hz
// game-thread diagnostic dump. A full table or snapshot budget is counted and
// printed, never silently overwritten. Counts remain atomic even on overflow.
// ---------------------------------------------------------------------------
namespace
{
	constexpr size_t kM5C4MaxEntities = 32;
	constexpr size_t kM5C4MaxSnapshots = 8;
	constexpr size_t kM5C4WindowOffset = 0x318;
	constexpr size_t kM5C4WindowSize = 0x200; // through Player+0x517 inclusive

	using M5C4UpdateFn = void(__fastcall *)(uint64_t, float);
	using M5C4ProducerFn = uint64_t(__fastcall *)(uint64_t, uint64_t, uint64_t, float);
	M5C4UpdateFn g_m5c4UpdateOriginal = nullptr;
	M5C4ProducerFn g_m5c4ProducerOriginal = nullptr;
	std::atomic<int> g_m5c4UpdateHook{0};
	std::atomic<int> g_m5c4ProducerHook{0};
	thread_local uint32_t g_m5c4UpdateDepth = 0;

	enum M5C4InstallStatus : int32_t {
		kM5C4NotAttempted = 0,
		kM5C4Installed = 1,
		kM5C4RefusedActivePlayer = -2,
		kM5C4RefusedVtable = -3,
		kM5C4RefusedPrologue = -4,
		kM5C4RefusedTrampoline = -5,
		kM5C4RefusedTargetProtect = -6,
	};
	std::atomic<int32_t> g_m5c4InstallStatus{kM5C4NotAttempted};
	std::atomic<int32_t> g_m5c4InstallReported{0};

	std::atomic<uint64_t> g_m5c4LogSequence{0};
	std::atomic<uint64_t> g_m5c4UpdateTotal{0};
	std::atomic<uint64_t> g_m5c4ProducerTotal{0};
	std::atomic<uint64_t> g_m5c4TableOverflow{0};
	std::atomic<uint64_t> g_m5c4BadThis{0};
	std::atomic<uint64_t> g_m5c4VtableMismatch{0};
	std::atomic<uint64_t> g_m5c4IdentityChanges{0};
	std::atomic<uint64_t> g_m5c4ProducerArgMismatch{0};
	std::atomic<uint64_t> g_m5c4SnapshotDropped{0};
	std::atomic<uint64_t> g_m5c4SnapshotCompleted{0};
	std::atomic<uint64_t> g_m5c4RequestsRefused{0};

	std::atomic<uint64_t> g_m5c4P1{0};
	std::atomic<uint64_t> g_m5c4P2{0};
	std::atomic<uint32_t> g_m5c4P1Handle{0};
	std::atomic<uint32_t> g_m5c4P2Handle{0};

	struct M5C4EntityRecord
	{
		std::atomic<uint32_t> published{0};
		uint64_t entity = 0;
		uint64_t firstVtable = 0;
		uint32_t firstHandle = 0;
		uint32_t firstTick = 0;
		uint64_t firstQpc = 0;
		uint64_t firstUpdateSequence = 0;
		std::atomic<uint64_t> updateCount{0};
		std::atomic<uint64_t> producerCount{0};
		std::atomic<uint64_t> lastQpc{0};
		std::atomic<uint64_t> lastUpdateSequence{0};
		std::atomic<uint32_t> lastTick{0};
		std::atomic<uint32_t> lastHandle{0};
		std::atomic<uint64_t> lastVtable{0};
		std::atomic<uint32_t> lastThread{0};
		std::atomic<uint64_t> firstS{0};
		std::atomic<uint64_t> firstRawVec{0};
		std::atomic<uint64_t> lastS{0};
		std::atomic<uint64_t> lastRawVec{0};
		std::atomic<uint64_t> producerQpcFirst{0};
		std::atomic<uint64_t> producerQpcLast{0};
	};
	M5C4EntityRecord g_m5c4Records[kM5C4MaxEntities];
	std::mutex g_m5c4RecordMutex;

	struct M5C4Snapshot
	{
		std::atomic<uint32_t> ready{0};
		bool logged = false;
		uint32_t requestId = 0;
		uint64_t entity = 0;
		uint64_t s = 0;
		uint64_t rawVec = 0;
		uint32_t handle = 0;
		uint32_t tickBefore = 0;
		uint32_t tickAfter = 0;
		uint32_t threadId = 0;
		uint64_t qpcBefore = 0;
		uint64_t qpcAfter = 0;
		float dt = 0.0f;
		unsigned char before[kM5C4WindowSize] = {};
		unsigned char after[kM5C4WindowSize] = {};
	};
	M5C4Snapshot g_m5c4Snapshots[kM5C4MaxSnapshots];
	std::atomic<uint32_t> g_m5c4SnapshotAllocated{0};
	std::atomic<uint32_t> g_m5c4SnapshotRequestId{0};
	std::atomic<int> g_m5c4SnapshotPending{0};

	void M5C4LogLine(const char* line)
	{
		// Deliberately bypass EmLog's 512-byte buffer: raw 512-byte windows need
		// >1 KiB. LogToFile itself has a checked 32 KiB buffer and a mutex.
		const uint64_t seq = g_m5c4LogSequence.fetch_add(1) + 1;
		M2DEScriptHook::instance()->LogToFile(
			"hook_m0_markers/em_stats.log", "M5C4 ls=%llu %s",
			(unsigned long long)seq, line ? line : "<null>");
	}

	void M5C4Logf(const char* fmt, ...)
	{
		char line[3072];
		va_list ap;
		va_start(ap, fmt);
		vsnprintf(line, sizeof(line), fmt, ap);
		va_end(ap);
		line[sizeof(line) - 1] = '\0';
		M5C4LogLine(line);
	}

	uint64_t M5C4Base()
	{
		return reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
	}

	uint32_t M5C4EngineTick(uint64_t base)
	{
		const uint64_t game = *reinterpret_cast<uint64_t*>(base + 0x1caf770);
		return CoopOkPtr(game) ? *reinterpret_cast<uint32_t*>(game + 0xc) : 0;
	}

	M5C4EntityRecord* M5C4RecordFor(uint64_t entity, uint64_t qpc, uint32_t tick,
		uint64_t vtable, uint32_t handle, uint64_t sequence)
	{
		for (size_t i = 0; i < kM5C4MaxEntities; ++i)
		{
			M5C4EntityRecord& r = g_m5c4Records[i];
			if (r.published.load(std::memory_order_acquire) && r.entity == entity)
				return &r;
		}

		// Only a previously unseen pointer takes this lock. Initialization is
		// complete before publication; a racing first caller rescans under lock.
		std::lock_guard<std::mutex> lock(g_m5c4RecordMutex);
		for (size_t i = 0; i < kM5C4MaxEntities; ++i)
		{
			M5C4EntityRecord& r = g_m5c4Records[i];
			if (r.published.load(std::memory_order_acquire) && r.entity == entity)
				return &r;
		}
		for (size_t i = 0; i < kM5C4MaxEntities; ++i)
		{
			M5C4EntityRecord& r = g_m5c4Records[i];
			if (r.published.load(std::memory_order_relaxed))
				continue;
			r.entity = entity;
			r.firstVtable = vtable;
			r.firstHandle = handle;
			r.firstTick = tick;
			r.firstQpc = qpc;
			r.firstUpdateSequence = sequence;
			r.lastQpc.store(qpc, std::memory_order_relaxed);
			r.lastUpdateSequence.store(sequence, std::memory_order_relaxed);
			r.lastTick.store(tick, std::memory_order_relaxed);
			r.lastHandle.store(handle, std::memory_order_relaxed);
			r.lastVtable.store(vtable, std::memory_order_relaxed);
			r.lastThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
			r.published.store(1, std::memory_order_release);
			return &r;
		}
		g_m5c4TableOverflow.fetch_add(1);
		return nullptr;
	}

	void M5C4UpdateDetour(uint64_t entity, float dt)
	{
		(void)dt; // forwarded unchanged below; never sampled or recomputed
		const uint64_t sequence = g_m5c4UpdateTotal.fetch_add(1) + 1;
		LARGE_INTEGER qpcValue;
		QueryPerformanceCounter(&qpcValue);
		const uint64_t qpc = static_cast<uint64_t>(qpcValue.QuadPart);
		const uint64_t base = M5C4Base();
		const uint32_t tick = M5C4EngineTick(base);
		uint64_t vtable = 0;
		uint32_t handle = 0;
		if (!CoopOkPtr(entity))
			g_m5c4BadThis.fetch_add(1);
		else
		{
			vtable = *reinterpret_cast<uint64_t*>(entity);
			if (vtable != base + 0x184c060)
				g_m5c4VtableMismatch.fetch_add(1);
			else
				handle = *reinterpret_cast<uint32_t*>(entity + 0x24);
		}
		M5C4EntityRecord* r = M5C4RecordFor(entity, qpc, tick, vtable, handle, sequence);
		if (r)
		{
			r->updateCount.fetch_add(1);
			r->lastQpc.store(qpc, std::memory_order_relaxed);
			r->lastUpdateSequence.store(sequence, std::memory_order_relaxed);
			r->lastTick.store(tick, std::memory_order_relaxed);
			r->lastHandle.store(handle, std::memory_order_relaxed);
			r->lastVtable.store(vtable, std::memory_order_relaxed);
			r->lastThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
			if (handle != r->firstHandle)
				g_m5c4IdentityChanges.fetch_add(1);
		}
		++g_m5c4UpdateDepth;
		g_m5c4UpdateOriginal(entity, dt);
		--g_m5c4UpdateDepth;
	}

	int M5C4TrySnapshot(uint64_t entity, uint64_t s, uint64_t rawVec, float dt,
		uint64_t qpc, uint32_t tick)
	{
		if (g_m5c4UpdateDepth != 1 || !g_m5c4SnapshotPending.load(std::memory_order_acquire))
			return -1;
		const uint64_t base = M5C4Base();
		const uint64_t p1 = g_m5c4P1.load(std::memory_order_acquire);
		const uint32_t p1Handle = g_m5c4P1Handle.load(std::memory_order_acquire);
		const bool eligible = p1 != 0 && entity == p1
			&& *reinterpret_cast<uint64_t*>(base + 0x1ca1de0) == p1
			&& CoopOkPtr(entity) && *reinterpret_cast<uint64_t*>(entity) == base + 0x184c060
			&& *reinterpret_cast<uint32_t*>(entity + 0x24) == p1Handle
			&& s == entity + 0x338 && rawVec == entity + 0x330;
		if (!eligible)
			return -1;

		const uint32_t requestId = g_m5c4SnapshotRequestId.load(std::memory_order_acquire);
		int expected = 1;
		if (!g_m5c4SnapshotPending.compare_exchange_strong(expected, 0, std::memory_order_acq_rel))
			return -1;
		const uint32_t index = g_m5c4SnapshotAllocated.fetch_add(1);
		if (index >= kM5C4MaxSnapshots)
		{
			g_m5c4SnapshotDropped.fetch_add(1);
			return -1;
		}
		M5C4Snapshot& snap = g_m5c4Snapshots[index];
		snap.requestId = requestId;
		snap.entity = entity;
		snap.s = s;
		snap.rawVec = rawVec;
		snap.handle = p1Handle;
		snap.tickBefore = tick;
		snap.threadId = GetCurrentThreadId();
		snap.qpcBefore = qpc;
		snap.dt = dt;
		memcpy(snap.before, reinterpret_cast<const void*>(entity + kM5C4WindowOffset),
			kM5C4WindowSize);
		return static_cast<int>(index);
	}

	uint64_t M5C4ProducerDetour(uint64_t entity, uint64_t s, uint64_t rawVec, float dt)
	{
		const uint64_t sequence = g_m5c4ProducerTotal.fetch_add(1) + 1;
		LARGE_INTEGER qpcValue;
		QueryPerformanceCounter(&qpcValue);
		const uint64_t qpc = static_cast<uint64_t>(qpcValue.QuadPart);
		const uint64_t base = M5C4Base();
		const uint32_t tick = M5C4EngineTick(base);
		uint64_t vtable = 0;
		uint32_t handle = 0;
		if (CoopOkPtr(entity))
		{
			vtable = *reinterpret_cast<uint64_t*>(entity);
			if (vtable == base + 0x184c060)
				handle = *reinterpret_cast<uint32_t*>(entity + 0x24);
		}
		M5C4EntityRecord* r = M5C4RecordFor(entity, qpc, tick, vtable, handle, 0);
		if (r)
		{
			const uint64_t previous = r->producerCount.fetch_add(1);
			if (previous == 0)
			{
				r->firstS.store(s, std::memory_order_relaxed);
				r->firstRawVec.store(rawVec, std::memory_order_relaxed);
				r->producerQpcFirst.store(qpc, std::memory_order_relaxed);
			}
			r->lastS.store(s, std::memory_order_relaxed);
			r->lastRawVec.store(rawVec, std::memory_order_relaxed);
			r->producerQpcLast.store(qpc, std::memory_order_relaxed);
		}
		(void)sequence;
		if (s != entity + 0x338 || rawVec != entity + 0x330)
			g_m5c4ProducerArgMismatch.fetch_add(1);

		const int snapshot = M5C4TrySnapshot(entity, s, rawVec, dt, qpc, tick);
		// FUN_1400d0f30 returns a value (decompiled as return 1); preserve it
		// across the after-snapshot bookkeeping exactly as the original ABI does.
		const uint64_t producerResult = g_m5c4ProducerOriginal(entity, s, rawVec, dt);
		if (snapshot >= 0)
		{
			M5C4Snapshot& snap = g_m5c4Snapshots[snapshot];
			LARGE_INTEGER afterQpc;
			QueryPerformanceCounter(&afterQpc);
			snap.qpcAfter = static_cast<uint64_t>(afterQpc.QuadPart);
			snap.tickAfter = M5C4EngineTick(base);
			memcpy(snap.after, reinterpret_cast<const void*>(entity + kM5C4WindowOffset),
				kM5C4WindowSize);
			snap.ready.store(1, std::memory_order_release);
			g_m5c4SnapshotCompleted.fetch_add(1);
		}
		return producerResult;
	}

	unsigned char* M5C4MakeTrampoline(unsigned char* target, size_t prologue)
	{
		auto* tramp = static_cast<unsigned char*>(VirtualAlloc(
			nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
		if (!tramp)
			return nullptr;
		memcpy(tramp, target, prologue);
		// Both copied prologues set RAX=RSP and the original continuation uses
		// RAX to save XMM registers. The return jump therefore MUST NOT clobber
		// RAX. R11 is volatile and unused by either copied prologue/continuation.
		tramp[prologue] = 0x49;
		tramp[prologue + 1] = 0xBB;
		*reinterpret_cast<uintptr_t*>(tramp + prologue + 2) =
			reinterpret_cast<uintptr_t>(target) + prologue;
		tramp[prologue + 10] = 0x41;
		tramp[prologue + 11] = 0xFF;
		tramp[prologue + 12] = 0xE3;
		DWORD old = 0;
		if (!VirtualProtect(tramp, 64, PAGE_EXECUTE_READ, &old))
		{
			VirtualFree(tramp, 0, MEM_RELEASE);
			return nullptr;
		}
		FlushInstructionCache(GetCurrentProcess(), tramp, prologue + 13);
		return tramp;
	}

	int32_t M5C4InstallHooksAtDllMain()
	{
		// Both exact prologues end at an instruction boundary >12 bytes. Static
		// Capstone review for build 5172789: no RIP-relative operand and no
		// relative branch in either copied range. The copied `mov rax,rsp` and
		// stack-frame writes retain their normal call semantics in a trampoline.
		static const unsigned char updateExpected[] = {
			0x48,0x8b,0xc4,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,
			0x41,0x57,0x48,0x8d,0x68,0xa1,0x48,0x81,0xec,0xf8,0x00,0x00,0x00
		}; // 26 bytes, ends after sub rsp,0xf8
		static const unsigned char producerExpected[] = {
			0x48,0x8b,0xc4,0x4c,0x89,0x40,0x18,0x48,0x89,0x48,0x08,0x53,0x55,
			0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x48,0x81,0xec,0xf0,0x00,
			0x00,0x00
		}; // 28 bytes, ends after sub rsp,0xf0
		const uint64_t base = M5C4Base();
		auto* update = reinterpret_cast<unsigned char*>(base + 0xcc620);
		auto* producer = reinterpret_cast<unsigned char*>(base + 0xd0f30);
		if (g_m5c4UpdateHook.load() || g_m5c4ProducerHook.load())
			return kM5C4Installed;
		// This function is called ONLY from DLL_PROCESS_ATTACH before the game
		// entry point and before this DLL starts any worker thread. The loader
		// therefore prevents every game thread from executing either target while
		// the 12-byte entry patches are written. There is deliberately no live
		// fallback from LuaFunctions::LoadPointers. Logging is deferred until then
		// because file I/O is not performed under the loader lock.
		if (*reinterpret_cast<uint64_t*>(base + 0x1ca1de0) != 0)
		{
			g_m5c4InstallStatus.store(kM5C4RefusedActivePlayer);
			return kM5C4RefusedActivePlayer;
		}
		if (*reinterpret_cast<uint64_t*>(base + 0x184c060 + 0x190) != base + 0xcc620)
		{
			g_m5c4InstallStatus.store(kM5C4RefusedVtable);
			return kM5C4RefusedVtable;
		}
		if (memcmp(update, updateExpected, sizeof(updateExpected)) != 0
			|| memcmp(producer, producerExpected, sizeof(producerExpected)) != 0)
		{
			g_m5c4InstallStatus.store(kM5C4RefusedPrologue);
			return kM5C4RefusedPrologue;
		}
		unsigned char* updateTramp = M5C4MakeTrampoline(update, sizeof(updateExpected));
		unsigned char* producerTramp = M5C4MakeTrampoline(producer, sizeof(producerExpected));
		if (!updateTramp || !producerTramp)
		{
			if (updateTramp) VirtualFree(updateTramp, 0, MEM_RELEASE);
			if (producerTramp) VirtualFree(producerTramp, 0, MEM_RELEASE);
			g_m5c4InstallStatus.store(kM5C4RefusedTrampoline);
			return kM5C4RefusedTrampoline;
		}

		unsigned char updatePatch[12] = {0x48,0xB8};
		*reinterpret_cast<void**>(updatePatch + 2) = reinterpret_cast<void*>(&M5C4UpdateDetour);
		updatePatch[10] = 0xFF; updatePatch[11] = 0xE0;
		unsigned char producerPatch[12] = {0x48,0xB8};
		*reinterpret_cast<void**>(producerPatch + 2) = reinterpret_cast<void*>(&M5C4ProducerDetour);
		producerPatch[10] = 0xFF; producerPatch[11] = 0xE0;

		DWORD oldUpdate = 0, oldProducer = 0;
		if (!VirtualProtect(update, sizeof(updateExpected), PAGE_EXECUTE_READWRITE, &oldUpdate)
			|| !VirtualProtect(producer, sizeof(producerExpected), PAGE_EXECUTE_READWRITE, &oldProducer))
		{
			if (oldUpdate) VirtualProtect(update, sizeof(updateExpected), oldUpdate, &oldUpdate);
			VirtualFree(updateTramp, 0, MEM_RELEASE);
			VirtualFree(producerTramp, 0, MEM_RELEASE);
			g_m5c4InstallStatus.store(kM5C4RefusedTargetProtect);
			return kM5C4RefusedTargetProtect;
		}
		// Publish trampolines BEFORE either target can reach a detour. No game
		// function is called here, and neither target is entered by this code.
		g_m5c4UpdateOriginal = reinterpret_cast<M5C4UpdateFn>(updateTramp);
		g_m5c4ProducerOriginal = reinterpret_cast<M5C4ProducerFn>(producerTramp);
		memcpy(update, updatePatch, sizeof(updatePatch));
		memcpy(producer, producerPatch, sizeof(producerPatch));
		VirtualProtect(update, sizeof(updateExpected), oldUpdate, &oldUpdate);
		VirtualProtect(producer, sizeof(producerExpected), oldProducer, &oldProducer);
		FlushInstructionCache(GetCurrentProcess(), update, sizeof(updateExpected));
		FlushInstructionCache(GetCurrentProcess(), producer, sizeof(producerExpected));
		g_m5c4UpdateHook.store(1, std::memory_order_release);
		g_m5c4ProducerHook.store(1, std::memory_order_release);
		g_m5c4InstallStatus.store(kM5C4Installed, std::memory_order_release);
		return kM5C4Installed;
	}

	void M5C4ReportEarlyHooksImpl()
	{
		if (g_m5c4InstallReported.exchange(1, std::memory_order_acq_rel))
			return;
		switch (g_m5c4InstallStatus.load(std::memory_order_acquire))
		{
		case kM5C4Installed:
			M5C4Logf("HOOK_INSTALLED mode=dllmain_before_game_entry "
				"update_rva=0xcc620 update_prologue=26 producer_rva=0xd0f30 "
				"producer_prologue=28 activePlayerAtInstall=0 liveFallback=none");
			break;
		case kM5C4RefusedActivePlayer:
			M5C4LogLine("HOOK_REFUSED mode=dllmain reason=activePlayer_nonzero_before_install");
			break;
		case kM5C4RefusedVtable:
			M5C4LogLine("HOOK_REFUSED mode=dllmain reason=player_vtable_update_mismatch");
			break;
		case kM5C4RefusedPrologue:
			M5C4LogLine("HOOK_REFUSED mode=dllmain reason=exact_prologue_mismatch");
			break;
		case kM5C4RefusedTrampoline:
			M5C4LogLine("HOOK_REFUSED mode=dllmain reason=trampoline_allocation_or_protection");
			break;
		case kM5C4RefusedTargetProtect:
			M5C4LogLine("HOOK_REFUSED mode=dllmain reason=target_VirtualProtect");
			break;
		default:
			M5C4LogLine("HOOK_REFUSED mode=dllmain reason=not_attempted");
			break;
		}
	}

	const char* M5C4Class(const M5C4EntityRecord& r)
	{
		const uint64_t p1 = g_m5c4P1.load(std::memory_order_acquire);
		const uint64_t p2 = g_m5c4P2.load(std::memory_order_acquire);
		if (p1 && r.entity == p1 && r.lastHandle.load() == g_m5c4P1Handle.load())
			return "p1";
		if (p2 && r.entity == p2 && r.lastHandle.load() == g_m5c4P2Handle.load())
			return "p2";
		return "other";
	}

	void M5C4RefreshIdentities(uint64_t base, const char* tag)
	{
		uint64_t players[8] = {};
		const uint32_t total = CoopCensusPlayers(base, players, 8);
		const uint64_t active = *reinterpret_cast<uint64_t*>(base + 0x1ca1de0);
		auto member = [players, total](uint64_t p) {
			for (uint32_t i = 0; i < total && i < 8; ++i)
				if (players[i] == p) return true;
			return false;
		};
		const bool activeMember = active && member(active);
		const bool p1Candidate = CoopOkPtr(active)
			&& *reinterpret_cast<uint64_t*>(active) == base + 0x184c060
			&& (*reinterpret_cast<uint32_t*>(active + 0x24) & 0xff) == 0x10
			&& (!g_spawnPlayer1 || g_spawnPlayer1 == active);
		if (activeMember && p1Candidate)
		{
			g_m5c4P1.store(active, std::memory_order_release);
			g_m5c4P1Handle.store(*reinterpret_cast<uint32_t*>(active + 0x24),
				std::memory_order_release);
		}
		const bool p2Member = g_spawnEntity && member(g_spawnEntity)
			&& g_spawnPlayer1 == active;
		if (p2Member)
		{
			g_m5c4P2.store(g_spawnEntity, std::memory_order_release);
			g_m5c4P2Handle.store(*reinterpret_cast<uint32_t*>(g_spawnEntity + 0x24),
				std::memory_order_release);
		}
		M5C4Logf("IDENTITY tag=%s active=0x%llx censusTotal=%u censusKept=%u "
			"activeMember=%d p1=0x%llx p1Handle=0x%08x p2=0x%llx p2Handle=0x%08x "
			"p2LiveMember=%d",
			tag, (unsigned long long)active, total, total < 8 ? total : 8,
			(int)activeMember, (unsigned long long)g_m5c4P1.load(), g_m5c4P1Handle.load(),
			(unsigned long long)g_m5c4P2.load(), g_m5c4P2Handle.load(), (int)p2Member);
	}

	void M5C4DumpSnapshots()
	{
		for (size_t i = 0; i < kM5C4MaxSnapshots; ++i)
		{
			M5C4Snapshot& snap = g_m5c4Snapshots[i];
			if (snap.logged || !snap.ready.load(std::memory_order_acquire))
				continue;
			uint32_t diffBytes = 0;
			int firstDiff = -1, lastDiff = -1;
			for (size_t b = 0; b < kM5C4WindowSize; ++b)
			{
				if (snap.before[b] == snap.after[b]) continue;
				++diffBytes;
				if (firstDiff < 0) firstDiff = static_cast<int>(b);
				lastDiff = static_cast<int>(b);
			}
			M5C4Logf("SNAPSHOT index=%u requestId=%u entity=0x%llx handle=0x%08x "
				"serial=%u cid=0x%02x s=0x%llx rawVec=0x%llx windowPlayer=0x%llx "
				"windowBytes=0x%x exactSSize=unknown thread=%u tickBefore=%u tickAfter=%u "
				"qpcBefore=%llu qpcAfter=%llu dtBits=0x%08x diffBytes=%u "
				"firstDiffPlayer=%s0x%x lastDiffPlayer=%s0x%x",
				(unsigned)i, snap.requestId, (unsigned long long)snap.entity, snap.handle,
				snap.handle >> 8, snap.handle & 0xff, (unsigned long long)snap.s,
				(unsigned long long)snap.rawVec,
				(unsigned long long)(snap.entity + kM5C4WindowOffset),
				(unsigned)kM5C4WindowSize, snap.threadId, snap.tickBefore, snap.tickAfter,
				(unsigned long long)snap.qpcBefore, (unsigned long long)snap.qpcAfter,
				[&snap] { uint32_t bits = 0; memcpy(&bits, &snap.dt, 4); return bits; }(),
				diffBytes,
				firstDiff < 0 ? "-" : "+",
				firstDiff < 0 ? 0u : (unsigned)(firstDiff + kM5C4WindowOffset),
				lastDiff < 0 ? "-" : "+",
				lastDiff < 0 ? 0u : (unsigned)(lastDiff + kM5C4WindowOffset));

			for (int phase = 0; phase < 2; ++phase)
			{
				const unsigned char* bytes = phase ? snap.after : snap.before;
				char hex[kM5C4WindowSize * 2 + 1];
				for (size_t b = 0; b < kM5C4WindowSize; ++b)
					snprintf(hex + b * 2, 3, "%02x", bytes[b]);
				hex[kM5C4WindowSize * 2] = '\0';
				M5C4Logf("SNAP_HEX index=%u requestId=%u phase=%s bytes=%s",
					(unsigned)i, snap.requestId, phase ? "after" : "before", hex);
			}

			static const uint32_t floatFields[] = {
				0x330,0x334,0x35c,0x360,0x364,0x368,0x374,0x378,0x384,0x388,
				0x38c,0x394,0x398,0x3a0,0x3a4,0x3ac,0x3c4,0x3c8,0x3cc,0x3d0
			};
			for (uint32_t off : floatFields)
			{
				const size_t rel = off - kM5C4WindowOffset;
				uint32_t b = 0, a = 0;
				memcpy(&b, snap.before + rel, 4);
				memcpy(&a, snap.after + rel, 4);
				float bf = 0.0f, af = 0.0f;
				memcpy(&bf, &b, 4);
				memcpy(&af, &a, 4);
				M5C4Logf("SNAP_FIELD index=%u playerOff=0x%x sOff=%s0x%x "
					"before=0x%08x after=0x%08x beforeFloat=%.9g afterFloat=%.9g",
					(unsigned)i, off, off >= 0x338 ? "+" : "na",
					off >= 0x338 ? off - 0x338 : 0, b, a, bf, af);
			}
			static const uint32_t rawFields[] = {0x3d4,0x3d8,0x3dc,0x430,0x504,0x510};
			for (uint32_t off : rawFields)
			{
				uint32_t b = 0, a = 0;
				memcpy(&b, snap.before + off - kM5C4WindowOffset, 4);
				memcpy(&a, snap.after + off - kM5C4WindowOffset, 4);
				M5C4Logf("SNAP_FIELD index=%u playerOff=0x%x before=0x%08x after=0x%08x",
					(unsigned)i, off, b, a);
			}
			M5C4Logf("SNAP_FIELD index=%u playerOff=0x3d5 before=0x%02x after=0x%02x",
				(unsigned)i, snap.before[0x3d5 - kM5C4WindowOffset],
				snap.after[0x3d5 - kM5C4WindowOffset]);
			snap.logged = true;
		}
	}

	void M5C4Dump(const char* tag)
	{
		const uint64_t base = M5C4Base();
		M5C4RefreshIdentities(base, tag);
		LARGE_INTEGER qpc, frequency;
		QueryPerformanceCounter(&qpc);
		QueryPerformanceFrequency(&frequency);
		M5C4Logf("SUMMARY tag=%s updateHook=%d producerHook=%d updateTotal=%llu "
			"producerTotal=%llu tableOverflow=%llu badThis=%llu vtableMismatch=%llu "
			"identityChanges=%llu producerArgMismatch=%llu snapshotsAllocated=%u "
			"snapshotsCompleted=%llu snapshotsDropped=%llu snapshotPending=%d "
			"requestsRefused=%llu logLinesEmitted=%llu qpc=%llu qpcFrequency=%llu",
			tag, g_m5c4UpdateHook.load(), g_m5c4ProducerHook.load(),
			(unsigned long long)g_m5c4UpdateTotal.load(),
			(unsigned long long)g_m5c4ProducerTotal.load(),
			(unsigned long long)g_m5c4TableOverflow.load(),
			(unsigned long long)g_m5c4BadThis.load(),
			(unsigned long long)g_m5c4VtableMismatch.load(),
			(unsigned long long)g_m5c4IdentityChanges.load(),
			(unsigned long long)g_m5c4ProducerArgMismatch.load(),
			g_m5c4SnapshotAllocated.load(),
			(unsigned long long)g_m5c4SnapshotCompleted.load(),
			(unsigned long long)g_m5c4SnapshotDropped.load(),
			g_m5c4SnapshotPending.load(),
			(unsigned long long)g_m5c4RequestsRefused.load(),
			(unsigned long long)g_m5c4LogSequence.load(),
			(unsigned long long)qpc.QuadPart, (unsigned long long)frequency.QuadPart);
		for (size_t i = 0; i < kM5C4MaxEntities; ++i)
		{
			M5C4EntityRecord& r = g_m5c4Records[i];
			if (!r.published.load(std::memory_order_acquire)) continue;
			const uint32_t handle = r.lastHandle.load();
			M5C4Logf("ENTITY tag=%s index=%u class=%s this=0x%llx firstVtable=0x%llx "
				"lastVtable=0x%llx firstHandle=0x%08x lastHandle=0x%08x serial=%u "
				"cid=0x%02x updateCount=%llu producerCount=%llu firstUpdateSeq=%llu "
				"lastUpdateSeq=%llu firstTick=%u lastTick=%u firstQpc=%llu lastQpc=%llu "
				"lastThread=%u firstS=0x%llx lastS=0x%llx firstRawVec=0x%llx "
				"lastRawVec=0x%llx producerQpcFirst=%llu producerQpcLast=%llu",
				tag, (unsigned)i, M5C4Class(r), (unsigned long long)r.entity,
				(unsigned long long)r.firstVtable, (unsigned long long)r.lastVtable.load(),
				r.firstHandle, handle, handle >> 8, handle & 0xff,
				(unsigned long long)r.updateCount.load(),
				(unsigned long long)r.producerCount.load(),
				(unsigned long long)r.firstUpdateSequence,
				(unsigned long long)r.lastUpdateSequence.load(), r.firstTick,
				r.lastTick.load(), (unsigned long long)r.firstQpc,
				(unsigned long long)r.lastQpc.load(), r.lastThread.load(),
				(unsigned long long)r.firstS.load(), (unsigned long long)r.lastS.load(),
				(unsigned long long)r.firstRawVec.load(),
				(unsigned long long)r.lastRawVec.load(),
				(unsigned long long)r.producerQpcFirst.load(),
				(unsigned long long)r.producerQpcLast.load());
		}
		M5C4DumpSnapshots();
	}
}

// Diagnostic-only entry points used by DllMain and the later Lua setup. The
// install has no logging or file I/O; reporting happens after loader lock exit.
int32_t M5C4InstallHooksEarly()
{
	return M5C4InstallHooksAtDllMain();
}

void M5C4ReportEarlyHooks()
{
	M5C4ReportEarlyHooksImpl();
}

int32_t LuaFunctions::M5C4Dump(lua_State *L)
{
	if (!L || !plua_tostring || !ScriptSystem::InGameThreadTickScope())
	{
		M5C4LogLine("DUMP_REFUSED no_state_or_not_game_thread");
		return 0;
	}
	const char* tag = plua_tostring(L, 1, nullptr);
	if (!tag || !*tag || strlen(tag) > 32)
		tag = "INVALID_TAG";
	const char* requestText = plua_tostring(L, 2, nullptr);
	const bool request = requestText && strcmp(requestText, "1") == 0;
	if (request)
	{
		if (g_m5c4SnapshotPending.load()
			|| g_m5c4SnapshotAllocated.load() >= kM5C4MaxSnapshots)
		{
			g_m5c4RequestsRefused.fetch_add(1);
			M5C4Logf("SNAP_REQUEST_REFUSED tag=%s pending=%d allocated=%u",
				tag, g_m5c4SnapshotPending.load(), g_m5c4SnapshotAllocated.load());
		}
		else
		{
			const uint32_t id = g_m5c4SnapshotRequestId.fetch_add(1) + 1;
			g_m5c4SnapshotPending.store(1, std::memory_order_release);
			M5C4Logf("SNAP_REQUEST tag=%s requestId=%u", tag, id);
		}
	}
	::M5C4Dump(tag);
	return 0;
}

// ---------------------------------------------------------------------------
// M7 P0 runtime baseline diagnostic (owner-approved, strictly read-only).
//
// Reads only: module globals, the canonical active Player pointer
// (C_Game + 0x180), the static player slot, the active Player/Human fields,
// savedObject/component/manager/actor vector/camera/cluster/action table and
// the M5c.4 diagnostic counters. NO game function is called and nothing is
// written to game memory. Must be invoked only from the game-thread Lua tick.
// ---------------------------------------------------------------------------
namespace
{
	constexpr uint32_t kP0ActorMaxEntries = 16;
	constexpr uint32_t kP0SavedObjCap = 15; // (0xa0 - 0x28) / 8
	constexpr uint32_t kP0ActionSlots = 14;

	std::atomic<uint64_t> g_p0LogSequence{0};

	void P0LogLine(const char* line)
	{
		const uint64_t seq = g_p0LogSequence.fetch_add(1) + 1;
		M2DEScriptHook::instance()->LogToFile(
			"hook_m0_markers/em_stats.log", "P0 ls=%llu %s",
			(unsigned long long)seq, line ? line : "<null>");
	}

	void P0Logf(const char* fmt, ...)
	{
		char line[3072];
		va_list ap;
		va_start(ap, fmt);
		vsnprintf(line, sizeof(line), fmt, ap);
		va_end(ap);
		line[sizeof(line) - 1] = '\0';
		P0LogLine(line);
	}

	uint64_t P0Base() { return reinterpret_cast<uint64_t>(GetModuleHandle(nullptr)); }
	uint64_t P0Rd64(uint64_t a) { return *reinterpret_cast<uint64_t*>(a); }
	uint32_t P0Rd32(uint64_t a) { return *reinterpret_cast<uint32_t*>(a); }
	uint16_t P0Rd16(uint64_t a) { return *reinterpret_cast<uint16_t*>(a); }
	uint8_t P0Rd8(uint64_t a) { return *reinterpret_cast<uint8_t*>(a); }
	uint32_t P0F32Bits(float f)
	{
		uint32_t b = 0;
		memcpy(&b, &f, sizeof(b));
		return b;
	}
	float P0RdF32(uint64_t a)
	{
		float f = 0.0f;
		const uint32_t b = P0Rd32(a);
		memcpy(&f, &b, sizeof(f));
		return f;
	}

	void P0DumpPlayer(const char* tag, const char* who, uint64_t p)
	{
		if (!CoopOkPtr(p))
		{
			P0Logf("PLAYER tag=%s who=%s addr=0x%llx valid=0",
				tag, who, (unsigned long long)p);
			return;
		}
		const uint64_t vtable = P0Rd64(p);
		const uint32_t flags = P0Rd32(p + 0x28);
		const uint32_t handle = P0Rd32(p + 0x24);
		const uint32_t nameHash = P0Rd32(p + 0x30);
		const uint64_t world = P0Rd64(p + 0x78);
		const uint64_t worldVtable = CoopOkPtr(world) ? P0Rd64(world) : 0;
		const uint64_t savedObject = P0Rd64(p + 0x258);
		const uint64_t sub260 = P0Rd64(p + 0x260);
		const uint64_t component = P0Rd64(p + 0x2e8);
		P0Logf("PLAYER tag=%s who=%s addr=0x%llx valid=1 vtable=0x%llx flags=0x%08x "
			"handle=0x%08x serial=%u cid=0x%02x nameHash=0x%08x world=0x%llx "
			"worldVtable=0x%llx qa0=0x%llx qa8=0x%llx qb0=0x%llx ai=0x%llx "
			"ctrl=0x%llx qf8=0x%llx q108=0x%llx q168=0x%llx savedObject=0x%llx "
			"sub260=0x%llx component=0x%llx q3b0=0x%llx inputState=0x%llx "
			"u430=%u u284=%u u510=0x%08x u518=%u action3d8=0x%08x action3dc=0x%08x",
			tag, who, (unsigned long long)p, (unsigned long long)vtable, flags,
			handle, handle >> 8, handle & 0xff, nameHash, (unsigned long long)world,
			(unsigned long long)worldVtable, (unsigned long long)P0Rd64(p + 0xa0),
			(unsigned long long)P0Rd64(p + 0xa8), (unsigned long long)P0Rd64(p + 0xb0),
			(unsigned long long)P0Rd64(p + 0xf0), (unsigned long long)P0Rd64(p + 0xf10),
			(unsigned long long)P0Rd64(p + 0xf8), (unsigned long long)P0Rd64(p + 0x108),
			(unsigned long long)P0Rd64(p + 0x168), (unsigned long long)savedObject,
			(unsigned long long)sub260, (unsigned long long)component,
			(unsigned long long)P0Rd64(p + 0x3b0), (unsigned long long)P0Rd64(p + 0x428),
			P0Rd32(p + 0x430), P0Rd32(p + 0x284), P0Rd32(p + 0x510), P0Rd32(p + 0x518),
			P0Rd32(p + 0x3d8), P0Rd32(p + 0x3dc));
		const float f318 = P0RdF32(p + 0x318), f31c = P0RdF32(p + 0x31c);
		const float f330 = P0RdF32(p + 0x330), f334 = P0RdF32(p + 0x334);
		const float f350 = P0RdF32(p + 0x350), f354 = P0RdF32(p + 0x354);
		const float f358 = P0RdF32(p + 0x358), f38c = P0RdF32(p + 0x38c);
		const float f504 = P0RdF32(p + 0x504);
		P0Logf("PLAYER_FLOAT tag=%s who=%s addr=0x%llx f318=%08x/%.6f f31c=%08x/%.6f "
			"f330=%08x/%.6f f334=%08x/%.6f f350=%08x/%.6f f354=%08x/%.6f "
			"f358=%08x/%.6f f38c=%08x/%.6f f504=%08x/%.6f",
			tag, who, (unsigned long long)p,
			P0F32Bits(f318), f318, P0F32Bits(f31c), f31c,
			P0F32Bits(f330), f330, P0F32Bits(f334), f334,
			P0F32Bits(f350), f350, P0F32Bits(f354), f354,
			P0F32Bits(f358), f358, P0F32Bits(f38c), f38c,
			P0F32Bits(f504), f504);
	}

	void P0DumpSavedObj(const char* tag, uint64_t p)
	{
		const uint64_t so = P0Rd64(p + 0x258);
		if (!CoopOkPtr(so))
		{
			P0Logf("SAVEDOBJ tag=%s addr=0x%llx valid=0", tag, (unsigned long long)so);
			return;
		}
		const uint32_t u32a0 = P0Rd32(so + 0xa0);
		const uint32_t u32a4 = P0Rd32(so + 0xa4);
		P0Logf("SAVEDOBJ tag=%s addr=0x%llx valid=1 vtable=0x%llx q08=0x%llx q10=0x%llx "
			"q18=0x%llx q20=0x%llx u16a0=%u u32a0=0x%08x u32a4=0x%08x",
			tag, (unsigned long long)so, (unsigned long long)P0Rd64(so),
			(unsigned long long)P0Rd64(so + 0x08),
			(unsigned long long)P0Rd64(so + 0x10),
			(unsigned long long)P0Rd64(so + 0x18),
			(unsigned long long)P0Rd64(so + 0x20),
			(unsigned)P0Rd16(so + 0xa0), u32a0, u32a4);
		for (uint32_t line = 0; line < 2; ++line)
		{
			const uint32_t first = line * 8;
			if (first >= kP0SavedObjCap) break;
			const uint32_t count = (kP0SavedObjCap - first) < 8 ? (kP0SavedObjCap - first) : 8;
			char entries[16 * 24];
			entries[0] = '\0';
			size_t used = 0;
			for (uint32_t i = 0; i < count; ++i)
			{
				const uint32_t idx = first + i;
				const int n = snprintf(entries + used, sizeof(entries) - used,
					" e%02u=0x%016llx", idx,
					(unsigned long long)P0Rd64(so + 0x28 + (uint64_t)idx * 8));
				if (n <= 0 || used + (size_t)n >= sizeof(entries)) break;
				used += (size_t)n;
			}
			P0Logf("SAVEDOBJ_TAB tag=%s line=%u first=%u n=%u%s",
				tag, line, first, count, entries);
		}
	}

	void P0DumpComponent(const char* tag, uint64_t p)
	{
		const uint64_t comp = P0Rd64(p + 0x2e8);
		const uint64_t sub = P0Rd64(p + 0x260);
		if (!CoopOkPtr(comp))
		{
			P0Logf("COMPONENT tag=%s addr=0x%llx valid=0 sub260=0x%llx sub260Valid=%d",
				tag, (unsigned long long)comp, (unsigned long long)sub,
				(int)CoopOkPtr(sub));
			return;
		}
		P0Logf("COMPONENT tag=%s addr=0x%llx valid=1 vtable=0x%llx byte10=0x%02x "
			"q38=0x%llx sub260=0x%llx sub260Valid=%d sub260Vtable=0x%llx",
			tag, (unsigned long long)comp, (unsigned long long)P0Rd64(comp),
			(unsigned)P0Rd8(comp + 0x10), (unsigned long long)P0Rd64(comp + 0x38),
			(unsigned long long)sub, (int)CoopOkPtr(sub),
			CoopOkPtr(sub) ? (unsigned long long)P0Rd64(sub) : 0ULL);
	}

	void P0DumpManager(const char* tag, uint64_t base)
	{
		const uint64_t mgr = P0Rd64(base + 0x1caddb0);
		const uint64_t cb11f8 = P0Rd64(base + 0x1cb11f8);
		uint64_t vt = 0, q8 = 0, q10 = 0, q18 = 0, q20 = 0, q28 = 0, q30 = 0, q38 = 0;
		uint32_t flags = 0;
		const bool ok = CoopOkPtr(mgr);
		if (ok)
		{
			vt = P0Rd64(mgr);
			q8 = P0Rd64(mgr + 0x08);
			q10 = P0Rd64(mgr + 0x10);
			q18 = P0Rd64(mgr + 0x18);
			q20 = P0Rd64(mgr + 0x20);
			q28 = P0Rd64(mgr + 0x28);
			q30 = P0Rd64(mgr + 0x30);
			q38 = P0Rd64(mgr + 0x38);
			flags = P0Rd32(mgr + 0x08);
		}
		const bool ok2 = CoopOkPtr(cb11f8);
		const uint32_t globalByte = ok2 ? (uint32_t)P0Rd8(cb11f8 + 0x30) : 0;
		P0Logf("MANAGER tag=%s addr=0x%llx valid=%d vtable=0x%llx q08=0x%llx q10=0x%llx "
			"q18=0x%llx q20=0x%llx q28=0x%llx q30=0x%llx q38=0x%llx flags=0x%08x "
			"bit3=%d bit4=%d cb11f8=0x%llx cb11f8Valid=%d globalByte=0x%02x",
			tag, (unsigned long long)mgr, (int)ok, (unsigned long long)vt,
			(unsigned long long)q8, (unsigned long long)q10, (unsigned long long)q18,
			(unsigned long long)q20, (unsigned long long)q28, (unsigned long long)q30,
			(unsigned long long)q38, flags, (int)((flags >> 3) & 1),
			(int)((flags >> 4) & 1), (unsigned long long)cb11f8, (int)ok2, globalByte);
	}

	void P0DumpActorVec(const char* tag, uint64_t base)
	{
		const uint64_t av = base + 0x313b540;
		const uint64_t begin = P0Rd64(av + 0x20);
		const uint64_t end = P0Rd64(av + 0x28);
		const uint64_t cap = P0Rd64(av + 0x30);
		bool valid = false;
		uint64_t count = 0;
		if (begin == 0 && end == 0 && cap == 0)
			valid = true;
		else if (CoopOkPtr(begin) && end >= begin && cap >= end
			&& ((end - begin) & 7) == 0 && ((cap - begin) & 7) == 0)
		{
			count = (end - begin) >> 3;
			valid = count <= 0x100000 && ((cap - begin) >> 3) <= 0x100000;
		}
		P0Logf("ACTORVEC tag=%s addr=0x%llx h00=0x%08x h04=0x%08x h08=0x%08x "
			"h0c=0x%08x h10=0x%08x h14=0x%08x h18=0x%08x h1c=0x%08x begin=0x%llx "
			"end=0x%llx cap=0x%llx valid=%d count=%llu",
			tag, (unsigned long long)av,
			P0Rd32(av + 0x00), P0Rd32(av + 0x04), P0Rd32(av + 0x08),
			P0Rd32(av + 0x0c), P0Rd32(av + 0x10), P0Rd32(av + 0x14),
			P0Rd32(av + 0x18), P0Rd32(av + 0x1c), (unsigned long long)begin,
			(unsigned long long)end, (unsigned long long)cap, (int)valid,
			(unsigned long long)count);
		if (!valid || count == 0)
			return;
		const uint32_t shown = count < kP0ActorMaxEntries
			? (uint32_t)count : kP0ActorMaxEntries;
		char entries[16 * 24];
		entries[0] = '\0';
		size_t used = 0;
		for (uint32_t i = 0; i < shown; ++i)
		{
			const int n = snprintf(entries + used, sizeof(entries) - used,
				" e%02u=0x%016llx", i,
				(unsigned long long)P0Rd64(begin + (uint64_t)i * 8));
			if (n <= 0 || used + (size_t)n >= sizeof(entries)) break;
			used += (size_t)n;
		}
		P0Logf("ACTORVEC_ENTRY tag=%s shown=%u count=%llu%s", tag, shown,
			(unsigned long long)count, entries);
	}

	void P0DumpCamera(const char* tag, uint64_t base)
	{
		const uint64_t cam = base + 0x3139ad0;
		const float f340 = P0RdF32(cam + 0x340), f344 = P0RdF32(cam + 0x344);
		const float f38c = P0RdF32(cam + 0x38c);
		const float f3a4 = P0RdF32(cam + 0x3a4), f3a8 = P0RdF32(cam + 0x3a8);
		const float f47c = P0RdF32(cam + 0x47c), f480 = P0RdF32(cam + 0x480);
		const float f484 = P0RdF32(cam + 0x484), f488 = P0RdF32(cam + 0x488);
		const float f4a8 = P0RdF32(cam + 0x4a8);
		P0Logf("CAMERA tag=%s addr=0x%llx f340=%08x/%.6f f344=%08x/%.6f i358=%d "
			"b378=%u b388=%u b389=%u f38c=%08x/%.6f q390=0x%llx q398=0x%llx "
			"f3a4=%08x/%.6f f3a8=%08x/%.6f u3b4=0x%08x u3b8=0x%08x "
			"f47c=%08x/%.6f f480=%08x/%.6f f484=%08x/%.6f f488=%08x/%.6f "
			"f4a8=%08x/%.6f",
			tag, (unsigned long long)cam,
			P0F32Bits(f340), f340, P0F32Bits(f344), f344,
			(int)P0Rd32(cam + 0x358), (unsigned)P0Rd8(cam + 0x378),
			(unsigned)P0Rd8(cam + 0x388), (unsigned)P0Rd8(cam + 0x389),
			P0F32Bits(f38c), f38c, (unsigned long long)P0Rd64(cam + 0x390),
			(unsigned long long)P0Rd64(cam + 0x398),
			P0F32Bits(f3a4), f3a4, P0F32Bits(f3a8), f3a8,
			P0Rd32(cam + 0x3b4), P0Rd32(cam + 0x3b8),
			P0F32Bits(f47c), f47c, P0F32Bits(f480), f480,
			P0F32Bits(f484), f484, P0F32Bits(f488), f488,
			P0F32Bits(f4a8), f4a8);
	}

	void P0DumpCluster(const char* tag, uint64_t base)
	{
		// P0Dump2: base+0x3138fa8 is a pointer slot (FUN_140d01600:
		// MOV RAX,[0x143138fa8]; RET). Dereference it before reading fields.
		const uint64_t slot = base + 0x3138fa8;
		const uint64_t cl = P0Rd64(slot);
		if (!CoopOkPtr(cl))
		{
			P0Logf("CLUSTER tag=%s addr=0x%llx slot=0x%llx valid=0",
				tag, (unsigned long long)cl, (unsigned long long)slot);
			P0Logf("ACTION tag=%s addr=0x0 valid=0", tag);
			return;
		}
		const uint64_t tbl = P0Rd64(cl + 0x88);
		P0Logf("CLUSTER tag=%s addr=0x%llx slot=0x%llx valid=1 q48=0x%llx "
			"q80=0x%llx q88=0x%llx q90=0x%llx qa0=0x%llx qc8=0x%llx "
			"qf0=0x%llx qf8=0x%llx",
			tag, (unsigned long long)cl, (unsigned long long)slot,
			(unsigned long long)P0Rd64(cl + 0x48),
			(unsigned long long)P0Rd64(cl + 0x80),
			(unsigned long long)tbl,
			(unsigned long long)P0Rd64(cl + 0x90),
			(unsigned long long)P0Rd64(cl + 0xa0),
			(unsigned long long)P0Rd64(cl + 0xc8),
			(unsigned long long)P0Rd64(cl + 0xf0),
			(unsigned long long)P0Rd64(cl + 0xf8));
		if (!CoopOkPtr(tbl))
		{
			P0Logf("ACTION tag=%s addr=0x%llx valid=0", tag, (unsigned long long)tbl);
			return;
		}
		for (uint32_t line = 0; line < 2; ++line)
		{
			const uint32_t first = line * 7;
			char entries[8 * 96];
			entries[0] = '\0';
			size_t used = 0;
			for (uint32_t i = 0; i < 7 && first + i < kP0ActionSlots; ++i)
			{
				const uint32_t k = first + i;
				const uint64_t entry = tbl + (uint64_t)k * 0x20;
				const int n = snprintf(entries + used, sizeof(entries) - used,
					" k%02u=s%u/v%d/c%u/i%u", k, (unsigned)P0Rd8(entry + 0x70),
					(int)(int16_t)P0Rd16(entry + 0x74),
					(unsigned)P0Rd8(tbl + (uint64_t)(k + 4) * 0x20),
					(unsigned)P0Rd8(entry + 0x82));
				if (n <= 0 || used + (size_t)n >= sizeof(entries)) break;
				used += (size_t)n;
			}
			P0Logf("ACTION tag=%s line=%u tbl=0x%llx first=%u n=7%s",
				tag, line, (unsigned long long)tbl, first, entries);
		}
		// P0Dump3: raw bytes of tbl+0x000..0x240 to compare the runtime
		// state/short/changed/inverse bytes with the static FUN_140cd8460 layout.
		for (uint32_t off = 0; off < 0x240; off += 16)
		{
			char hex[33];
			for (uint32_t i = 0; i < 16; ++i)
				snprintf(hex + i * 2, 3, "%02x", (unsigned)P0Rd8(tbl + off + i));
			hex[32] = '\0';
			P0Logf("ACTION_RAW tag=%s off=0x%03x bytes=%s", tag, off, hex);
		}
	}

	void P0DumpMisc(const char* tag, uint64_t base)
	{
		P0Logf("MISC tag=%s prox=0x%llx q1ca1f08=0x%llx u1c27de4=0x%08x",
			tag, (unsigned long long)(base + 0x3139740),
			(unsigned long long)P0Rd64(base + 0x1ca1f08),
			P0Rd32(base + 0x1c27de4));
	}

	void P0DumpSnapshot(const char* tag)
	{
		const uint64_t base = P0Base();
		const uint64_t game = P0Rd64(base + 0x1caf770);
		const uint32_t tick = CoopOkPtr(game) ? P0Rd32(game + 0xc) : 0;
		const uint64_t activeCanonical = CoopOkPtr(game) ? P0Rd64(game + 0x180) : 0;
		const uint64_t activeStatic = P0Rd64(base + 0x1ca1de0);
		P0Logf("DUMP tag=%s base=0x%llx game=0x%llx tick=%u activeCanonical=0x%llx "
			"activeStatic=0x%llx activeEqual=%d mode=0x%llx em=0x%llx activeEM=0x%llx "
			"rng=0x%08x nextSerial=%u m5c4UpdateHook=%d m5c4ProducerHook=%d "
			"m5c4UpdateTotal=%llu m5c4ProducerTotal=%llu m5c4IdentityChanges=%llu "
			"m5c4SnapshotsAllocated=%u m5c4LogLines=%llu p0LogLines=%llu",
			tag, (unsigned long long)base, (unsigned long long)game, tick,
			(unsigned long long)activeCanonical, (unsigned long long)activeStatic,
			(int)(activeCanonical == activeStatic),
			(unsigned long long)P0Rd64(base + 0x1caf798),
			(unsigned long long)P0Rd64(base + 0x1caf788),
			(unsigned long long)P0Rd64(base + 0x1cae1d8),
			P0Rd32(base + 0x1c27dd0), P0Rd32(base + 0x1c2d450),
			g_m5c4UpdateHook.load(), g_m5c4ProducerHook.load(),
			(unsigned long long)g_m5c4UpdateTotal.load(),
			(unsigned long long)g_m5c4ProducerTotal.load(),
			(unsigned long long)g_m5c4IdentityChanges.load(),
			g_m5c4SnapshotAllocated.load(),
			(unsigned long long)g_m5c4LogSequence.load(),
			(unsigned long long)g_p0LogSequence.load());

		uint64_t players[8] = {};
		const uint32_t censusTotal = CoopCensusPlayers(base, players, 8);
		const uint32_t kept = censusTotal < 8 ? censusTotal : 8;
		char census[8 * 24];
		census[0] = '\0';
		size_t used = 0;
		for (uint32_t i = 0; i < kept; ++i)
		{
			const int n = snprintf(census + used, sizeof(census) - used,
				" p%u=0x%llx", i, (unsigned long long)players[i]);
			if (n <= 0 || used + (size_t)n >= sizeof(census)) break;
			used += (size_t)n;
		}
		P0Logf("CENSUS tag=%s total=%u kept=%u%s", tag, censusTotal, kept, census);
		P0DumpPlayer(tag, "P1", activeCanonical);
		if (activeStatic != activeCanonical)
			P0DumpPlayer(tag, "P1_STATIC", activeStatic);
		P0DumpPlayer(tag, "P2", g_spawnEntity);
		if (CoopOkPtr(activeCanonical))
		{
			P0DumpSavedObj(tag, activeCanonical);
			P0DumpComponent(tag, activeCanonical);
		}
		P0DumpManager(tag, base);
		P0DumpActorVec(tag, base);
		P0DumpCamera(tag, base);
		P0DumpCluster(tag, base);
		P0DumpMisc(tag, base);
	}
}

// ---------------------------------------------------------------------------
// M7 P0Dump3: in-process vectored exception handler + minidump writer.
//
// Diagnostic only. On the first fatal exception the handler appends a P0CRASH
// line to hook_m0_markers/em_stats.log (direct CreateFile/WriteFile append, so
// a fault inside the shared LogToFile mutex cannot deadlock), writes a minidump
// to <dxgi dir>\hook_m0_markers\p0_crash_<pid>.dmp via
// dbghelp!MiniDumpWriteDump (resolved dynamically after loader-lock exit), and
// returns EXCEPTION_CONTINUE_SEARCH so the process still terminates with its
// original exception code. VEH installation in DllMain does no file I/O.
// ---------------------------------------------------------------------------
namespace
{
	constexpr LONG kP0CrashCodes[] = {
		0xC0000005L, // EXCEPTION_ACCESS_VIOLATION
		0xC0000006L, // EXCEPTION_IN_PAGE_ERROR
		0xC000001DL, // EXCEPTION_ILLEGAL_INSTRUCTION
		0xC0000028L, // STATUS_BAD_STACK
		0xC000008CL, // EXCEPTION_ARRAY_BOUNDS_EXCEEDED
		0xC0000094L, // EXCEPTION_INT_DIVIDE_BY_ZERO
		0xC0000095L, // EXCEPTION_INT_OVERFLOW
		0xC0000096L, // EXCEPTION_PRIV_INSTRUCTION
		0xC00000FDL, // EXCEPTION_STACK_OVERFLOW
		0xC0000374L, // STATUS_HEAP_CORRUPTION
		0xC0000409L, // STATUS_STACK_BUFFER_OVERRUN
	};

	typedef BOOL (WINAPI *P0MiniDumpWriteDumpFn)(HANDLE, DWORD, HANDLE,
		MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION,
		PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);

	PVOID g_p0VehHandle = nullptr;
	HMODULE g_p0SelfModule = nullptr;
	P0MiniDumpWriteDumpFn g_p0MiniDumpWriteDump = nullptr;
	volatile LONG g_p0CrashBusy = 0;
	volatile LONG g_p0CrashCount = 0;
	volatile LONG g_p0DbgHelpAttempted = 0;
	volatile LONG g_p0PreloadLogged = 0;

	bool P0FatalCode(DWORD code)
	{
		for (size_t i = 0; i < sizeof(kP0CrashCodes) / sizeof(kP0CrashCodes[0]); ++i)
			if ((DWORD)kP0CrashCodes[i] == code)
				return true;
		return false;
	}

	// M7 P0Dump3 follow-up: the in-process VEH suppressed WER LocalDumps in the
	// game process and produced a 0-byte dump without a P0CRASH line. Keep it
	// strictly opt-in so the default path leaves unhandled exceptions to WER.
	bool P0VehEnabled()
	{
		char val[8] = {};
		const DWORD n = GetEnvironmentVariableA("M2DE_P0_VEH", val, (DWORD)sizeof(val));
		return n > 0 && n < (DWORD)sizeof(val) && val[0] == '1' && val[1] == '\0';
	}

	void P0CrashAppend(const char* line)
	{
		HANDLE h = CreateFileA("hook_m0_markers/em_stats.log",
			FILE_APPEND_DATA,
			FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
			nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (h == INVALID_HANDLE_VALUE)
			return;
		DWORD written = 0;
		WriteFile(h, line, (DWORD)strlen(line), &written, nullptr);
		WriteFile(h, "\r\n", 2, &written, nullptr);
		CloseHandle(h);
	}

	void P0LoadDbgHelpOnce()
	{
		if (InterlockedCompareExchange(&g_p0DbgHelpAttempted, 1, 0) != 0)
			return;
		HMODULE h = LoadLibraryW(L"dbghelp.dll");
		if (h)
		{
			g_p0MiniDumpWriteDump = reinterpret_cast<P0MiniDumpWriteDumpFn>(
				reinterpret_cast<void*>(GetProcAddress(h, "MiniDumpWriteDump")));
		}
	}

	LONG CALLBACK P0VectoredHandler(PEXCEPTION_POINTERS info)
	{
		if (!info || !info->ExceptionRecord)
			return EXCEPTION_CONTINUE_SEARCH;
		const DWORD code = info->ExceptionRecord->ExceptionCode;
		if (!P0FatalCode(code))
			return EXCEPTION_CONTINUE_SEARCH;
		// Run once: nested fatal exceptions raised while writing the dump must
		// not re-enter the handler.
		if (InterlockedCompareExchange(&g_p0CrashBusy, 1, 0) != 0)
			return EXCEPTION_CONTINUE_SEARCH;
		InterlockedIncrement(&g_p0CrashCount);

		const DWORD pid = GetCurrentProcessId();
		const DWORD tid = GetCurrentThreadId();
		const ULONG_PTR fault = reinterpret_cast<ULONG_PTR>(
			info->ExceptionRecord->ExceptionAddress);
		const ULONG nParams = info->ExceptionRecord->NumberParameters;
		const unsigned long long p0 = nParams > 0
			? (unsigned long long)info->ExceptionRecord->ExceptionInformation[0] : 0ULL;
		const unsigned long long p1 = nParams > 1
			? (unsigned long long)info->ExceptionRecord->ExceptionInformation[1] : 0ULL;
		const uint64_t base = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
		const unsigned long long faultRva = base && fault >= base
			? (unsigned long long)(fault - base) : 0ULL;

		unsigned long long rip = 0, rsp = 0, rbp = 0, rax = 0, rbx = 0, rcx = 0, rdx = 0;
		unsigned long long rsi = 0, rdi = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0;
		unsigned long long r12 = 0, r13 = 0, r14 = 0, r15 = 0;
		const CONTEXT* ctx = info->ContextRecord;
		if (ctx)
		{
			rip = ctx->Rip; rsp = ctx->Rsp; rbp = ctx->Rbp; rax = ctx->Rax;
			rbx = ctx->Rbx; rcx = ctx->Rcx; rdx = ctx->Rdx; rsi = ctx->Rsi;
			rdi = ctx->Rdi; r8 = ctx->R8; r9 = ctx->R9; r10 = ctx->R10;
			r11 = ctx->R11; r12 = ctx->R12; r13 = ctx->R13; r14 = ctx->R14;
			r15 = ctx->R15;
		}

		// Dump path next to the DLL: <dxgi dir>\hook_m0_markers\p0_crash_<pid>.dmp
		wchar_t modPath[MAX_PATH] = {};
		wchar_t dirPath[MAX_PATH] = {};
		wchar_t dumpPath[MAX_PATH] = {};
		char dumpPathUtf8[MAX_PATH * 3] = {};
		if (g_p0SelfModule && GetModuleFileNameW(g_p0SelfModule, modPath, MAX_PATH) > 0)
		{
			wcsncpy_s(dirPath, MAX_PATH, modPath, _TRUNCATE);
			wchar_t* slash = wcsrchr(dirPath, L'\\');
			if (slash) *slash = L'\0';
			swprintf_s(dumpPath, MAX_PATH, L"%s\\hook_m0_markers\\p0_crash_%lu.dmp",
				dirPath, (unsigned long)pid);
			WideCharToMultiByte(CP_UTF8, 0, dumpPath, -1, dumpPathUtf8,
				(int)sizeof(dumpPathUtf8), nullptr, nullptr);
			wchar_t markerDir[MAX_PATH] = {};
			swprintf_s(markerDir, MAX_PATH, L"%s\\hook_m0_markers", dirPath);
			CreateDirectoryW(markerDir, nullptr);
		}
		else
		{
			snprintf(dumpPathUtf8, sizeof(dumpPathUtf8), "hook_m0_markers/p0_crash_%lu.dmp",
				(unsigned long)pid);
			MultiByteToWideChar(CP_UTF8, 0, dumpPathUtf8, -1, dumpPath, MAX_PATH);
		}

		// Emit the crash record BEFORE MiniDumpWriteDump: P0Dump3 showed that a
		// hang/crash inside dump writing can otherwise leave no P0CRASH line.
		char line[2048];
		snprintf(line, sizeof(line),
			"P0CRASH pid=%lu tid=%lu code=0x%08lx flags=0x%08lx nParams=%lu "
			"fault=0x%llx faultRva=0x%llx base=0x%llx avOp=0x%llx avAddr=0x%llx "
			"rip=0x%llx rsp=0x%llx rbp=0x%llx rax=0x%llx rbx=0x%llx rcx=0x%llx "
			"rdx=0x%llx rsi=0x%llx rdi=0x%llx r8=0x%llx r9=0x%llx r10=0x%llx "
			"r11=0x%llx r12=0x%llx r13=0x%llx r14=0x%llx r15=0x%llx "
			"dump=\"%s\" dumpStage=begin",
			(unsigned long)pid, (unsigned long)tid, (unsigned long)code,
			(unsigned long)info->ExceptionRecord->ExceptionFlags, (unsigned long)nParams,
			(unsigned long long)fault, faultRva, (unsigned long long)base, p0, p1,
			rip, rsp, rbp, rax, rbx, rcx, rdx, rsi, rdi, r8, r9, r10, r11,
			r12, r13, r14, r15, dumpPathUtf8);
		line[sizeof(line) - 1] = '\0';
		P0CrashAppend(line);

		BOOL dumpOk = FALSE;
		DWORD dumpErr = 0;
		unsigned long long dumpBytes = 0;
		if (dumpPath[0])
		{
			HANDLE hFile = CreateFileW(dumpPath, GENERIC_WRITE, 0, nullptr,
				CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hFile == INVALID_HANDLE_VALUE)
			{
				dumpErr = GetLastError();
			}
			else
			{
				if (!g_p0MiniDumpWriteDump
					&& InterlockedCompareExchange(&g_p0DbgHelpAttempted, 0, 0) == 0)
					P0LoadDbgHelpOnce();
				if (g_p0MiniDumpWriteDump)
				{
					MINIDUMP_EXCEPTION_INFORMATION mei = {};
					mei.ThreadId = tid;
					mei.ExceptionPointers = info;
					mei.ClientPointers = FALSE;
					const MINIDUMP_TYPE type = (MINIDUMP_TYPE)(
						MiniDumpNormal | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules);
					dumpOk = g_p0MiniDumpWriteDump(GetCurrentProcess(), pid, hFile,
						type, &mei, nullptr, nullptr);
					dumpErr = dumpOk ? 0 : GetLastError();
				}
				else
				{
					dumpErr = 0xDEAD; // dbghelp.dll / MiniDumpWriteDump unavailable
				}
				LARGE_INTEGER sz = {};
				if (GetFileSizeEx(hFile, &sz))
					dumpBytes = (unsigned long long)sz.QuadPart;
				CloseHandle(hFile);
			}
		}

		snprintf(line, sizeof(line),
			"P0CRASH_DUMP pid=%lu tid=%lu dump=\"%s\" dumpOk=%d dumpErr=%lu dumpBytes=%llu",
			(unsigned long)pid, (unsigned long)tid, dumpPathUtf8,
			(int)dumpOk, (unsigned long)dumpErr, dumpBytes);
		line[sizeof(line) - 1] = '\0';
		P0CrashAppend(line);
		return EXCEPTION_CONTINUE_SEARCH;
	}
}

void P0InstallCrashHandler(void* module)
{
	g_p0SelfModule = static_cast<HMODULE>(module);
	if (!P0VehEnabled())
		return;
	if (!g_p0VehHandle)
		g_p0VehHandle = AddVectoredExceptionHandler(1, P0VectoredHandler);
}

void P0PreloadDbgHelp()
{
	const bool veh = P0VehEnabled();
	if (veh)
		P0LoadDbgHelpOnce();
	if (InterlockedCompareExchange(&g_p0PreloadLogged, 1, 0) == 0)
	{
		P0Logf("CRASHCTL veh=%d enabled=%d module=0x%llx dbghelp=%d MiniDumpWriteDump=0x%llx mode=%s",
			(int)(g_p0VehHandle != nullptr), (int)veh, (unsigned long long)g_p0SelfModule,
			(int)(g_p0MiniDumpWriteDump != nullptr),
			(unsigned long long)g_p0MiniDumpWriteDump,
			veh ? "in_process_veh" : "wer_default");
	}
}

int32_t LuaFunctions::P0Dump(lua_State *L)
{
	if (!L || !plua_tostring || !ScriptSystem::InGameThreadTickScope())
	{
		P0LogLine("DUMP_REFUSED no_state_or_not_game_thread");
		return 0;
	}
	const char* tag = plua_tostring(L, 1, nullptr);
	if (!tag || !*tag || strlen(tag) > 32)
		tag = "INVALID_TAG";
	::P0DumpSnapshot(tag);
	return 0;
}

int32_t LuaFunctions::SpawnSecond(lua_State *L)
{
	if (!L || !plua_tostring)
	{
		EmLog("M5B3 rejected: state/API missing");
		return 0;
	}
	char* end = nullptr;
	const char* phaseText = plua_tostring(L, 1, nullptr);
	if (!phaseText)
	{
		EmLog("M5B3 rejected: need phase 1(spawn)/2(verify)/3(cleanup)/4(post)");
		return 0;
	}
	const unsigned long phase = strtoul(phaseText, &end, 10);
	if (end == phaseText || !end || *end != '\0' || phase < 1 || phase > 4)
	{
		EmLog("M5B3 rejected: invalid phase '%s'", phaseText);
		return 0;
	}
	if (g_spawnHalted)
	{
		EmLog("M5B3_HALTED ignore phase=%lu (experiment stopped, no repair calls)", phase);
		return 0;
	}
	// Game-thread proof is mandatory for EVERY phase, including read-only ones:
	// the watcher fallback and keybind thread must never drive this experiment.
	if (!ScriptSystem::InGameThreadTickScope())
	{
		EmLog("M5B3_REJECT phase=%lu: not in game-thread detour tick", phase);
		return 0;
	}
	const uint64_t base = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));
	switch (phase)
	{
	case 1: return SpawnPhaseSpawn(L);
	case 2: return SpawnPhaseVerify(base, 2);
	case 3: return SpawnPhaseCleanup(base);
	case 4: return SpawnPhaseVerify(base, 4);
	}
	return 0;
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
	if (resolved)
		::M5C4ReportEarlyHooks();
	// P0Dump3: resolve dbghelp!MiniDumpWriteDump once, outside loader lock, so
	// the crash handler normally never loads a DLL while an exception is active.
	::P0PreloadDbgHelp();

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
	SetupGlobalLuaFunction(L, "coopWrapEntity", LuaFunctions::WrapEntity);
	SetupGlobalLuaFunction(L, "coopMakeController", LuaFunctions::MakeController);
	SetupGlobalLuaFunction(L, "coopInspectPlayer", LuaFunctions::InspectPlayer);
	SetupGlobalLuaFunction(L, "coopInspectEntity", LuaFunctions::InspectEntity);
	SetupGlobalLuaFunction(L, "coopSpawnPreflight", LuaFunctions::SpawnPreflight);
	SetupGlobalLuaFunction(L, "coopSpawnSecond", LuaFunctions::SpawnSecond);
	SetupGlobalLuaFunction(L, "coopEmCensus", LuaFunctions::EmCensus);
	SetupGlobalLuaFunction(L, "coopM5C4Dump", LuaFunctions::M5C4Dump);
	SetupGlobalLuaFunction(L, "coopP0Dump", LuaFunctions::P0Dump);

	return true;
}