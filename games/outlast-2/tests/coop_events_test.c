// World events, messages and enemies through a bad network: a real host and three real clients (seven in the last test), each behind
// its own proxy that drops, duplicates, delays and reorders packets. No game needed.
// Freestanding (no CRT), like the proxy DLL. Build + run: games/outlast-2/tests/run.bat

#include "test_util.h"
#include "coop_game.h"
#include "bad_network.h"

#define CLIENTS     3
#define FULL        (COOP_MAX_PLAYERS - 1)
#define DOORS       8
#define FLAGS       12
#define HIST        2048

// ================= fake game world =================

typedef struct World {
    CoopWorldEvent door[DOORS + 1]; // ids 1 to DOORS
    unsigned char  flag[FLAGS];
    unsigned int   checkpoint;
    int            went_back;
    int            busy;     // refuse events, as while loading
    int            applied, live, skipped_checkpoint, checkpoints;
    unsigned int   hist[HIST]; // ids of story events, in the order they arrived
    int            hist_count;
    CoopEnemy      horde[COOP_ENEMY_MAX], seen[COOP_ENEMY_MAX]; // host: its enemies; client: drawn last
    int            horde_count, seen_count, seen_calls;
    int            hits[HIST], hit_count; // amounts, in the order they arrived
    int            revives[COOP_MAX_PLAYERS]; // live ones, by the slot they are about
} World;

static World    g_world[FULL + 1]; // [0] = host
static CoopGame g_game[FULL + 1];
static int      g_clients = CLIENTS;

static void set_world(World* w, const CoopWorldEvent* ev)
{
    if (ev->kind == COOP_EVENT_DOOR && ev->id <= DOORS) w->door[ev->id] = *ev;
    if (ev->kind == COOP_EVENT_STORY && ev->id < FLAGS) w->flag[ev->id] = ev->flags;
    if (ev->kind == COOP_EVENT_CHECKPOINT) { w->checkpoint = ev->id; w->went_back |= ev->flags; }
}

static unsigned int fake_now(void* user) { return g_clock; }
static void fake_log(void* user, const char* line) { }
static int fake_read(void* user, CoopPlayerState* out) { return 0; }
static void* fake_spawn(void* user, int slot, const CoopPlayerState* at) { return NULL; }
static int fake_move(void* user, void* puppet, const CoopPlayerState* to) { return 0; }
static void fake_remove(void* user, void* puppet) { }

static int fake_apply(void* user, const CoopWorldEvent* ev, int catch_up)
{
    World* w = (World*)user;
    if (w->busy) return 0;
    // The real game does this: changing something makes it report a change.
    CHECK(coop_game_send_event(&g_game[w - g_world], ev) == 0);
    w->applied++;
    w->checkpoints += ev->kind == COOP_EVENT_CHECKPOINT;
    if (!catch_up) {
        w->live++;
        if (ev->kind == COOP_EVENT_CHECKPOINT && ev->id > w->checkpoint + 1) w->skipped_checkpoint++;
    }
    if (ev->kind == COOP_EVENT_STORY && w->hist_count < HIST) w->hist[w->hist_count++] = ev->id | ev->flags << 8;
    if (ev->kind == COOP_EVENT_REVIVE && !catch_up) w->revives[ev->id]++;
    set_world(w, ev);
    return 1;
}

static int fake_read_enemies(void* user, CoopEnemy* out, int cap)
{
    World* w = (World*)user;
    for (int i = 0; i < w->horde_count && i < cap; i++) out[i] = w->horde[i];
    return w->horde_count;
}

static void fake_enemies(void* user, const CoopEnemy* list, int count)
{
    World* w = (World*)user;
    w->seen_calls++;
    w->seen_count = count;
    for (int i = 0; i < count; i++) w->seen[i] = list[i];
}

static void fake_message(void* user, const CoopMessage* msg)
{
    World* w = (World*)user;
    CHECK(msg->kind == COOP_MSG_DAMAGE && msg->type == 7 && msg->id == 99);
    if (w->hit_count < HIST) w->hits[w->hit_count++] = msg->amount;
}

static int same_world(const World* a, const World* b)
{
    for (int i = 1; i <= DOORS; i++)
        if (a->door[i].value != b->door[i].value || a->door[i].flags != b->door[i].flags) return 0;
    for (int i = 0; i < FLAGS; i++)
        if (a->flag[i] != b->flag[i]) return 0;
    return a->checkpoint == b->checkpoint;
}

