// The revive rules (coop_revive.c) over the real network code: a full session, the clients behind
// proxies that lose, repeat, delay and cut. ol_revive.h does the same with the real game.

#include "test_util.h"
#include "coop_game.h"
#include "coop_revive.h"
#include "bad_network.h"

#define PLAYERS COOP_MAX_PLAYERS

typedef struct Player {
    float           x;
    int             hold, frozen, cut; // frozen = its game stands still; cut = its line is dead
    int             got_up, died, dead;
    CoopPlayerState drawn[COOP_MAX_PLAYERS];
} Player;

static Player     g_player[PLAYERS]; // [0] = host
static CoopGame   g_game[PLAYERS];
static CoopRevive g_revive[PLAYERS];
static Proxy      g_proxy[PLAYERS];

static unsigned int fake_now(void* user) { return g_clock; }
static void fake_log(void* user, const char* line) { }
static int fake_read(void* user, CoopPlayerState* out)
{
    out->pos[0] = ((Player*)user)->x;
    out->level = 1;
    if (((Player*)user)->dead) out->flags = COOP_FLAG_DEAD;
    return 1;
}
static void* fake_spawn(void* user, int slot, const CoopPlayerState* at)
{
    ((Player*)user)->drawn[slot] = *at;
    return &((Player*)user)->drawn[slot];
}
static int fake_move(void* user, void* puppet, const CoopPlayerState* to) { *(CoopPlayerState*)puppet = *to; return 1; }
static void fake_remove(void* user, void* puppet) { }
static int fake_apply(void* user, const CoopWorldEvent* ev, int catch_up)
{
    CoopReviveStatus s;
    int slot = coop_revive_from_event(ev, &s);
    coop_revive_receive(&g_revive[(Player*)user - g_player], slot, &s, catch_up, g_clock);
    return 1;
}

static void tick(int i)
{
    CoopReviveInput in;
    CoopReviveStatus status;
    CoopGame* g = &g_game[i];
    coop_game_tick(g);
    memset(&in, 0, sizeof(in));
    in.hero = g_player[i].dead ? NULL : &g_player[i];
#ifdef COOP_REVIVE_GRACE_MS
    in.dead = g_player[i].dead;
#endif
    in.pos[0] = g_player[i].x;
    in.hold = g_player[i].hold;
    for (int k = 0; k < COOP_MAX_PLAYERS; k++) {
#ifdef COOP_REVIVE_GRACE_MS
        in.peer[k].left = g->left[k];
#endif
        if (!g->puppets[k]) continue;
        in.peer[k].present = 1;
        in.peer[k].pos[0] = g_player[i].drawn[k].pos[0];
    }
    int what = coop_revive_tick(&g_revive[i], i ? g->relay.slot : COOP_HOST_SLOT, &in, g_clock);
    g_player[i].got_up += what == COOP_REVIVE_GOT_UP;
    if (what == COOP_REVIVE_DIE) { g_player[i].died++; g_player[i].dead = 1; }
    if (!coop_revive_outgoing(&g_revive[i], g_clock, &status)) return;
    CoopWorldEvent ev;
    coop_revive_to_event(g_revive[i].slot, &status, &ev);
    if (coop_game_send_event(g, &ev)) coop_revive_sent(&g_revive[i], g_clock);
}

static void run_ms(int ms)
{
    for (int t = 0; t < ms; t += 20) {
        g_clock += 20;
        for (int i = 0; i < PLAYERS; i++) {
            if (!g_player[i].frozen) tick(i);
            if (i) run_proxy(&g_proxy[i], g_player[i].cut);
        }
        if (t % 1000 == 980) Sleep(1);
    }
}

static void begin(void)
{
    CoopGameCalls c = { NULL, fake_now, fake_log, fake_read, fake_spawn, fake_move, fake_remove, fake_apply };
    unsigned short port = 0;
    memset(g_player, 0, sizeof(g_player));
    g_drop = 20; g_dup = 10; g_delay = 80;
    g_host_addr.ip = LOOPBACK_IP;
    for (int i = 0; i < PLAYERS; i++) {
        c.user = &g_player[i];
        g_player[i].x = 15.0f * (float)i; // all within reach of each other
        coop_revive_init(&g_revive[i]);
        if (i) { open_proxy(&g_proxy[i]); coop_net_local_port(g_proxy[i].near_sock, &port); }
        CHECK(coop_game_start(&g_game[i], &c, i == 0, LOOPBACK_IP, port, "") == 0);
        if (!i) CHECK(coop_net_local_port(g_game[0].relay.sock, &g_host_addr.port) == 0);
    }
    run_ms(8000);
    for (int i = 0; i < PLAYERS; i++) CHECK(coop_revive_would_save(&g_revive[i]));
}

