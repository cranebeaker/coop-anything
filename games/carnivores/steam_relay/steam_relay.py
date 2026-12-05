"""
Steam Relay for Carnivores coop_hunt
=====================================
Lets two players connect through Steam's free peer-to-peer relay instead of
port-forwarding a router. Nothing is installed beyond Steam itself (which
almost every PC gamer already has) - this is a standalone helper that sits
next to the game, the same way controller_bridge does. carnivores.exe is
never touched.

Uses Steam AppID 480 ("Spacewar"), Valve's free sample app that every Steam
account can run. Both players need Steam running and signed in; nobody buys
or installs anything extra.

HOST:  python steam_relay.py host
       (or just run it with no arguments and answer the prompt)
       Creates a Steam lobby, prints its lobby id (share that with your
       friend however you like - Discord, text, voice), launches
       carnivores.exe for you if it isn't already running, and relays each
       joining player's Steam traffic to the game's own coop_hunt host
       socket on 127.0.0.1:27015. Press H in-game as normal to start
       hosting there.

JOIN:  python steam_relay.py join <lobbyid>
       Joins that lobby, opens a local port (27016) that the game connects
       to, and launches carnivores.exe for you if it isn't already running.
       In coop_hunt, press the Steam-relay join key (I) once this relay
       prints "ready - have the game join 127.0.0.1:27016".

The Lua modding API this game's mods run on cannot launch an external
program itself (its sandbox explicitly blocks os.execute/io.popen - see
modding/scripting.md in the game's own modding-API repo), so this relay
starts the game instead of the other way around: run this one program and
it brings the game up for you, rather than starting both separately.

This is a first version: joining needs a lobby id (shared by the host,
shown on screen) rather than automatic friends-list discovery. The pattern
(Steam flat API, manual callback dispatch, relay one local UDP socket per
remote player) is the public "HXCoop" design documented at
github.com/cranebeaker/coop-anything, playbook/networking-steam-spacewar.md -
not reverse-engineered, not guessed: every function name, struct offset and
gotcha below comes from that write-up.

Exits automatically once carnivores.exe is no longer running.
"""

import ctypes
import os
import socket
import subprocess
import sys
import time
from ctypes import wintypes

if getattr(sys, "frozen", False):
    HERE = os.path.dirname(sys.executable)  # the .exe's own folder, not PyInstaller's temp extraction dir
else:
    HERE = os.path.dirname(os.path.abspath(__file__))
DLL_PATH = os.path.join(HERE, "steam_api64.dll")
APPID_PATH = os.path.join(HERE, "steam_appid.txt")
LOG_PATH = os.path.join(HERE, "steam_relay.log")

SPACEWAR_APPID = 480
GAME_EXE_NAME = "carnivores.exe"
GAME_PORT = 27015        # carnivores.exe's own net.host port, on 127.0.0.1
JOIN_LOCAL_PORT = 27016  # coop_hunt's "I" key joins this local port
LOBBY_KEY, LOBBY_VAL = "coophunt", "1"
PEER_TIMEOUT = 20.0       # seconds of silence before a peer is dropped
PING_INTERVAL = 1.0

# -- send flags (ISteamNetworkingMessages), from the playbook -----------------
SEND_UNRELIABLE, SEND_NOFLAG, SEND_RELIABLE = 0, 1, 8

# -- callback ids, from the playbook -------------------------------------------
CB_LOBBY_ENTER = 504
CB_LOBBY_CHAT_UPDATE = 506
CB_LOBBY_CREATED = 513
CB_SESSION_REQUEST = 1251
CB_SESSION_FAILED = 1252

_log_fh = None


def log(msg):
    global _log_fh
    line = "[{}] {}".format(time.strftime("%H:%M:%S"), msg)
    print(line, flush=True)
    try:
        if _log_fh is None:
            _log_fh = open(LOG_PATH, "a", buffering=1, encoding="utf-8")
        _log_fh.write(line + "\n")
    except Exception:
        pass


