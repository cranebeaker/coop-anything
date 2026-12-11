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
#pragma once

#include <vector>
#include "Export.h"
#include <singleton.h>

struct lua_State;

class ScriptSystem: public singleton<ScriptSystem>
{
private:
	std::vector <std::string> scripts = {};
	// Periodic co-op tick state (see RunTickScript).
	int tickFailures = 0;
	bool tickLoggedStart = false;
	// Game-thread tick scheduling (see MaybeRunTickInGameThread).
	bool inGameTick = false;
	long long nextGameTickMs = 0;
	long long lastGameTickMs = 0;
	static bool s_gameTickHookActive;
	// M5b.3: set ONLY around RunTickScript inside MaybeRunTickInGameThread
	// (the lua_pcall detour path). The watcher fallback calls RunTickScript
	// directly and never sets this, so natives performing game mutations can
	// prove they execute on the engine's own script thread.
	static volatile bool s_inGameThreadTick;
	static volatile unsigned long s_gameThreadTickId;
	// Diagnostics for the dual v4 tick stall (host ticks froze at ~tick 136
	// while the process stayed alive). Written by the script thread, read by
	// the watcher; 64-bit aligned accesses are atomic enough for this use.
	volatile long long diagPcallCount = 0;
	volatile long long diagMainStateCount = 0;
	volatile long long diagGameTickCount = 0;

public:
	ScriptSystem() = default;
	virtual ~ScriptSystem() = default;

	void LoadScripts();
	void UnloadScripts();

	void ReloadScripts();

	// Executes scripts/coop_tick.lua in the live state every watcher pass.
	// The engine's own DelayBuffer/CommandBuffer queues do not fire for
	// scripts loaded from the hook (observed in-game), so the co-op layer
	// drives its periodic work through this tick instead. Silently no-op
	// when the file is absent; disabled after repeated load/run failures
	// until the next ReloadScripts.
	void RunTickScript(lua_State *L);

	// Preferred tick path: called from the lua_pcall detour, i.e. from the
	// engine's own script thread while that thread already owns the lua_State.
	// Rate-limited to one tick per 500 ms; re-entrant calls (our own ExecuteLua
	// while the tick runs) and non-main script machines are ignored.
	void MaybeRunTickInGameThread(lua_State *L);

	// True once the lua_pcall detour is in place; the watcher tick only runs
	// when this is false or when the game-thread tick has gone silent
	// (hybrid fallback, see LuaStateManager::WatcherThread).
	static bool GameTickHookActive() { return s_gameTickHookActive; }
	static void MarkGameTickHookActive() { s_gameTickHookActive = true; }

	// M5b.3 game-thread proof for spawn/cleanup natives: true only while the
	// calling thread is inside RunTickScript on the lua_pcall detour path.
	static bool InGameThreadTickScope();

	// Shared re-entrancy guard for both tick paths (game thread and watcher
	// fallback). Not a full lock: a tiny check-then-set window remains, which
	// is acceptable for 2 Hz ticks and covered by the diagnostics below.
	bool TryBeginTick();
	void EndTick() { this->inGameTick = false; }
	long long LastGameTickMs() const { return this->lastGameTickMs; }
	// One ScriptHook.log line with the tick counters; called by the watcher
	// every 10 s, so a stall is visible even when the detour goes quiet.
	void LogTickDiagnostics();
};