// Changes a world and reports it, as a player would.
static int act(int who, unsigned char kind, unsigned int id, unsigned char flags, float value)
{
    CoopWorldEvent ev = { id, value, kind, flags, 0 };
    if (!coop_game_send_event(&g_game[who], &ev)) return 0;
    set_world(&g_world[who], &ev);
    return 1;
}

static void act_random(int who)
{
    if (rnd(2)) act(who, COOP_EVENT_DOOR, 1 + rnd(DOORS), (unsigned char)rnd(8), (float)rnd(100) / 100.0f);
    else        act(who, COOP_EVENT_STORY, rnd(FLAGS), (unsigned char)rnd(2), 0.0f);
}

static Proxy g_proxy[FULL + 1];
static int g_frozen[FULL + 1];

static void run_ms(int ms)
{
    for (int t = 0; t < ms; t += 10) {
        g_clock += 10;
        for (int i = 0; i <= g_clients; i++) {
            if (!g_frozen[i]) coop_game_tick(&g_game[i]);
            if (i) run_proxy(&g_proxy[i], 0);
        }
        if (t % 1000 == 990) Sleep(1);
    }
}

static int start(int who)
{
    CoopGameCalls c = { &g_world[who], fake_now, fake_log, fake_read, fake_spawn, fake_move, fake_remove, fake_apply, fake_read_enemies, fake_enemies, fake_message };
    unsigned short port = 0;
    memset(&g_world[who], 0, sizeof(World));
    g_frozen[who] = 0;
    if (who) coop_net_local_port(g_proxy[who].near_sock, &port);
    return coop_game_start(&g_game[who], &c, who == 0, LOOPBACK_IP, port, "");
}

// Host and the first `clients` clients connected over the given network.
static void begin(int clients, unsigned int drop, unsigned int dup, unsigned int delay)
{
    g_drop = drop; g_dup = dup; g_delay = delay;
    g_dropped = g_doubled = g_overflow = 0;
    g_clients = clients > CLIENTS ? clients : CLIENTS;
    CHECK(start(0) == 0);
    g_host_addr.ip = LOOPBACK_IP;
    CHECK(coop_net_local_port(g_game[0].relay.sock, &g_host_addr.port) == 0);
    for (int i = 1; i <= g_clients; i++) {
        open_proxy(&g_proxy[i]);
        g_game[i].relay.started = 0;
        if (i <= clients) CHECK(start(i) == 0);
    }
    run_ms(drop ? 6000 : 300);
    for (int i = 1; i <= clients; i++) CHECK(g_game[i].relay.slot > 0);
}

static void end(void)
{
    for (int i = g_clients; i >= 0; i--) coop_game_stop(&g_game[i]);
    for (int i = 1; i <= g_clients; i++) close_proxy(&g_proxy[i]);
    CHECK(g_overflow == 0);
}

// ================= tests =================

static void test_clean_network(void)
{
    begin(3, 0, 0, 0);
    CHECK(act(1, COOP_EVENT_DOOR, 3, COOP_DOOR_LOCKED | COOP_DOOR_BROKEN, 0.5f));
    CHECK(act(0, COOP_EVENT_STORY, 7, 1, 0.0f));
    CHECK(act(2, COOP_EVENT_CHECKPOINT, 1, 0, 0.0f));
    run_ms(100);
    for (int i = 1; i <= CLIENTS; i++) CHECK(same_world(&g_world[0], &g_world[i]));
    CHECK(g_world[3].door[3].value == 0.5f && g_world[3].door[3].flags == 3);
    CHECK(g_world[0].applied == 2);                             // everything but its own
    CHECK(g_world[1].applied == 2 && g_world[2].applied == 2);  // the sender gets no echo
    CHECK(g_world[3].applied == 3 && g_world[3].live == 3);

    CoopWorldEvent bad = { 0, 0.0f, COOP_EVENT_DOOR, 0, 0 };
    CHECK(coop_game_send_event(&g_game[0], &bad) == 0); // a door without a guid
    bad.kind = 9;
    CHECK(coop_game_send_event(&g_game[0], &bad) == 0);
    end();
    CHECK(coop_game_send_event(&g_game[0], &bad) == 0); // stopped
}