# -------------------------------------------------------------------------
# carnivores.exe watchdog - identical approach to controller_bridge's own

kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
TH32CS_SNAPPROCESS = 0x00000002


class PROCESSENTRY32(ctypes.Structure):
    _fields_ = [
        ("dwSize", ctypes.c_uint32), ("cntUsage", ctypes.c_uint32),
        ("th32ProcessID", ctypes.c_uint32), ("th32DefaultHeapID", ctypes.POINTER(ctypes.c_ulong)),
        ("th32ModuleID", ctypes.c_uint32), ("cntThreads", ctypes.c_uint32),
        ("th32ParentProcessID", ctypes.c_uint32), ("pcPriClassBase", ctypes.c_long),
        ("dwFlags", ctypes.c_uint32), ("szExeFile", ctypes.c_char * 260),
    ]


kernel32.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
INVALID_HANDLE_VALUE = wintypes.HANDLE(-1).value


def carnivores_running():
    snapshot = kernel32.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
    if not snapshot or snapshot == INVALID_HANDLE_VALUE:
        return True
    try:
        entry = PROCESSENTRY32()
        entry.dwSize = ctypes.sizeof(PROCESSENTRY32)
        if not kernel32.Process32First(snapshot, ctypes.byref(entry)):
            return True
        while True:
            if entry.szExeFile.decode(errors="ignore").lower() == "carnivores.exe":
                return True
            if not kernel32.Process32Next(snapshot, ctypes.byref(entry)):
                return False
    finally:
        kernel32.CloseHandle(snapshot)


def launch_game():
    """Start carnivores.exe if it isn't already running. The Lua mod side can't do
    this itself (sandboxed, no os.execute/io.popen - see modding/scripting.md), so
    this relay doubles as the thing that brings the game up."""
    if carnivores_running():
        return True
    game_dir = os.path.dirname(HERE)  # steam_relay/ is a subfolder of the game's install dir
    game_exe = os.path.join(game_dir, GAME_EXE_NAME)
    if not os.path.exists(game_exe):
        log("could not find {} next to steam_relay - start the game yourself".format(GAME_EXE_NAME))
        return False
    try:
        subprocess.Popen([game_exe], cwd=game_dir)
        log("launching {} for you ...".format(GAME_EXE_NAME))
        return True
    except OSError as e:
        log("could not launch the game automatically ({}) - start it yourself".format(e))
        return False


# -------------------------------------------------------------------------
# tiny memory-read helpers (read a primitive at an absolute address) - used
# instead of ctypes.Structure for the Steam callback structs, since only a
# few fields of each are ever needed and the playbook gives exact byte
# offsets directly (safer than re-deriving MSVC's struct padding by hand).

def _u8(addr, off=0):
    return ctypes.c_uint8.from_address(addr + off).value


def _i32(addr, off=0):
    return ctypes.c_int32.from_address(addr + off).value


def _u32(addr, off=0):
    return ctypes.c_uint32.from_address(addr + off).value


def _u64(addr, off=0):
    return ctypes.c_uint64.from_address(addr + off).value


# -------------------------------------------------------------------------
# the Steam flat C API, loaded dynamically - no SDK headers needed

