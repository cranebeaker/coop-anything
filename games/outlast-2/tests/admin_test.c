// The host's admin orders over the real network code: a host and two clients behind proxies that
// lose, repeat and delay. What the orders do in the game is tested there (COOP_TEST=admin).

#include "test_util.h"
#include "coop_game.h"
#include "bad_network.h"

#define PLAYERS 3
#define NO_DAMAGE    COOP_ADMIN_NO_DAMAGE
#define ENEMIES_OFF  COOP_ADMIN_ENEMIES_OFF

typedef struct Player { int got[9], other, events; CoopPlayerState drawn[COOP_MAX_PLAYERS]; } Player;

static Player   g_player[PLAYERS]; // [0] = host
static CoopGame g_game[PLAYERS];
static Proxy    g_proxy[PLAYERS];

static unsigned int fake_now(void* user) { return g_clock; }
static void fake_log(void* user, const char* line) { }
static int fake_read(void* user, CoopPlayerState* out) { out->level = 1; return 1; }
static void* fake_spawn(void* user, int slot, const CoopPlayerState* at) { return &((Player*)user)->drawn[slot]; }
static int fake_move(void* user, void* puppet, const CoopPlayerState* to) { return 1; }
static void fake_remove(void* user, void* puppet) { }
static int fake_apply(void* user, const CoopWorldEvent* ev, int catch_up) { ((Player*)user)->events++; return 1; }
static void fake_message(void* user, const CoopMessage* m)
{
    if (m->kind == COOP_MSG_ADMIN && m->type < 9) ((Player*)user)->got[m->type]++;
    else ((Player*)user)->other++;
}

static void run_ms(int ms)
{
    for (int t = 0; t < ms; t += 20) {
        g_clock += 20;
        for (int i = 0; i < PLAYERS; i++) {
            coop_game_tick(&g_game[i]); // does nothing before its start
            if (i && g_proxy[i].near_sock) run_proxy(&g_proxy[i], 0);
        }
        if (t % 1000 == 980) Sleep(1);
    }
}

static void start_player(int i)
{
    CoopGameCalls c = { &g_player[i], fake_now, fake_log, fake_read, fake_spawn, fake_move, fake_remove };
    unsigned short port = 0;
    c.apply = fake_apply;
    c.message = fake_message;
    if (i) { open_proxy(&g_proxy[i]); coop_net_local_port(g_proxy[i].near_sock, &port); }
    CHECK(coop_game_start(&g_game[i], &c, i == 0, LOOPBACK_IP, port, "") == 0);
    if (!i) CHECK(coop_net_local_port(g_game[0].relay.sock, &g_host_addr.port) == 0);
}

static void stop_player(int i)
{
    coop_game_stop(&g_game[i]);
    if (!i || !g_proxy[i].near_sock) return;
    close_proxy(&g_proxy[i]);
    memset(&g_proxy[i], 0, sizeof(g_proxy[i]));
}

static void begin(int n)
{
    memset(g_player, 0, sizeof(g_player));
    memset(g_game, 0, sizeof(g_game));
    memset(g_proxy, 0, sizeof(g_proxy));
    g_drop = 0; g_dup = 0; g_delay = 80;
    g_host_addr.ip = LOOPBACK_IP;
    for (int i = 0; i < n; i++) start_player(i);
    run_ms(2000);
    for (int i = 1; i < n; i++) CHECK(g_game[i].relay.slot > 0);
}

static void end(void) { for (int i = PLAYERS - 1; i >= 0; i--) stop_player(i); }

static int on_in(int cmd) // a bit per player
{
    int who = 0;
    for (int i = 0; i < PLAYERS; i++) who |= (coop_game_admin_is_on(&g_game[i], cmd) != 0) << i;
    return who;
}