// Every event exactly once and in order, in both directions and through the host.
static void test_once_in_order(void)
{
    begin(3, 25, 15, 80);
    const int count = 600;
    for (int i = 0; i < count; i++) {
        CHECK(act(1, COOP_EVENT_STORY, (unsigned)i % 256, (unsigned char)(i / 256 & 1), 0.0f));
        if (i % 6 == 0) CHECK(act(0, COOP_EVENT_CHECKPOINT, (unsigned)i / 6, 0, 0.0f));
        run_ms(30);
    }
    run_ms(8000);
    for (int who = 0; who <= CLIENTS; who++) {
        if (who == 1) continue;
        const World* w = &g_world[who];
        int wrong = 0;
        for (int i = 0; i < w->hist_count; i++)
            wrong += w->hist[i] != ((unsigned)i % 256 | (unsigned)(i / 256 & 1) << 8);
        CHECK(w->hist_count == count);
        CHECK(wrong == 0);
        CHECK(w->checkpoint == 99 && w->skipped_checkpoint == 0);
    }
    CHECK(g_world[1].applied == 100 && g_world[1].skipped_checkpoint == 0);
    CHECK(g_dropped > 500 && g_doubled > 300); // the network really was bad
    end();
}

// Everyone changes the same few things at once: all must end up the same.
static void test_everyone_agrees(void)
{
    for (int round = 0; round < 6; round++) {
        begin(3, 20, 10, 150);
        for (int i = 0; i < 300; i++) {
            act_random((int)rnd(CLIENTS + 1));
            if (rnd(3) == 0) run_ms(10 * (1 + (int)rnd(10)));
        }
        run_ms(6000);
        for (int i = 1; i <= CLIENTS; i++) CHECK(same_world(&g_world[0], &g_world[i]));
        end();
    }
}

static void test_late_join(void)
{
    begin(1, 20, 10, 80);
    // More changes than the log keeps, so only the table can bring a newcomer up to date.
    CHECK(act(0, COOP_EVENT_CHECKPOINT, 5, 0, 0.0f)); // never touched again
    for (int i = 0; i < 400; i++) {
        act_random(i & 1);
        run_ms(20);
    }
    CHECK(g_game[0].relay.feed.head > COOP_FEED_LOG);
    CHECK(start(2) == 0);
    CHECK(coop_game_send_event(&g_game[2], &g_world[0].door[1]) == 0); // not connected yet
    for (int i = 0; i < 50; i++) {    // changes go on meanwhile
        act_random(i & 1);
        act(0, COOP_EVENT_CHECKPOINT, 6 + (unsigned)i, 0, 0.0f);
        run_ms(50);
    }
    run_ms(8000);
    CHECK(same_world(&g_world[0], &g_world[2]) && same_world(&g_world[0], &g_world[1]));
    CHECK(g_world[2].checkpoint == 55 && g_world[2].skipped_checkpoint == 0);
    CHECK(g_world[2].applied - g_world[2].live > 0); // the current state, not the history
    CHECK(g_world[2].applied < 200);
    end();
}

static void test_vanish_mid_send(void)
{
    begin(3, 20, 10, 80);
    for (int i = 0; i < 40; i++) act(1, COOP_EVENT_STORY, (unsigned)i, 1, 0.0f);
    run_ms(60); // only part of it can have got out
    g_frozen[1] = 1;
    int got = g_world[0].hist_count;
    CHECK(got < 40);
    for (int i = 0; i < 40; i++) act_random(rnd(2) ? 0 : 2);
    run_ms(COOP_RELAY_TIMEOUT_MS + 5000);
    CHECK(coop_relay_player_count(&g_game[0].relay) == 2);
    CHECK(same_world(&g_world[0], &g_world[2]) && same_world(&g_world[0], &g_world[3]));

    // It was only hanging: the rest of its events arrive, and it catches up.
    g_frozen[1] = 0;
    run_ms(10000);
    CHECK(coop_relay_player_count(&g_game[0].relay) == 3);
    for (int i = 1; i <= CLIENTS; i++) CHECK(same_world(&g_world[0], &g_world[i]));
    int last = -1;
    for (int i = 0; i < g_world[3].hist_count; i++)
        if (g_world[3].hist[i] == (39u | 1u << 8)) last = i;
    CHECK(last >= 0);

    // Killed and started again: a new process with an empty world.
    g_game[1].relay.joining = 0;
    coop_net_close(g_game[1].relay.sock);
    CHECK(start(1) == 0);
    run_ms(8000);
    CHECK(same_world(&g_world[0], &g_world[1]));
    end();
}