class Steam:
    def __init__(self, dll_path):
        if not os.path.exists(dll_path):
            raise FileNotFoundError("steam_api64.dll not found next to steam_relay")
        if not os.path.exists(APPID_PATH):
            with open(APPID_PATH, "w") as f:
                f.write(str(SPACEWAR_APPID))
        self.dll = ctypes.WinDLL(dll_path)
        self._bind()
        self.pipe = None
        self.user_iface = None
        self.mm_iface = None
        self.friends_iface = None
        self.msgs_iface = None
        self.utils_iface = None
        self.lobby_id = None
        self.lobby_ready = False

    def _bind(self):
        d = self.dll
        c = ctypes.c_void_p
        d.SteamAPI_IsSteamRunning.restype = ctypes.c_bool

        d.SteamAPI_InitFlat.argtypes = [ctypes.c_char_p]
        d.SteamAPI_InitFlat.restype = ctypes.c_int32

        d.SteamAPI_GetHSteamPipe.restype = ctypes.c_int32
        d.SteamAPI_GetHSteamUser.restype = ctypes.c_int32
        d.SteamAPI_ManualDispatch_Init.restype = None
        d.SteamAPI_ManualDispatch_RunFrame.argtypes = [ctypes.c_int32]
        d.SteamAPI_ManualDispatch_GetNextCallback.argtypes = [ctypes.c_int32, c]
        d.SteamAPI_ManualDispatch_GetNextCallback.restype = ctypes.c_bool
        d.SteamAPI_ManualDispatch_FreeLastCallback.argtypes = [ctypes.c_int32]

        d.SteamAPI_SteamUser_v023.restype = c
        d.SteamAPI_SteamMatchmaking_v009.restype = c
        d.SteamAPI_SteamFriends_v018.restype = c
        d.SteamAPI_SteamNetworkingMessages_SteamAPI_v002.restype = c
        d.SteamAPI_SteamNetworkingUtils_SteamAPI_v004.restype = c

        d.SteamAPI_ISteamUser_GetSteamID.argtypes = [c]
        d.SteamAPI_ISteamUser_GetSteamID.restype = ctypes.c_uint64
        d.SteamAPI_ISteamUser_BLoggedOn.argtypes = [c]
        d.SteamAPI_ISteamUser_BLoggedOn.restype = ctypes.c_bool

        d.SteamAPI_ISteamMatchmaking_CreateLobby.argtypes = [c, ctypes.c_int32, ctypes.c_int32]
        d.SteamAPI_ISteamMatchmaking_CreateLobby.restype = ctypes.c_uint64
        d.SteamAPI_ISteamMatchmaking_JoinLobby.argtypes = [c, ctypes.c_uint64]
        d.SteamAPI_ISteamMatchmaking_JoinLobby.restype = ctypes.c_uint64
        d.SteamAPI_ISteamMatchmaking_LeaveLobby.argtypes = [c, ctypes.c_uint64]
        d.SteamAPI_ISteamMatchmaking_SetLobbyData.argtypes = [c, ctypes.c_uint64, ctypes.c_char_p, ctypes.c_char_p]
        d.SteamAPI_ISteamMatchmaking_SetLobbyData.restype = ctypes.c_bool
        d.SteamAPI_ISteamMatchmaking_SetLobbyJoinable.argtypes = [c, ctypes.c_uint64, ctypes.c_bool]
        d.SteamAPI_ISteamMatchmaking_SetLobbyJoinable.restype = ctypes.c_bool
        d.SteamAPI_ISteamMatchmaking_GetLobbyOwner.argtypes = [c, ctypes.c_uint64]
        d.SteamAPI_ISteamMatchmaking_GetLobbyOwner.restype = ctypes.c_uint64

        d.SteamAPI_ISteamFriends_SetRichPresence.argtypes = [c, ctypes.c_char_p, ctypes.c_char_p]
        d.SteamAPI_ISteamFriends_GetFriendPersonaName.argtypes = [c, ctypes.c_uint64]
        d.SteamAPI_ISteamFriends_GetFriendPersonaName.restype = ctypes.c_char_p

        d.SteamAPI_SteamNetworkingIdentity_SetSteamID64.argtypes = [c, ctypes.c_uint64]
        d.SteamAPI_SteamNetworkingIdentity_GetSteamID64.argtypes = [c]
        d.SteamAPI_SteamNetworkingIdentity_GetSteamID64.restype = ctypes.c_uint64

        d.SteamAPI_ISteamNetworkingMessages_SendMessageToUser.argtypes = [
            c, c, c, ctypes.c_uint32, ctypes.c_int32, ctypes.c_int32
        ]
        d.SteamAPI_ISteamNetworkingMessages_SendMessageToUser.restype = ctypes.c_int32
        d.SteamAPI_ISteamNetworkingMessages_ReceiveMessagesOnChannel.argtypes = [
            c, ctypes.c_int32, c, ctypes.c_int32
        ]
        d.SteamAPI_ISteamNetworkingMessages_ReceiveMessagesOnChannel.restype = ctypes.c_int32
        d.SteamAPI_ISteamNetworkingMessages_AcceptSessionWithUser.argtypes = [c, c]
        d.SteamAPI_ISteamNetworkingMessages_AcceptSessionWithUser.restype = ctypes.c_bool
        d.SteamAPI_SteamNetworkingMessage_t_Release.argtypes = [c]
        d.SteamAPI_ISteamNetworkingUtils_SetGlobalConfigValueInt32.argtypes = [c, ctypes.c_int32, ctypes.c_int32]

    def init(self):
        if not self.dll.SteamAPI_IsSteamRunning():
            log("Steam does not appear to be running. Start Steam, stay signed in, then try again.")
            return False
        err = ctypes.create_string_buffer(1024)
        rc = self.dll.SteamAPI_InitFlat(err)
        if rc != 0:
            reasons = {1: "generic failure", 2: "Steam is not running", 3: "version mismatch"}
            log("SteamAPI_InitFlat failed ({}): {}".format(reasons.get(rc, rc), err.value.decode(errors="ignore")))
            return False
        self.dll.SteamAPI_ManualDispatch_Init()
        self.pipe = self.dll.SteamAPI_GetHSteamPipe()
        self.user_iface = self.dll.SteamAPI_SteamUser_v023()
        self.mm_iface = self.dll.SteamAPI_SteamMatchmaking_v009()
        self.friends_iface = self.dll.SteamAPI_SteamFriends_v018()
        self.msgs_iface = self.dll.SteamAPI_SteamNetworkingMessages_SteamAPI_v002()
        self.utils_iface = self.dll.SteamAPI_SteamNetworkingUtils_SteamAPI_v004()
        if not self.dll.SteamAPI_ISteamUser_BLoggedOn(self.user_iface):
            log("Steam is running but not signed in.")
            return False
        my_id = self.dll.SteamAPI_ISteamUser_GetSteamID(self.user_iface)
        log("Steam ready. Your SteamID64: {}".format(my_id))
        return True

    def make_identity(self, steamid64):
        buf = ctypes.create_string_buffer(160)
        self.dll.SteamAPI_SteamNetworkingIdentity_SetSteamID64(ctypes.cast(buf, ctypes.c_void_p), steamid64)
        return buf

    def send_to(self, steamid64, payload, channel=0, reliable=False):
        identity = self.make_identity(steamid64)
        flags = (SEND_RELIABLE if reliable else SEND_UNRELIABLE) | SEND_NOFLAG
        buf = ctypes.create_string_buffer(payload, len(payload))
        self.dll.SteamAPI_ISteamNetworkingMessages_SendMessageToUser(
            self.msgs_iface, ctypes.cast(identity, ctypes.c_void_p),
            ctypes.cast(buf, ctypes.c_void_p), len(payload), flags, channel,
        )

    def receive_messages(self, channel):
        MAX_MSGS = 32
        out = (ctypes.c_void_p * MAX_MSGS)()
        n = self.dll.SteamAPI_ISteamNetworkingMessages_ReceiveMessagesOnChannel(
            self.msgs_iface, channel, out, MAX_MSGS
        )
        results = []
        for i in range(n):
            msg_ptr = out[i]
            if not msg_ptr:
                continue
            data_ptr = _u64(msg_ptr, 0)
            size = _i32(msg_ptr, 8)
            sender64 = self.dll.SteamAPI_SteamNetworkingIdentity_GetSteamID64(ctypes.c_void_p(msg_ptr + 16))
            payload = ctypes.string_at(data_ptr, size) if data_ptr and size > 0 else b""
            self.dll.SteamAPI_SteamNetworkingMessage_t_Release(ctypes.c_void_p(msg_ptr))
            results.append((sender64, payload))
        return results

    def accept_session(self, steamid64):
        identity = self.make_identity(steamid64)
        self.dll.SteamAPI_ISteamNetworkingMessages_AcceptSessionWithUser(
            self.msgs_iface, ctypes.cast(identity, ctypes.c_void_p)
        )

    def friend_name(self, steamid64):
        try:
            name = self.dll.SteamAPI_ISteamFriends_GetFriendPersonaName(self.friends_iface, steamid64)
            return name.decode(errors="ignore") if name else str(steamid64)
        except Exception:
            return str(steamid64)

    def create_lobby(self):
        self.dll.SteamAPI_ISteamMatchmaking_CreateLobby(self.mm_iface, 1, 8)  # 1 = friends-only, max 8

    def join_lobby(self, lobby_id):
        self.dll.SteamAPI_ISteamMatchmaking_JoinLobby(self.mm_iface, lobby_id)

    def cleanup(self):
        try:
            if self.lobby_id:
                self.dll.SteamAPI_ISteamMatchmaking_LeaveLobby(self.mm_iface, self.lobby_id)
            self.dll.SteamAPI_ISteamFriends_SetRichPresence(self.friends_iface, b"status", None)
        except Exception:
            pass

    def pump_callbacks(self, on_lobby_created=None, on_lobby_enter=None,
                        on_session_request=None, on_session_failed=None):
        self.dll.SteamAPI_ManualDispatch_RunFrame(self.pipe)
        cb = ctypes.create_string_buffer(24)
        cb_addr = ctypes.cast(cb, ctypes.c_void_p).value
        while self.dll.SteamAPI_ManualDispatch_GetNextCallback(self.pipe, cb):
            callback_id = _i32(cb_addr, 4)
            param_ptr = _u64(cb_addr, 8)
            if callback_id == CB_LOBBY_CREATED and on_lobby_created:
                result = _i32(param_ptr, 0)
                lobby = _u64(param_ptr, 8)
                on_lobby_created(result, lobby)
            elif callback_id == CB_LOBBY_ENTER and on_lobby_enter:
                lobby = _u64(param_ptr, 0)
                response = _u32(param_ptr, 16)
                on_lobby_enter(lobby, response)
            elif callback_id == CB_LOBBY_CHAT_UPDATE:
                lobby = _u64(param_ptr, 0)
                user_changed = _u64(param_ptr, 8)
                state = _u32(param_ptr, 24)
                log("lobby member change: {} (state 0x{:x})".format(self.friend_name(user_changed), state))
            elif callback_id == CB_SESSION_REQUEST and on_session_request:
                remote64 = self.dll.SteamAPI_SteamNetworkingIdentity_GetSteamID64(ctypes.c_void_p(param_ptr))
                on_session_request(remote64)
            elif callback_id == CB_SESSION_FAILED and on_session_failed:
                remote64 = self.dll.SteamAPI_SteamNetworkingIdentity_GetSteamID64(ctypes.c_void_p(param_ptr))
                on_session_failed(remote64)
            self.dll.SteamAPI_ManualDispatch_FreeLastCallback(self.pipe)


