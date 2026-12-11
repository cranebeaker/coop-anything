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

#include <ScriptSystem.h>
#include <Windows.h>
#include <string>
#include <chrono>
#include <cstdio>
#include <Common.h>
#include <M2DEScriptHook.h>
#include <LuaFunctions.h>

void ScriptSystem::LoadScripts()
{
	//scripts.clear(); // only add this when we unload scripts..

	M2DEScriptHook::instance()->Log(__FUNCTION__);

	WIN32_FIND_DATA data;
	HANDLE file = FindFirstFileEx("scripts\\*.lua", FindExInfoStandard, &data, FindExSearchNameMatch, 0, 0);

	if (file == INVALID_HANDLE_VALUE) {
		M2DEScriptHook::instance()->Log(__FUNCTION__ " no scripts directory");
		return;
	}

	do {
		std::string filename = data.cFileName;
		std::string path = "scripts/" + filename;

		if (filename.empty())
			continue;

		// Ignore the file if it starts with _ (underscore)
		if (filename[0] == '_') {
			M2DEScriptHook::instance()->Log(__FUNCTION__ " ignored script " + filename);
		}
		else {
			scripts.push_back(path);

			bool ok = M2DEScriptHook::instance()->LoadScript(path);

			M2DEScriptHook::instance()->Log(std::string(__FUNCTION__) + (ok ? " loaded script " : " FAILED script ") + filename);
		}
	} while (FindNextFile(file, &data));

	FindClose(file);
}

void ScriptSystem::UnloadScripts()
{
	M2DEScriptHook::instance()->Log(__FUNCTION__);
	// TBD
}

void ScriptSystem::ReloadScripts()
{
	M2DEScriptHook::instance()->Log(__FUNCTION__);
	this->tickFailures = 0;
	this->tickLoggedStart = false;
	if (this->scripts.size() != 0) {
		this->UnloadScripts();
	}

	this->LoadScripts();
}

bool ScriptSystem::s_gameTickHookActive = false;

// M5b.3 game-thread scope. Written by the game's script thread only; read by
// natives from the same thread inside a tick script. Order matters: id first,
// flag last on entry, so a reader that sees the flag sees the id too.
volatile bool ScriptSystem::s_inGameThreadTick = false;
volatile unsigned long ScriptSystem::s_gameThreadTickId = 0;

bool ScriptSystem::InGameThreadTickScope()
{
	if (!s_inGameThreadTick)
		return false;
	return GetCurrentThreadId() == s_gameThreadTickId;
}

static long long TickNowMs()
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool ScriptSystem::TryBeginTick()
{
	if (this->inGameTick)
		return false;
	this->inGameTick = true;
	return true;
}

void ScriptSystem::LogTickDiagnostics()
{
	char buf[256];
	snprintf(buf, sizeof(buf),
		"tick diag: pcalls=%lld main=%lld gameTicks=%lld lastGameTickAgeMs=%lld tickFailures=%d hookActive=%d",
		(long long)this->diagPcallCount, (long long)this->diagMainStateCount,
		(long long)this->diagGameTickCount,
		this->lastGameTickMs ? TickNowMs() - this->lastGameTickMs : -1LL,
		this->tickFailures, ScriptSystem::GameTickHookActive() ? 1 : 0);
	M2DEScriptHook::instance()->Log(buf);
}

void ScriptSystem::MaybeRunTickInGameThread(lua_State *L)
{
	++this->diagPcallCount;
	if (!L || this->inGameTick)
		return;

	// Only the main script machine's state; other machines (loading screens,
	// secondary scripts) must not run the co-op tick.
	if (L != GetL())
		return;
	++this->diagMainStateCount;

	const long long nowMs = TickNowMs();
	if (nowMs < this->nextGameTickMs)
		return;
	this->nextGameTickMs = nowMs + 500;

	if (!this->TryBeginTick())
		return;
	this->s_gameThreadTickId = GetCurrentThreadId();
	this->s_inGameThreadTick = true;
	this->RunTickScript(L);
	this->s_inGameThreadTick = false;
	this->EndTick();
	this->lastGameTickMs = TickNowMs();
	++this->diagGameTickCount;
}

void ScriptSystem::RunTickScript(lua_State *L)
{
	if (!L)
		return;

	const char *path = "scripts/coop_tick.lua";
	DWORD attrs = GetFileAttributesA(path);
	if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
		// No tick script installed: nothing to do, never log per-pass.
		return;
	}

	if (!this->tickLoggedStart) {
		M2DEScriptHook::instance()->Log(__FUNCTION__ " starting " + std::string(path));
		this->tickLoggedStart = true;
	}

	if (this->tickFailures >= 3) {
		// Stop hammering a failing script until the next reload/state change.
		return;
	}

	std::string code =
		"function dofile (filename)local f = assert(loadfile(filename)) return f() end "
		"dofile(\"";
	code.append(path);
	code.append("\")");

	// Quiet mode: a 2 Hz tick must not spam ScriptHook.log per call; errors
	// are still surfaced by ExecuteLua and counted here.
	if (M2DEScriptHook::instance()->ExecuteLua(L, code, false)) {
		this->tickFailures = 0;
	} else {
		// The engine can close and recreate its Lua state at the SAME address.
		// LuaStateManager's pointer-change check then misses the transition and
		// the new global table has no printToLog/coop* functions (M4d run
		// a1320034a20d4d4a9c6098bc7d2d1a4e). Re-register once per failure streak;
		// genuine persistent script errors still reach the disable threshold.
		if (this->tickFailures == 0 && L == GetL()) {
			M2DEScriptHook::instance()->Log(__FUNCTION__
				" first failure; re-registering functions for possible same-address Lua state reuse");
			if (LuaFunctions::instance()->Setup()) {
				this->tickFailures = 1;
				return;
			}
		}
		++this->tickFailures;
		if (this->tickFailures >= 3) {
			M2DEScriptHook::instance()->Log(__FUNCTION__ " disabled after repeated failures");
		}
	}
}