static void test_busy_game(void)
{
    begin(2, 20, 10, 80);
    g_world[1].busy = 1;
    for (int i = 0; i < 100; i++) { act(0, COOP_EVENT_STORY, (unsigned)i, 1, 0.0f); run_ms(10); }
    run_ms(3000);
    CHECK(g_world[1].applied == 0 && g_world[2].applied == 100);
    g_world[1].busy = 0;
    run_ms(6000);
    CHECK(g_world[1].hist_count == 100 && g_world[1].live == 100);
    int wrong = 0;
    for (int i = 0; i < g_world[1].hist_count; i++) wrong += (g_world[1].hist[i] & 0xFF) != (unsigned)i;
    CHECK(wrong == 0);

    // Busy for longer than the log lasts: the current state is enough.
    g_world[1].busy = 1;
    for (int i = 0; i < 400; i++) {
        act_random(0);
        if (i % 40 == 0) act(0, COOP_EVENT_CHECKPOINT, 1 + (unsigned)i / 40, 0, 0.0f);
        run_ms(20);
    }
    g_world[1].busy = 0;
    run_ms(8000);
    CHECK(same_world(&g_world[0], &g_world[1]));
    CHECK(g_world[1].applied - g_world[1].live > 0 && g_world[1].skipped_checkpoint == 0);
    end();
}

// A client's change is still under way when the host restarts. The new host numbers its events
// from 1 again, so what the client had "seen" from the old one must not count.
static int hit(int who, int to, int amount);

static void test_host_restart(void)
{
    begin(2, 0, 0, 0);
    for (int i = 0; i < 50; i++) act(0, COOP_EVENT_STORY, (unsigned)i % FLAGS, 1, 0.0f);
    for (int i = 0; i < 5; i++) CHECK(hit(0, COOP_SLOT_ALL, i));
    run_ms(500);
    CHECK(g_world[1].hit_count == 5);
    CHECK(act(1, COOP_EVENT_DOOR, 1, 0, 0.25f));
    unsigned short port = g_host_addr.port;
    coop_net_close(g_game[0].relay.sock); // killed
    CoopGameCalls c = g_game[0].calls;
    memset(&g_world[0], 0, sizeof(World));
    CHECK(coop_game_start(&g_game[0], &c, 1, LOOPBACK_IP, port, "") == 0);
    CHECK(act(0, COOP_EVENT_DOOR, 1, 0, 0.75f));
    run_ms(4000);
    CHECK(g_world[0].door[1].value == g_world[1].door[1].value);
    CHECK(g_world[0].door[1].value == g_world[2].door[1].value);
    CHECK(hit(0, COOP_SLOT_ALL, 5));
    run_ms(300);
    CHECK(g_world[1].hit_count == 6 && g_world[2].hit_count == 6);
    end();
}

static int hit(int who, int to, int amount)
{
    CoopMessage m = { 99, (short)amount, 7, 0, COOP_MSG_DAMAGE, (unsigned char)to, 0 };
    return coop_game_send_message(&g_game[who], &m);
}

static void test_messages_once_in_order(void)
{
    begin(3, 25, 15, 80);
    g_world[2].busy = 1; // a world event that cannot be applied yet does not hold up messages
    CHECK(act(0, COOP_EVENT_STORY, 1, 1, 0.0f));
    const int count = 400;
    for (int i = 0; i < count; i++) {
        CHECK(hit(0, i % 4 ? i % 4 : COOP_SLOT_ALL, i)); // 0, 4, 8... to everyone
        run_ms(30);
    }
    run_ms(5000);
    for (int who = 1; who <= CLIENTS; who++) {
        const World* w = &g_world[who];
        int slot = g_game[who].relay.slot, n = 0, wrong = 0;
        for (int i = 0; i < count; i++)
            if (i % 4 == 0 || i % 4 == slot) { wrong += n >= w->hit_count || w->hits[n] != i; n++; }
        CHECK(w->hit_count == n && wrong == 0);
    }
    CHECK(g_world[0].hit_count == 0);

    CHECK(hit(1, 2, 1) == 0 && hit(1, COOP_SLOT_ALL, 1) == 0); // only the host
    CHECK(hit(0, 0, 1) == 0 && hit(0, 8, 1) == 0 && hit(0, 1, -1) == 0);
    CHECK(hit(0, 5, 1) == 0); // nobody there
    end();
}

