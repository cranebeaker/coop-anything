#include "win_min.h"
#include "coop_game.h"

static void log_text(CoopGame* g, const char* line)
{
    g->calls.log(g->calls.user, line);
}

// Logs `line` with its first '#' replaced by the slot number.
static void log_slot(CoopGame* g, const char* line, int slot)
{
    char buf[64];
    int i = 0;
    for (; line[i] && i < (int)sizeof(buf) - 1; i++)
        buf[i] = line[i] == '#' ? (char)('0' + slot) : line[i];
    buf[i] = '\0';
    log_text(g, buf);
}

// ================= start and stop =================

static void on_packet(void* user, const void* packet, int len, const CoopNetAddress* from, int slot)
{
    CoopGame* g = (CoopGame*)user;
    if (((const CoopPacketHeader*)packet)->type == COOP_PKT_PLAYER_STATE) {
        coop_interp_push(&g->interp, (const CoopPlayerState*)packet, g->relay.now_ms);
    } else if (((const CoopPacketHeader*)packet)->type == COOP_PKT_LEAVE) {
        int left = ((const CoopLeave*)packet)->slot;
        if (left == COOP_HOST_SLOT) coop_interp_reset(&g->interp); // the session is over
        else coop_interp_remove(&g->interp, left);
    }
}

static int on_event(void* user, const CoopWorldEvent* ev, int catch_up)
{
    CoopGame* g = (CoopGame*)user;
    if (!g->calls.apply) return 1;
    g->applying = 1;
    int done = g->calls.apply(g->calls.user, ev, catch_up);
    g->applying = 0;
    return done;
}

int coop_game_send_event(CoopGame* g, const CoopWorldEvent* ev)
{
    return !g->applying && coop_relay_send_event(&g->relay, ev) == 0;
}

int coop_game_start(CoopGame* g, const CoopGameCalls* calls, int is_host,
                    unsigned int ip, unsigned short port)
{
    g->calls = *calls;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) {
        g->puppets[i] = NULL;
        g->spawn_failed[i] = 0;
    }
    g->last_send_ms = calls->now_ms(calls->user);
    g->level = 0;
    g->applying = 0;
    g->logged_slot = -1;
    g->logged_full = 0;
    coop_interp_init(&g->interp, COOP_INTERP_DELAY_MS);
    coop_relay_init(&g->relay, is_host);
    coop_relay_set_sink(&g->relay, on_packet, g);
    coop_relay_set_apply(&g->relay, on_event);

    if (coop_net_init() != 0) {
        log_text(g, "[COOP ERROR] Windows sockets did not start");
        return -1;
    }
    if ((is_host ? coop_relay_host_start(&g->relay, ip, port)
                 : coop_relay_client_start(&g->relay, ip, port)) != 0) {
        log_text(g, is_host ? "[COOP ERROR] cannot listen: address not on this PC, or port in use"
                            : "[COOP ERROR] cannot open a socket");
        coop_net_shutdown();
        return -1;
    }
    if (!is_host) coop_relay_join(&g->relay);
    log_text(g, is_host ? "[COOP] hosting" : "[COOP] joining");
    return 0;
}

// Reads decimal digits, moving *s past them. -1 if there are none or the value is above max.
static int parse_uint(const char** s, int max)
{
    int v = 0;
    if (**s < '0' || **s > '9') return -1;
    for (; **s >= '0' && **s <= '9'; (*s)++) {
        v = v * 10 + (**s - '0');
        if (v > max) return -1;
    }
    return v;
}

static int parse_ipv4(const char* s, unsigned int* ip)
{
    *ip = 0;
    for (int i = 0; i < 4; i++) {
        int part = parse_uint(&s, 255);
        if (part < 0 || *s != (i < 3 ? '.' : '\0')) return 0;
        *ip |= (unsigned int)part << (8 * i); // network byte order
        s++;
    }
    return 1;
}

// Returns 0 when the variable is unset, empty or does not fit.
static int read_env(const char* name, char* out, DWORD cap)
{
    DWORD n = GetEnvironmentVariableA(name, out, cap);
    return n > 0 && n < cap;
}