# -------------------------------------------------------------------------
# the relay itself - one local UDP "virtual LAN client" socket per remote
# player on the host side; one local UDP "virtual LAN server port" on the
# joining side. This is the HXCoop pattern verbatim.

class HostRelay:
    def __init__(self, steam):
        self.steam = steam
        self.peers = {}       # steamid64 -> socket connected to 127.0.0.1:GAME_PORT
        self.last_seen = {}   # steamid64 -> time.time()
        self.accepted = set()

    def ensure_peer(self, steamid64):
        if steamid64 not in self.peers:
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            s.connect(("127.0.0.1", GAME_PORT))
            s.setblocking(False)
            self.peers[steamid64] = s
            log("{} connected - relaying to the local hunt".format(self.steam.friend_name(steamid64)))
        self.last_seen[steamid64] = time.time()
        return self.peers[steamid64]

    def on_session_request(self, remote64):
        if remote64 not in self.accepted:
            self.steam.accept_session(remote64)
            self.accepted.add(remote64)
            log("accepted session from {}".format(self.steam.friend_name(remote64)))

    def on_game_data(self, steamid64, payload):
        if not payload:
            return
        self.ensure_peer(steamid64).send(payload)

    def on_keepalive(self, steamid64):
        self.last_seen[steamid64] = time.time()

    def pump_game_replies(self):
        for steamid64, sock in list(self.peers.items()):
            try:
                while True:
                    data = sock.recv(4096)
                    self.steam.send_to(steamid64, data, channel=0)
            except BlockingIOError:
                pass
            except OSError:
                pass

    def tick(self):
        now = time.time()
        for steamid64 in list(self.peers.keys()):
            if now - self.last_seen.get(steamid64, now) > PEER_TIMEOUT:
                log("{} silent {:.0f}s - dropping".format(self.steam.friend_name(steamid64), PEER_TIMEOUT))
                self.peers.pop(steamid64).close()
                self.last_seen.pop(steamid64, None)
                self.accepted.discard(steamid64)
            else:
                self.steam.send_to(steamid64, b"\x00", channel=1, reliable=True)