// Messages are moments: only those connected when one is sent get it.
static void test_messages_are_moments(void)
{
    begin(2, 20, 10, 80);
    for (int i = 0; i < 300; i++) { act_random(0); if (i < 5) CHECK(hit(0, COOP_SLOT_ALL, i)); }
    CHECK(start(3) == 0);
    for (int t = 0; t < 20000 && !g_game[0].relay.session.players[3].active; t += 10) run_ms(10);
    CHECK(g_world[3].applied == 0); // still catching up on 300 world events
    CHECK(hit(0, COOP_SLOT_ALL, 1000));
    run_ms(8000);
    CHECK(g_world[3].hit_count == 1 && g_world[3].hits[0] == 1000);
    CHECK(g_world[1].hit_count == 6 && g_world[2].hit_count == 6);
    CHECK(same_world(&g_world[0], &g_world[3]));

    CHECK(g_world[3].checkpoints <= 1);

    // Client 1 hangs before its hit arrives. By the time it is back, the hit is old.
    int slot = g_game[1].relay.slot;
    g_frozen[1] = 1;
    CHECK(hit(0, slot, 2000));
    run_ms(COOP_RELAY_TIMEOUT_MS + 1000);
    CHECK(hit(0, slot, 2001) == 0); // gone
    CHECK(hit(0, COOP_SLOT_ALL, 2002));
    g_drop = g_dup = g_delay = 0;
    memset(g_proxy[1].held, 0, sizeof(g_proxy[1].held));
    CoopNetAddress from;
    unsigned char lost[COOP_PACKET_MAX];
    while (coop_net_recv(g_game[1].relay.sock, lost, sizeof(lost), &from) != COOP_NET_EMPTY) {}
    g_frozen[1] = 0;
    run_ms(3000);
    CHECK(g_game[1].relay.slot > 0 && g_world[1].hit_count == 6);
    CHECK(hit(0, g_game[1].relay.slot, 2003));
    run_ms(200);
    CHECK(g_world[1].hit_count == 7 && g_world[1].hits[6] == 2003);
    CHECK(g_world[2].hits[g_world[2].hit_count - 1] == 2002);
    end();
}

static const CoopEnemy* seen(const World* w, unsigned int id)
{
    for (int i = 0; i < w->seen_count; i++) if (w->seen[i].id == id) return &w->seen[i];
    return NULL;
}

static void test_enemies(void)
{
    begin(2, 20, 10, 60);
    World* h = &g_world[0];
    h->horde_count = 20; // more than one packet
    for (int i = 0; i < 20; i++) {
        CoopEnemy e = { 100 + i, { 0.0f, i * 1000.0f, 0.0f }, { 300.0f, 0.0f }, 5, 6, 7, 8, 1, 1, 2 };
        h->horde[i] = e;
    }
    h->horde[3].vel[1] = 9000.0f;       // slowed down, not lost
    int missing = 0, off = 0;
    for (int t = 0; t < 6000; t += 10) {
        for (int i = 0; i < 20; i++) h->horde[i].pos[0] += 3.0f;
        run_ms(10);
        if (t < 1000) continue;
        for (int c = 1; c <= 2; c++) {
            if (g_world[c].seen_count != 20) missing++;
            float x = g_world[c].seen_count ? g_world[c].seen[0].pos[0] : 0.0f, behind = h->horde[0].pos[0] - x;
            if (behind < 0.0f || behind > 150.0f) off++; // up to half a second at 300 units/s
        }
    }
    CHECK(missing == 0 && off == 0);
    const CoopEnemy* e = seen(&g_world[1], 119);
    CHECK(e && e->pos[1] == 19000.0f && e->anim == 5 && e->anim_ms == 6 && e->loco == 8 && e->style == 1);
    CHECK(e && e->anim_loops == 1 && e->target == 2 && e->yaw >= 6 && e->yaw <= 7);
    e = seen(&g_world[1], 103);
    CHECK(e && e->vel[1] == COOP_SPEED_LIMIT);

    // A late joiner sees them; one that the host's game reports badly costs only itself.
    CHECK(start(3) == 0);
    h->horde[5].pos[2] = 1.0e9f;
    run_ms(6000);
    for (int c = 1; c <= 3; c++) CHECK(g_world[c].seen_count == 19 && !seen(&g_world[c], 105));

    // Another level: the client is not told anything, and nothing carries over.
    g_game[1].level = 77;
    int calls = g_world[1].seen_calls;
    run_ms(500);
    CHECK(g_world[1].seen_calls == calls);
    g_game[0].level = 77;
    h->horde_count = 1;
    run_ms(1500);
    CHECK(g_world[1].seen_calls > calls && g_world[1].seen_count == 1);

    h->horde_count = 0; // the last one is gone
    run_ms(1000);
    CHECK(g_world[1].seen_count == 0);

    // A silent host: its enemies are unknown, not gone.
    g_frozen[0] = 1;
    run_ms(COOP_INTERP_SILENCE_MS + 200);
    calls = g_world[1].seen_calls;
    run_ms(500);
    CHECK(g_world[1].seen_calls == calls);
    g_frozen[0] = 0;
    run_ms(1000);
    CHECK(g_world[1].seen_calls > calls);
    CHECK(g_world[0].seen_calls == 0);

    // Its goodbye ends it at once.
    g_drop = 0;
    const CoopGameCalls h_calls = g_game[0].calls;
    coop_game_stop(&g_game[0]);
    run_ms(150);
    calls = g_world[1].seen_calls;
    run_ms(300);
    CHECK(g_world[1].seen_calls == calls);

    CHECK(g_game[1].enemies.active == 0); // nor does one of its lists that comes late

    // Started again at once: its lists count from 1 again, but the client need not wait
    // for the 2 s of silence (150 + 300 + 1400 ms here).
    CoopGameCalls c = h_calls;
    h->horde_count = 2;
    CHECK(coop_game_start(&g_game[0], &c, 1, LOOPBACK_IP, g_host_addr.port, "") == 0);
    g_game[0].level = 77;
    run_ms(1400); // the client asks every second
    CHECK(g_world[1].seen_calls > calls && g_world[1].seen_count == 2);
    end();
}