static int same(const char* a, const char* b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

int coop_game_start_from_env(CoopGame* g, const CoopGameCalls* calls)
{
    char role[8], address[16], digits[8];
    const char* s = digits;
    unsigned int ip;
    int port, is_host;

    if (GetEnvironmentVariableA("COOP_ROLE", role, sizeof(role)) == 0) return -1;
    if (!read_env("COOP_ROLE", role, sizeof(role))) role[0] = '\0'; // too long
    is_host = same(role, "host");
    if (!is_host && !same(role, "client")) {
        calls->log(calls->user, "[COOP ERROR] COOP_ROLE must be host or client");
        return -1;
    }
    if (!read_env("COOP_ADDRESS", address, sizeof(address)) || !parse_ipv4(address, &ip) || (!is_host && ip == 0)) {
        calls->log(calls->user, "[COOP ERROR] COOP_ADDRESS must be an IPv4 address");
        return -1;
    }
    port = read_env("COOP_PORT", digits, sizeof(digits)) ? parse_uint(&s, 65535) : -1;
    if (port <= 0 || *s) {
        calls->log(calls->user, "[COOP ERROR] COOP_PORT must be 1 to 65535");
        return -1;
    }
    return coop_game_start(g, calls, is_host, ip, (unsigned short)port);
}

static void remove_puppet(CoopGame* g, int slot)
{
    if (!g->puppets[slot]) return;
    g->calls.remove(g->calls.user, g->puppets[slot]);
    g->puppets[slot] = NULL;
    log_slot(g, "[COOP] player # gone, puppet removed", slot);
}

void coop_game_stop(CoopGame* g)
{
    if (!g->relay.started) return;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) remove_puppet(g, i);
    coop_relay_stop(&g->relay);
    coop_net_shutdown();
}

// ================= every frame =================

static void send_hero(CoopGame* g, unsigned int now)
{
    const unsigned int interval = 1000 / COOP_TICK_RATE;
    CoopPlayerState state;
    if (now - g->last_send_ms < interval) return;
    // Step by the interval, not to `now`, so the frame time does not lower the rate.
    g->last_send_ms += interval;
    if (now - g->last_send_ms >= interval) g->last_send_ms = now;

    if (!g->relay.is_host && g->relay.slot < 0) return; // the host would ignore it
    memset(&state, 0, sizeof(state));
    if (!g->calls.read_hero(g->calls.user, &state)) return;
    g->level = state.level;
    coop_relay_send_state(&g->relay, &state);
}

static void update_puppet(CoopGame* g, int slot, unsigned int now)
{
    CoopPlayerState state;
    if (!coop_interp_sample(&g->interp, slot, now, &state) || state.level != g->level) {
        remove_puppet(g, slot);
        return;
    }
    if (g->puppets[slot]) {
        if (g->calls.move(g->calls.user, g->puppets[slot], &state)) return;
        g->puppets[slot] = NULL;
        log_slot(g, "[COOP] player # puppet was destroyed by the game", slot);
    }
    if (g->spawn_failed[slot] && now - g->spawn_failed_ms[slot] < COOP_GAME_SPAWN_RETRY_MS) return;
    g->puppets[slot] = g->calls.spawn(g->calls.user, slot, &state);
    g->spawn_failed[slot] = !g->puppets[slot];
    g->spawn_failed_ms[slot] = now;
    if (g->puppets[slot]) log_slot(g, "[COOP] player # here, puppet spawned", slot);
}

void coop_game_tick(CoopGame* g)
{
    if (!g->relay.started) return;
    unsigned int now = g->calls.now_ms(g->calls.user);

    coop_relay_pump(&g->relay, now);
    if (g->relay.slot != g->logged_slot) {
        g->logged_slot = g->relay.slot;
        if (g->relay.slot < 0) log_text(g, "[COOP] lost the host, retrying");
        else log_slot(g, "[COOP] connected as player #", g->relay.slot);
    }
    if (g->relay.full != g->logged_full) {
        g->logged_full = g->relay.full;
        if (g->relay.full) log_text(g, "[COOP] the session is full, retrying");
    }

    send_hero(g, now);
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) update_puppet(g, i, now);
}