class JoinRelay:
    def __init__(self, steam, host64):
        self.steam = steam
        self.host64 = host64
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(("127.0.0.1", JOIN_LOCAL_PORT))
        self.sock.setblocking(False)
        self.game_addr = None
        self.accepted = False
        self.host_last_seen = time.time()
        self.host_lost = False

    def on_session_request(self, remote64):
        if remote64 == self.host64 and not self.accepted:
            self.steam.accept_session(remote64)
            self.accepted = True
            log("session with the host accepted")

    def on_game_data(self, steamid64, payload):
        if steamid64 != self.host64:
            return
        self.host_last_seen = time.time()
        if not payload or not self.game_addr:
            return
        try:
            self.sock.sendto(payload, self.game_addr)
        except OSError:
            pass

    def on_keepalive(self, steamid64):
        if steamid64 == self.host64:
            self.host_last_seen = time.time()

    def pump_game_to_steam(self):
        try:
            while True:
                data, addr = self.sock.recvfrom(4096)
                self.game_addr = addr
                self.steam.send_to(self.host64, data, channel=0)
        except BlockingIOError:
            pass
        except OSError:
            pass

    def tick(self):
        self.steam.send_to(self.host64, b"\x00", channel=1, reliable=True)
        if not self.host_lost and time.time() - self.host_last_seen > PEER_TIMEOUT:
            self.host_lost = True
            log("host silent {:.0f}s - connection to host likely lost".format(PEER_TIMEOUT))

    def host_is_lost(self):
        return self.host_lost