static void end(void)
{
    for (int i = PLAYERS - 1; i >= 0; i--) coop_game_stop(&g_game[i]);
    for (int i = 1; i < PLAYERS; i++) close_proxy(&g_proxy[i]);
}

static void go_down(int i) { CHECK(coop_revive_lethal(&g_revive[i], g_clock) == COOP_LETHAL_DOWN); }
static int is_down(int i) { return g_revive[i].me.state == COOP_REVIVE_DOWN; }

// Everybody is helped by the next one; client to client goes through the host.
static void test_revive_with_loss(void)
{
    begin();
    for (int down = 0; down < PLAYERS; down++) {
        int helper = (down + 1) % PLAYERS, before = g_player[down].got_up;
        go_down(down);
        run_ms(1500);
        CHECK(is_down(down));
        for (int i = 0; i < PLAYERS; i++)
            if (i != down) CHECK(coop_revive_peer_down(&g_revive[i], down ? g_game[down].relay.slot : 0));
        g_player[helper].hold = 1;
        run_ms(COOP_REVIVE_HOLD_MS - 200);
        CHECK(is_down(down)); // not early
        run_ms(4000);
        CHECK(g_player[down].got_up == before + 1 && !is_down(down));
        g_player[helper].hold = 0;
        run_ms(3000);
    }
    for (int i = 0; i < PLAYERS; i++) CHECK(g_player[i].died == 0);
    end();
}

static void test_nobody_left(void)
{
    begin();
    for (int i = 1; i < PLAYERS; i++) { go_down(i); run_ms(1500); } // one left standing is enough each time
    // Only if the messages came through does the last one know that nobody can help it.
    CHECK(coop_revive_lethal(&g_revive[0], g_clock) == COOP_LETHAL_DIE);
    g_player[0].dead = 1;
    run_ms(3000);
    for (int i = 1; i < PLAYERS; i++) CHECK(g_player[i].died == 1 && g_player[i].got_up == 0);
    end();

    // The others leave: that counts at once, unlike silence.
    begin();
    g_drop = 0;
    go_down(0);
    run_ms(500);
    for (int i = 1; i < PLAYERS; i++) {
        CHECK(g_player[0].died == 0);
        coop_game_stop(&g_game[i]);
        run_ms(500);
    }
    CHECK(g_player[0].died == 1);
    end();
}

#ifdef COOP_REVIVE_GRACE_MS
// Someone is out of sight for 2 to 4 s in the middle of a revive.
//   which 0: the helper's line, 1: that of the one who is down, 2: the host's game stands still
static void test_gaps(void)
{
    for (int which = 0; which < 3; which++) for (int gap = 2000; gap <= 4000; gap += 1000) {
        begin();
        go_down(1);
        run_ms(500);
        g_player[2].hold = 1;
        run_ms(1500);
        CHECK(is_down(1));
        int* what = which == 0 ? &g_player[2].cut : which == 1 ? &g_player[1].cut : &g_player[0].frozen;
        *what = 1;
        run_ms(gap);
        CHECK(g_player[1].died == 0);
        *what = 0;
        run_ms(8000);
        CHECK(g_player[1].died == 0 && g_player[1].got_up == 1 && !is_down(1));
        for (int i = 0; i < PLAYERS; i++) CHECK(g_player[i].died == 0);
        end();
    }
}
#endif

void test_entry(void)
{
    g_clock = 0xFFFFE000u; // wraps during the first test
    g_rng = 777;
    CHECK(coop_net_init() == 0);
    RUN(test_revive_with_loss);
    RUN(test_nobody_left);
#ifdef COOP_REVIVE_GRACE_MS
    RUN(test_gaps);
#endif
    coop_net_shutdown();
    finish("revive_net_test");
}
