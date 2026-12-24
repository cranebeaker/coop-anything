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
        // Our own, from before our address changed and the host gave us a new slot.
        if (!g->relay.is_host && ((const CoopPlayerState*)packet)->slot == g->relay.slot) return;
        coop_interp_push(&g->interp, (const CoopPlayerState*)packet, g->relay.now_ms);
        g->left[((const CoopPlayerState*)packet)->slot] = 0;
    } else if (((const CoopPacketHeader*)packet)->type == COOP_PKT_ENEMY_STATE) {
        coop_enemies_push(&g->enemies, (const CoopEnemyPacket*)packet, g->relay.now_ms);
    } else if (((const CoopPacketHeader*)packet)->type == COOP_PKT_LEAVE) {
        int left = ((const CoopLeave*)packet)->slot;
        if (left == COOP_HOST_SLOT) { // the session is over
            coop_interp_reset(&g->interp);
            coop_enemies_reset(&g->enemies);
            for (int i = 0; i < COOP_MAX_PLAYERS; i++) g->left[i] = 1;
        } else {
            coop_interp_remove(&g->interp, left);
            g->left[left] = 1;
        }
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

static void on_message(void* user, const CoopMessage* msg)
{
    CoopGame* g = (CoopGame*)user;
    if (g->calls.message) g->calls.message(g->calls.user, msg);
}

int coop_game_send_message(CoopGame* g, const CoopMessage* msg)
{
    return coop_relay_send_message(&g->relay, msg) == 0;
}

int coop_game_send_event(CoopGame* g, const CoopWorldEvent* ev)
{
    return !g->applying && coop_relay_send_event(&g->relay, ev) == 0;
}

int coop_game_start(CoopGame* g, const CoopGameCalls* calls, int is_host,
                    unsigned int ip, unsigned short port, const char* password)
{
    g->calls = *calls;
    g->sessions++;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) {
        g->puppets[i] = NULL;
        g->spawn_failed[i] = 0;
        g->left[i] = 0;
    }
    g->last_send_ms = g->last_enemy_ms = calls->now_ms(calls->user);
    g->level = 0;
    g->alive = 0;
    g->applying = 0;
    g->logged_slot = -1;
    g->logged_answer = COOP_JOIN_OK;
    g->logged_version = 0;
    coop_interp_init(&g->interp, COOP_INTERP_DELAY_MS);
    coop_enemies_reset(&g->enemies);
    coop_relay_init(&g->relay, is_host);
    coop_relay_set_sink(&g->relay, on_packet, g);
    coop_relay_set_apply(&g->relay, on_event);
    coop_relay_set_message(&g->relay, on_message);

    if (coop_relay_set_password(&g->relay, password) != 0) {
        log_text(g, "[COOP ERROR] Windows cryptography did not start");
        return -1;
    }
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
    log_text(g, !is_host ? "[COOP] joining" : password[0] ? "[COOP] hosting, with a password" : "[COOP] hosting, no password");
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
    char role[8], address[16], digits[8], password[COOP_PASSWORD_MAX + 1];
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
    if (GetEnvironmentVariableA("COOP_PASSWORD", password, sizeof(password)) == 0) password[0] = '\0';
    else if (!read_env("COOP_PASSWORD", password, sizeof(password))) {
        calls->log(calls->user, "[COOP ERROR] COOP_PASSWORD is longer than 63 characters");
        return -1;
    }
    return coop_game_start(g, calls, is_host, ip, (unsigned short)port, password);
}

static void remove_puppet(CoopGame* g, int slot)
{
    if (!g->puppets[slot]) return;
    g->calls.remove(g->calls.user, g->puppets[slot]);
    g->puppets[slot] = NULL;
    log_slot(g, "[COOP] player # puppet removed", slot);
}

void coop_game_stop(CoopGame* g)
{
    if (!g->relay.started) return;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) remove_puppet(g, i);
    coop_relay_stop(&g->relay);
    coop_net_shutdown();
}

// ================= every frame =================