# -------------------------------------------------------------------------

def run_host():
    log("Steam Relay - HOST mode")
    steam = Steam(DLL_PATH)
    if not steam.init():
        return
    launch_game()
    relay = HostRelay(steam)
    steam.create_lobby()
    log("Creating the Steam lobby...")

    state = {"lobby_marked": False}

    def on_created(result, lobby):
        if result != 1:
            log("CreateLobby failed (EResult {})".format(result))
            return
        steam.lobby_id = lobby
        if not state["lobby_marked"]:
            steam.dll.SteamAPI_ISteamMatchmaking_SetLobbyData(
                steam.mm_iface, lobby, LOBBY_KEY.encode(), LOBBY_VAL.encode()
            )
            steam.dll.SteamAPI_ISteamFriends_SetRichPresence(
                steam.friends_iface, b"status", b"Hosting a Carnivores hunt"
            )
            state["lobby_marked"] = True
        log("=" * 60)
        log("LOBBY READY - give your friend this lobby id to join:")
        log("    {}".format(lobby))
        log("they run:  steam_relay join {}".format(lobby))
        log("=" * 60)
        log("Press H in the game as normal to start hosting the hunt.")

    last_tick = 0.0
    seen_game = False
    while True:
        running = carnivores_running()
        if running:
            seen_game = True
        elif seen_game:
            log("carnivores.exe is not running - exiting")
            break
        steam.pump_callbacks(
            on_lobby_created=on_created,
            on_session_request=relay.on_session_request,
        )
        for steamid64, payload in steam.receive_messages(0):
            relay.on_game_data(steamid64, payload)
        for steamid64, _ in steam.receive_messages(1):
            relay.on_keepalive(steamid64)
        relay.pump_game_replies()
        if time.time() - last_tick > PING_INTERVAL:
            relay.tick()
            last_tick = time.time()
        time.sleep(0.01)
    steam.cleanup()