static void test_toggles_and_late_joiners(void)
{
    begin(2);
    CHECK(on_in(NO_DAMAGE) == 0 && on_in(ENEMIES_OFF) == 0);
    CHECK(coop_game_admin(&g_game[0], NO_DAMAGE, COOP_SLOT_ALL, 1));
    CHECK(coop_game_admin(&g_game[0], ENEMIES_OFF, COOP_SLOT_ALL, 1));
    run_ms(500);
    CHECK(on_in(NO_DAMAGE) == 3 && on_in(ENEMIES_OFF) == 3);
    CHECK(coop_game_admin(&g_game[0], ENEMIES_OFF, COOP_SLOT_ALL, 0));
    run_ms(500);
    CHECK(on_in(NO_DAMAGE) == 3 && on_in(ENEMIES_OFF) == 0);
    start_player(2);
    run_ms(2000);
    CHECK(on_in(NO_DAMAGE) == 7 && on_in(ENEMIES_OFF) == 0);
    CHECK(g_player[1].events == 0 && g_player[2].events == 0); // coop_game.c keeps these to itself
    end();
}

static void test_one_effect_on_a_bad_line(void)
{
    begin(3);
    g_drop = 40; g_dup = 40; g_delay = 200;
    CHECK(coop_game_admin(&g_game[0], COOP_ADMIN_BRING, COOP_SLOT_ALL, 0));
    CHECK(coop_game_admin(&g_game[0], COOP_ADMIN_REVIVE, g_game[1].relay.slot, 0));
    for (int i = 0; i < 5; i++) CHECK(coop_game_admin(&g_game[0], COOP_ADMIN_SUPPLIES, COOP_SLOT_ALL, 0));
    for (int i = 0; i < 9; i++) CHECK(coop_game_admin(&g_game[0], NO_DAMAGE, COOP_SLOT_ALL, !(i & 1)));
    run_ms(10000);
    for (int i = 1; i < 3; i++) {
        CHECK(g_player[i].got[COOP_ADMIN_BRING] == 1);
        CHECK(g_player[i].got[COOP_ADMIN_REVIVE] == (i == 1));
        CHECK(g_player[i].got[COOP_ADMIN_SUPPLIES] == 5);
        CHECK(g_player[i].other == 0);
    }
    CHECK(on_in(NO_DAMAGE) == 7);
    CHECK(g_player[0].got[COOP_ADMIN_BRING] == 0); // the host sees to its own part itself
    g_drop = g_dup = 0;
    end();
    start_player(0); // one that comes later does not get what is over
    CHECK(coop_game_admin(&g_game[0], COOP_ADMIN_BRING, COOP_SLOT_ALL, 0));
    memset(g_player, 0, sizeof(g_player));
    start_player(1);
    run_ms(3000);
    CHECK(g_game[1].relay.slot > 0 && g_player[1].got[COOP_ADMIN_BRING] == 0);
    end();
}

static void test_a_guest_commands_nobody(void)
{
    begin(3);
    for (int cmd = 0; cmd < 10; cmd++) CHECK(!coop_game_admin(&g_game[1], cmd, COOP_SLOT_ALL, 1));
    // A changed copy sends it all the same.
    CoopWorldEvent ev = { NO_DAMAGE, 0.0f, COOP_EVENT_ADMIN, 1, 0 };
    CoopWorldEvent order = { 5, 1.0f, COOP_EVENT_CHECKPOINT, 0, 0 };
    CoopWorldEvent fair = { 5, 0.0f, COOP_EVENT_STORY, 1, 0 };
    CHECK(coop_game_send_event(&g_game[1], &ev) && coop_game_send_event(&g_game[1], &order) && coop_game_send_event(&g_game[1], &fair));
    run_ms(2000);
    CHECK(on_in(NO_DAMAGE) == 0);
    CHECK(g_player[0].events == 1 && g_player[2].events == 1); // the last one only, and the rest does not block it

    CoopEventPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.hdr.magic = COOP_MAGIC;
    pkt.hdr.version = COOP_PROTO_VERSION;
    pkt.hdr.type = COOP_PKT_MESSAGE;
    pkt.stream = g_game[1].relay.peers[COOP_HOST_SLOT].stream;
    pkt.count = 1;
    pkt.entry[0].order = 1;
    CoopMessage m = { 0, 0, COOP_ADMIN_BRING, 0, COOP_MSG_ADMIN, COOP_SLOT_ALL, 0 };
    pkt.entry[0].msg = m;
    unsigned int before = g_game[0].relay.stats.rx_invalid;
    coop_net_send(g_game[1].relay.sock, &pkt, coop_event_packet_size(1), &g_game[1].relay.host_addr);
    run_ms(1000);
    CHECK(g_game[0].relay.stats.rx_invalid == before + 1);
    CHECK(g_player[0].got[COOP_ADMIN_BRING] == 0 && g_player[2].got[COOP_ADMIN_BRING] == 0);
    end();
}