static int is_due(unsigned int* last_ms, unsigned int now, unsigned int rate)
{
    const unsigned int interval = 1000 / rate;
    if (now - *last_ms < interval) return 0;
    // Step by the interval, not to `now`, so the frame time does not lower the rate.
    *last_ms += interval;
    if (now - *last_ms >= interval) *last_ms = now;
    return 1;
}

static float clamp_speed(float v) // receivers refuse anything faster (a scripted fall or teleport)
{
    return v > COOP_SPEED_LIMIT ? COOP_SPEED_LIMIT : v < -COOP_SPEED_LIMIT ? -COOP_SPEED_LIMIT : v;
}

static void send_hero(CoopGame* g, unsigned int now)
{
    CoopPlayerState state;
    if (!is_due(&g->last_send_ms, now, COOP_TICK_RATE)) return;

    if (!g->relay.is_host && g->relay.slot < 0) return; // the host would ignore it
    memset(&state, 0, sizeof(state));
    int have_hero = g->calls.read_hero(g->calls.user, &state);
    g->alive = have_hero && !(state.flags & COOP_FLAG_DEAD);
    if (!have_hero) return;
    g->level = state.level;
    for (int i = 0; i < 3; i++) state.vel[i] = clamp_speed(state.vel[i]);
    coop_relay_send_state(&g->relay, &state);
}

// Host: sends its enemies. Client: shows the host's.
static void update_enemies(CoopGame* g, unsigned int now)
{
    CoopEnemy list[COOP_ENEMY_MAX];
    if (g->relay.is_host) {
        if (!g->calls.read_enemies || !is_due(&g->last_enemy_ms, now, COOP_ENEMY_RATE)) return;
        memset(list, 0, sizeof(list));
        int n = g->calls.read_enemies(g->calls.user, list, COOP_ENEMY_MAX), good = 0;
        for (int i = 0; i < n && i < COOP_ENEMY_MAX; i++) {
            list[i].vel[0] = clamp_speed(list[i].vel[0]);
            list[i].vel[1] = clamp_speed(list[i].vel[1]);
            if (coop_enemy_ok(&list[i])) list[good++] = list[i]; // a bad one would cost the whole packet
        }
        coop_relay_send_enemies(&g->relay, g->level, list, good);
    } else if (g->calls.enemies && g->relay.slot >= 0) {
        int n = coop_enemies_sample(&g->enemies, g->level, now, list);
        if (n >= 0) g->calls.enemies(g->calls.user, list, n);
    }
}

static void update_puppet(CoopGame* g, int slot, unsigned int now)
{
    CoopPlayerState state;
    if (!g->alive || !g->level || !coop_interp_sample(&g->interp, slot, now, &state) || state.level != g->level) {
        remove_puppet(g, slot);
        return;
    }
    if (g->puppets[slot]) {
        if (g->calls.move(g->calls.user, g->puppets[slot], &state)) return;
        g->puppets[slot] = NULL;
        log_slot(g, "[COOP] player # puppet was destroyed by the game", slot);
        g->spawn_failed[slot] = 1; // it may do so again: do not spawn one every frame
        g->spawn_failed_ms[slot] = now;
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
        coop_interp_remove(&g->interp, g->relay.slot); // whoever had this slot, it is ours now
        if (g->relay.slot < 0) log_text(g, "[COOP] lost the host, retrying");
        else log_slot(g, "[COOP] connected as player #", g->relay.slot);
    }
    if (g->relay.answer != g->logged_answer) {
        g->logged_answer = g->relay.answer;
        if (g->relay.answer == COOP_JOIN_FULL) log_text(g, "[COOP] the session is full, retrying");
        if (g->relay.answer == COOP_JOIN_WRONG_PASSWORD) log_text(g, "[COOP ERROR] wrong password");
        if (g->relay.answer == COOP_JOIN_VERSION) log_text(g, "[COOP ERROR] the host has another version of the mod");
    }
    if (g->relay.stats.rx_version && !g->logged_version) {
        g->logged_version = 1;
        log_text(g, "[COOP ERROR] a player with another version of the mod tried to join");
    }

    send_hero(g, now);
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) update_puppet(g, i, now);
    update_enemies(g, now);
}