static void test_revive_only_yourself(void)
{
    begin(2, 0, 0, 0);
    int me = g_game[1].relay.slot, other = g_game[2].relay.slot;
    CHECK(act(1, COOP_EVENT_REVIVE, (unsigned)other, 0xF1, 0.0f));
    CHECK(act(1, COOP_EVENT_REVIVE, 0, 0xF1, 0.0f));
    run_ms(300);
    CHECK(g_world[0].applied == 0 && g_world[2].applied == 0);
    CHECK(act(1, COOP_EVENT_REVIVE, (unsigned)me, 0xF1, 0.0f));
    CHECK(act(0, COOP_EVENT_REVIVE, 0, 0xF2, 0.0f));
    run_ms(300);
    CHECK(g_world[0].applied == 1 && g_world[1].applied == 1 && g_world[2].applied == 2);
    end();
}

// One checkpoint is current: a newcomer is not taken through the earlier ones, and a client
// cannot take anybody back. The host can.
static void test_checkpoints(void)
{
    begin(2, 0, 0, 0);
    for (unsigned int i = 1; i <= 10; i++) CHECK(act(0, COOP_EVENT_CHECKPOINT, i, 0, 0.0f));
    run_ms(300);
    CHECK(act(1, COOP_EVENT_CHECKPOINT, 4, 0, 0.0f));                     // it loaded an old save
    CHECK(act(1, COOP_EVENT_CHECKPOINT, 12, COOP_CHECKPOINT_BACK, 0.0f)); // not from a client
    run_ms(300);
    CHECK(g_world[0].checkpoint == 10 && g_world[2].checkpoint == 10);
    CHECK(start(3) == 0);
    run_ms(500);
    CHECK(g_world[3].checkpoint == 10 && g_world[3].checkpoints == 1);
    coop_game_stop(&g_game[3]);

    // The host goes back to 4 and announces its state, just as client 1 reaches 11.
    CHECK(act(1, COOP_EVENT_CHECKPOINT, 11, 0, 0.0f));
    CHECK(act(0, COOP_EVENT_CHECKPOINT, 4, COOP_CHECKPOINT_BACK, 0.0f));
    CHECK(act(0, COOP_EVENT_STORY, 3, 1, 0.0f));
    run_ms(500);
    for (int i = 0; i <= 2; i++) CHECK(g_world[i].checkpoint == 4 && g_world[i].flag[3] == 1);
    CHECK(start(3) == 0);
    run_ms(500);
    CHECK(g_world[3].checkpoint == 4 && g_world[3].checkpoints == 1 && g_world[3].went_back);

    CHECK(act(2, COOP_EVENT_CHECKPOINT, 5, 0, 0.0f)); // and from there on together
    run_ms(500);
    for (int i = 0; i <= 3; i++) CHECK(g_world[i].checkpoint == 5);

    // The host knew about 5, so its own next one does not come back to it.
    int before = g_world[0].applied;
    CHECK(act(0, COOP_EVENT_CHECKPOINT, 6, 0, 0.0f));
    run_ms(500);
    CHECK(g_world[0].applied == before && g_world[3].checkpoint == 6);
    end();
}