static void test_ends_with_the_session(void)
{
    begin(3);
    CHECK(coop_game_admin(&g_game[0], NO_DAMAGE, COOP_SLOT_ALL, 1));
    run_ms(500);
    CHECK(on_in(NO_DAMAGE) == 7);
    stop_player(1);
    CHECK(on_in(NO_DAMAGE) == 5);
    start_player(1);                       // back again: still on
    run_ms(2000);
    CHECK(on_in(NO_DAMAGE) == 7);
    unsigned short port = g_host_addr.port;
    coop_game_stop(&g_game[0]);
    CHECK(!coop_game_admin(&g_game[0], NO_DAMAGE, COOP_SLOT_ALL, 1));
    start_player(0);                       // a new game of the host; the others find it by themselves
    CHECK(on_in(NO_DAMAGE) == 0 || !(on_in(NO_DAMAGE) & 1));
    run_ms(15000);
    CHECK(port != 0 && g_game[1].relay.slot > 0 && g_game[2].relay.slot > 0);
    CHECK(on_in(NO_DAMAGE) == 0);
    end();
}

static void test_what_is_valid(void)
{
    begin(2);
    CHECK(!coop_game_admin(&g_game[0], 0, COOP_SLOT_ALL, 0));
    CHECK(!coop_game_admin(&g_game[0], COOP_ADMIN_CHECKPOINT, COOP_SLOT_ALL, 0)); // these three have no message
    CHECK(!coop_game_admin(&g_game[0], COOP_ADMIN_GOTO, 1, 0));
    CHECK(!coop_game_admin(&g_game[0], COOP_ADMIN_START_SCENE, COOP_SLOT_ALL, 0));
    CHECK(!coop_game_admin(&g_game[0], COOP_ADMIN_BRING, 5, 0));                  // nobody there
    CHECK(!coop_game_admin(&g_game[0], COOP_ADMIN_BRING, COOP_HOST_SLOT, 0));
    CHECK(!coop_game_admin(&g_game[0], COOP_ADMIN_BRING, 100, 0));
    end();
    for (int id = 0; id < 40; id++) for (int flags = 0; flags < 4; flags++) {
        CoopWorldEvent ev = { (unsigned int)id, 0.0f, COOP_EVENT_ADMIN, (unsigned char)flags, 0 };
        CHECK(coop_event_ok(&ev) == ((id == NO_DAMAGE || id == ENEMIES_OFF) && flags < 2));
    }
    for (int type = 0; type < 256; type++) {
        CoopMessage m = { 0, 0, (unsigned char)type, 0, COOP_MSG_ADMIN, COOP_SLOT_ALL, 0 };
        CHECK(coop_message_ok(&m) == (type == COOP_ADMIN_BRING || type == COOP_ADMIN_REVIVE || type == COOP_ADMIN_SUPPLIES));
    }
    CoopWorldEvent cp = { 5, 256.0f, COOP_EVENT_CHECKPOINT, 1, 0 };
    CHECK(!coop_event_ok(&cp));
    cp.value = -1.0f; CHECK(!coop_event_ok(&cp));
    cp.value = 255.0f; CHECK(coop_event_ok(&cp));
}

void test_entry(void)
{
    CHECK(coop_net_init() == 0);
    RUN(test_toggles_and_late_joiners);
    RUN(test_one_effect_on_a_bad_line);
    RUN(test_a_guest_commands_nobody);
    RUN(test_ends_with_the_session);
    RUN(test_what_is_valid);
    coop_net_shutdown();
    finish("admin_test");
}