def run_join(lobby_id):
    log("Steam Relay - JOIN mode (lobby {})".format(lobby_id))
    steam = Steam(DLL_PATH)
    if not steam.init():
        return
    launch_game()

    state = {"relay": None}

    def on_enter(lobby, response):
        if response != 1:
            log("Could not join that lobby (response {}). Check the lobby id.".format(response))
            return
        steam.lobby_id = lobby
        host64 = steam.dll.SteamAPI_ISteamMatchmaking_GetLobbyOwner(steam.mm_iface, lobby)
        log("joined lobby, host is {}".format(steam.friend_name(host64)))
        relay = JoinRelay(steam, host64)
        state["relay"] = relay
        log("=" * 60)
        log("READY - in coop_hunt, press the Steam-relay join key now.")
        log("(it connects to 127.0.0.1:{})".format(JOIN_LOCAL_PORT))
        log("=" * 60)

    steam.join_lobby(lobby_id)
    last_tick = 0.0
    seen_game = False
    while True:
        running = carnivores_running()
        if running:
            seen_game = True
        elif seen_game:
            log("carnivores.exe is not running - exiting")
            break
        relay = state["relay"]
        if relay and relay.host_is_lost():
            log("exiting - the host is gone")
            break
        steam.pump_callbacks(
            on_lobby_enter=on_enter,
            on_session_request=relay.on_session_request if relay else None,
        )
        if relay:
            for steamid64, payload in steam.receive_messages(0):
                relay.on_game_data(steamid64, payload)
            for steamid64, _ in steam.receive_messages(1):
                relay.on_keepalive(steamid64)
            relay.pump_game_to_steam()
            if time.time() - last_tick > PING_INTERVAL:
                relay.tick()
                last_tick = time.time()
        time.sleep(0.01)
    steam.cleanup()


def main():
    args = sys.argv[1:]
    mode = args[0].lower() if args else None
    if mode not in ("host", "join"):
        print("Steam Relay for Carnivores coop_hunt")
        print()
        choice = input("Host a hunt or join one? [h/j]: ").strip().lower()
        if choice.startswith("h"):
            mode = "host"
        else:
            mode = "join"
            lobby = input("Lobby id your friend gave you: ").strip()
            args = ["join", lobby]
    if mode == "host":
        run_host()
    else:
        if len(args) < 2:
            print("Usage: steam_relay join <lobbyid>")
            return
        try:
            lobby_id = int(args[1])
        except ValueError:
            print("That doesn't look like a lobby id (should be a long number).")
            return
        run_join(lobby_id)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
    except Exception as e:
        log("fatal error: {}".format(e))
        raise
    input("Press Enter to close...")