// The host sits in the main menu: the others go on, and it catches up when its level is there.
static void test_host_not_ready(void)
{
    begin(3, 20, 10, 60);
    g_world[0].busy = 1;
    CHECK(act(1, COOP_EVENT_DOOR, 1, 0, 0.25f));
    CHECK(act(1, COOP_EVENT_REVIVE, (unsigned)g_game[1].relay.slot, 0xF1, 0.0f));
    run_ms(2000);
    CHECK(g_world[0].applied == 0 && g_world[2].applied == 2 && g_world[3].applied == 2);
    for (int i = 0; i < 400; i++) { act_random(1 + (int)rnd(3)); run_ms(20); } // more than the log keeps
    CHECK(act(1, COOP_EVENT_DOOR, 2, 0, 0.5f));
    run_ms(3000);
    CHECK(g_world[0].applied == 0);
    CHECK(act(0, COOP_EVENT_DOOR, 2, 0, 0.75f)); // it speaks last, so this one counts
    g_world[0].busy = 0;
    run_ms(4000);
    CHECK(g_world[0].applied > 0 && g_world[0].door[2].value == 0.75f);
    for (int i = 1; i <= CLIENTS; i++) CHECK(same_world(&g_world[0], &g_world[i]));

    // What it was not ready for is old news by then, not something happening now.
    int live = g_world[0].live, applied = g_world[0].applied;
    g_world[0].busy = 1;
    CHECK(act(1, COOP_EVENT_DOOR, 3, 0, 0.125f));
    run_ms(1000);
    CHECK(act(0, COOP_EVENT_DOOR, 4, 0, 0.375f)); // its own is not among it
    run_ms(500);
    g_world[0].busy = 0;
    run_ms(1000);
    CHECK(g_world[0].applied == applied + 1 && g_world[0].live == live);
    end();
}

// A player who is back, or a new one in the same slot, changes something while the old
// state is still on its way.
static void test_change_right_after_joining(void)
{
    int differ = 0;
    for (int round = 0; round < 60; round++) {
        begin(2, 0, 0, 0);
        g_delay = 60;
        for (unsigned int d = 1; d <= DOORS; d++) CHECK(act(1, COOP_EVENT_DOOR, d, 0, 0.25f));
        run_ms(300);
        coop_game_stop(&g_game[1]);
        run_ms(200);
        CHECK(start(1) == 0);
        for (int t = 0; t < 3000 && g_game[1].relay.slot < 0; t += 10) run_ms(10);
        run_ms(10 * (int)rnd(12));
        for (int k = 0; k < 3; k++) { act(1, COOP_EVENT_DOOR, 1 + rnd(DOORS), 0, 0.5f + 0.1f * (float)k); run_ms(10 * (int)rnd(4)); }
        run_ms(1500);
        differ += !same_world(&g_world[0], &g_world[1]) || !same_world(&g_world[0], &g_world[2]);
        end();
    }
    CHECK(differ == 0);
}

// More different things than the table holds: the rest is counted, not written behind it.
static void test_full_table(void)
{
    static struct { CoopFeed feed; unsigned int behind[64]; } t;
    int damaged = 0;
    memset(&t, 0, sizeof(t));
    coop_feed_init(&t.feed);
    for (unsigned int i = 1; i <= COOP_FEED_TABLE + 50; i++) {
        CoopWorldEvent ev = { i, 0.5f, COOP_EVENT_DOOR, 0, 0 };
        coop_feed_add(&t.feed, &ev, 1, 0);
    }
    for (int i = 0; i < 64; i++) damaged += t.behind[i] != 0;
    CHECK(damaged == 0 && t.feed.table_count == COOP_FEED_TABLE && t.feed.table_full == 50);
    CHECK(t.feed.head == COOP_FEED_TABLE + 50); // those connected still get them
}

