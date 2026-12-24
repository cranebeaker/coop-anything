// World events through a bad network: a real host and three real clients, each client behind
// its own proxy that drops, duplicates, delays and reorders packets. No game needed.
// Freestanding (no CRT), like the proxy DLL. Build + run: games/outlast-2/tests/run.bat

#include "test_util.h"
#include "coop_game.h"

#define LOOPBACK_IP 0x0100007Fu
#define CLIENTS     3
#define DOORS       8
#define FLAGS       12
#define HIST        2048

static unsigned int g_clock, g_rng;

static unsigned int rnd(unsigned int n)
{
    g_rng = g_rng * 1664525u + 1013904223u;
    return (g_rng >> 8) % n;
}

// ================= fake game world =================

typedef struct World {
    CoopWorldEvent door[DOORS + 1]; // ids 1 to DOORS
    unsigned char  flag[FLAGS];
    unsigned int   checkpoint;
    int            busy;     // refuse events, as while loading
    int            applied, live, skipped_checkpoint;
    unsigned int   hist[HIST]; // ids of story events, in the order they arrived
    int            hist_count;
} World;

static World    g_world[CLIENTS + 1]; // [0] = host
static CoopGame g_game[CLIENTS + 1];

static void set_world(World* w, const CoopWorldEvent* ev)
{
    if (ev->kind == COOP_EVENT_DOOR && ev->id <= DOORS) w->door[ev->id] = *ev;
    if (ev->kind == COOP_EVENT_STORY && ev->id < FLAGS) w->flag[ev->id] = ev->flags;
    if (ev->kind == COOP_EVENT_CHECKPOINT) w->checkpoint = ev->id;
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
    if (!catch_up) {
        w->live++;
        if (ev->kind == COOP_EVENT_CHECKPOINT && ev->id > w->checkpoint + 1) w->skipped_checkpoint++;
    }
    if (ev->kind == COOP_EVENT_STORY && w->hist_count < HIST) w->hist[w->hist_count++] = ev->id | ev->flags << 8;
    set_world(w, ev);
    return 1;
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

// ================= bad network =================

typedef struct Held { int used, len, to_host; unsigned int due; unsigned char data[COOP_PACKET_MAX]; } Held;
typedef struct Proxy {
    unsigned long long near_sock, far_sock; // near = the client talks to it
    CoopNetAddress client;
    Held held[1024];
} Proxy;

static Proxy g_proxy[CLIENTS + 1];
static CoopNetAddress g_host_addr;
static unsigned int g_drop, g_dup, g_delay; // percent, percent, up to ms
static unsigned int g_dropped, g_doubled, g_overflow;

static void hold(Proxy* p, const void* data, int len, int to_host)
{
    if (rnd(100) < g_drop) { g_dropped++; return; }
    int copies = rnd(100) < g_dup ? 2 : 1;
    g_doubled += copies - 1;
    for (int i = 0; i < 1024 && copies; i++) {
        Held* h = &p->held[i];
        if (h->used) continue;
        h->used = 1;
        h->len = len;
        h->to_host = to_host;
        h->due = g_clock + (g_delay ? rnd(g_delay) : 0);
        memcpy(h->data, data, (size_t)len);
        copies--;
    }
    g_overflow += copies;
}

static void run_proxy(Proxy* p)
{
    unsigned char buf[COOP_PACKET_MAX];
    CoopNetAddress from;
    int n;
    while ((n = coop_net_recv(p->near_sock, buf, sizeof(buf), &from)) != COOP_NET_EMPTY)
        if (n > 0) { p->client = from; hold(p, buf, n, 1); }
    while ((n = coop_net_recv(p->far_sock, buf, sizeof(buf), &from)) != COOP_NET_EMPTY)
        if (n > 0) hold(p, buf, n, 0);
    for (int i = 0; i < 1024; i++) {
        Held* h = &p->held[i];
        if (!h->used || (int)(g_clock - h->due) < 0) continue;
        if (h->to_host) coop_net_send(p->far_sock, h->data, h->len, &g_host_addr);
        else            coop_net_send(p->near_sock, h->data, h->len, &p->client);
        h->used = 0;
    }
}

static int g_frozen[CLIENTS + 1];

static void run_ms(int ms)
{
    for (int t = 0; t < ms; t += 10) {
        g_clock += 10;
        for (int i = 0; i <= CLIENTS; i++) {
            if (!g_frozen[i]) coop_game_tick(&g_game[i]);
            if (i) run_proxy(&g_proxy[i]);
        }
        if (t % 1000 == 990) Sleep(1);
    }
}

static int start(int who)
{
    CoopGameCalls c = { &g_world[who], fake_now, fake_log, fake_read, fake_spawn, fake_move, fake_remove, fake_apply };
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
    CHECK(start(0) == 0);
    g_host_addr.ip = LOOPBACK_IP;
    CHECK(coop_net_local_port(g_game[0].relay.sock, &g_host_addr.port) == 0);
    for (int i = 1; i <= CLIENTS; i++) {
        memset(&g_proxy[i], 0, sizeof(Proxy));
        g_proxy[i].near_sock = coop_net_open(LOOPBACK_IP, 0);
        g_proxy[i].far_sock = coop_net_open(LOOPBACK_IP, 0);
        g_game[i].relay.started = 0;
        if (i <= clients) CHECK(start(i) == 0);
    }
    run_ms(drop ? 6000 : 300);
    for (int i = 1; i <= clients; i++) CHECK(g_game[i].relay.slot > 0);
}

static void end(void)
{
    for (int i = CLIENTS; i >= 0; i--) coop_game_stop(&g_game[i]);
    for (int i = 1; i <= CLIENTS; i++) {
        coop_net_close(g_proxy[i].near_sock);
        coop_net_close(g_proxy[i].far_sock);
    }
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
static void test_host_restart(void)
{
    begin(2, 0, 0, 0);
    for (int i = 0; i < 50; i++) act(0, COOP_EVENT_STORY, (unsigned)i % FLAGS, 1, 0.0f);
    run_ms(500);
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
    end();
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
    RUN(test_door_id);
    coop_net_shutdown();
    finish("coop_events_test");
}
