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

	return true;
}