static void wait_joined(int who)
{
    for (int t = 0; t < 20000 && g_game[who].relay.slot < 0; t += 10) run_ms(10);
    CHECK(g_game[who].relay.slot > 0);
}

// A full session. Two players leave while things are still on their way to them, and come back in
// each other's slot: everything must reach exactly the right one, once.
static void test_full_house(void)
{
    for (int round = 0; round < 3; round++) {
        begin(FULL, 20, 10, 80);
        int seen_slots = 0;
        for (int i = 1; i <= FULL; i++) seen_slots |= 1 << g_game[i].relay.slot;
        CHECK(seen_slots == 0xFE);

        for (int i = 0; i < 100; i++) { act_random((int)rnd(FULL + 1)); run_ms(20); }
        int slot3 = g_game[3].relay.slot, slot5 = g_game[5].relay.slot;
        CHECK(hit(0, slot3, 300) && hit(0, slot5, 500) && hit(0, COOP_SLOT_ALL, 1));
        CHECK(act(3, COOP_EVENT_REVIVE, (unsigned)slot3, 0xF1, 0.0f));
        coop_game_stop(&g_game[3]);
        coop_game_stop(&g_game[5]);
        for (int i = 0; i < 100; i++) { act_random(i & 1 ? 0 : 7); run_ms(20); }
        run_ms(COOP_RELAY_TIMEOUT_MS); // a lost goodbye
        CHECK(coop_relay_player_count(&g_game[0].relay) == FULL - 2);
        CHECK(!hit(0, slot3, 301) && !hit(0, slot5, 501));

        int first = slot3 < slot5 ? 5 : 3; // the lower slot is given out first
        CHECK(start(first) == 0);
        wait_joined(first);
        CHECK(start(8 - first) == 0);
        wait_joined(8 - first);
        CHECK(g_game[3].relay.slot == slot5 && g_game[5].relay.slot == slot3);
        run_ms(6000);

        int revives[FULL + 1];
        for (int i = 0; i <= FULL; i++) revives[i] = g_world[i].revives[slot3];
        CHECK(hit(0, slot3, 302) && hit(0, slot5, 502));
        CHECK(act(3, COOP_EVENT_REVIVE, (unsigned)slot3, 0xF1, 0.0f)); // no longer its own slot
        CHECK(act(5, COOP_EVENT_REVIVE, (unsigned)slot3, 0xF1, 0.0f));
        for (int i = 0; i < 100; i++) { act_random((int)rnd(FULL + 1)); run_ms(20); }
        run_ms(8000);
        CHECK(g_world[5].hit_count == 1 && g_world[5].hits[0] == 302);
        CHECK(g_world[3].hit_count == 1 && g_world[3].hits[0] == 502);
        for (int i = 0; i <= FULL; i++) {
            CHECK(same_world(&g_world[0], &g_world[i]));
            CHECK(g_world[i].revives[slot3] == revives[i] + (i != 5));
            if (i && i != 3 && i != 5) CHECK(g_world[i].hit_count == 1 && g_world[i].hits[0] == 1);
        }
        end();
    }
}

static void test_door_id(void)
{
    unsigned char guid[16];
    memset(guid, 0, sizeof(guid));
    CHECK(coop_door_id(guid) == 0);
    guid[15] = 1;
    unsigned int a = coop_door_id(guid);
    guid[15] = 2;
    CHECK(a != 0 && coop_door_id(guid) != 0 && a != coop_door_id(guid));
    CHECK(coop_hash("a", 1) == 0xE40C292Cu); // published FNV-1a value
}

void test_entry(void)
{
    g_clock = 0xFFFFF000u; // wraps during the first test
    g_rng = 12345;
    CHECK(coop_net_init() == 0);
    RUN(test_clean_network);
    RUN(test_once_in_order);
    RUN(test_everyone_agrees);
    RUN(test_late_join);
    RUN(test_vanish_mid_send);
    RUN(test_busy_game);
    RUN(test_host_restart);
    RUN(test_messages_once_in_order);
    RUN(test_messages_are_moments);
    RUN(test_enemies);
    RUN(test_revive_only_yourself);
    RUN(test_checkpoints);
    RUN(test_host_not_ready);
    RUN(test_change_right_after_joining);
    RUN(test_full_table);
    RUN(test_full_house);
    RUN(test_door_id);
    coop_net_shutdown();
    finish("coop_events_test");
}
