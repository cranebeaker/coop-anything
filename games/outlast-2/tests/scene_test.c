// Cutscenes together (coop_scene.c) over the real network code: 2, 3 and 8 players, the clients
// behind proxies that lose, repeat, delay and cut. ol_scene.h does the same with the real game.

#include "test_util.h"
#include "coop_game.h"
#include "bad_network.h"

#define PLAYERS COOP_MAX_PLAYERS
#define SCENES  3
#define NEAR_IT 100.0f

typedef struct Player {
    float        x;
    unsigned int level;                       // 0 = no hero
    int          dead, down, frozen, cut;     // frozen = its game stands still; cut = its line is dead
    int          holds[SCENES], starts[SCENES], plays[SCENES];
    unsigned int started_ms[SCENES];
    int          kind[SCENES];                // COOP_SCENE_MEET or COOP_SCENE_PULL
    CoopPlayerState drawn[COOP_MAX_PLAYERS];
} Player;

static const unsigned int kScene[SCENES] = { 0xA0000001u, 0x00000002u, 0xFFFFFFFFu };
static const float kPlace[SCENES] = { 1000.0f, 1000.0f, 5000.0f }; // the first two are at one trigger

static Player   g_player[PLAYERS]; // [0] = host
static CoopGame g_game[PLAYERS];
static Proxy    g_proxy[PLAYERS];
static int      g_n;

static unsigned int fake_now(void* user) { return g_clock; }
static void fake_log(void* user, const char* line) { }
static int fake_read(void* user, CoopPlayerState* out)
{
    const Player* p = (const Player*)user;
    if (!p->level) return 0;
    out->pos[0] = p->x;
    out->level = p->level;
    if (p->dead) out->flags = COOP_FLAG_DEAD;
    if (p->down) out->misc = COOP_MISC_DOWN;
    return 1;
}
static void* fake_spawn(void* user, int slot, const CoopPlayerState* at) { return &((Player*)user)->drawn[slot]; }
static int fake_move(void* user, void* puppet, const CoopPlayerState* to) { return 1; }
static void fake_remove(void* user, void* puppet) { }

static int distance_ok(const Player* p, int scene)
{
    float d = p->x - kPlace[scene];
    return d < NEAR_IT && d > -NEAR_IT;
}

static int index_of(unsigned int scene)
{
    for (int i = 0; i < SCENES; i++) if (kScene[i] == scene) return i;
    return -1;
}

// What ol_scene.h has to do every frame.
static void scene_tick(int i)
{
    Player* p = &g_player[i];
    CoopScene* s = &g_game[i].scene;
    unsigned int id;
    int at = 0, here, of;
    for (int k = 0; k < SCENES; k++) if (p->holds[k]) coop_scene_hold(s, kScene[k], p->kind[k]);
    while ((id = coop_scene_next_start(s)) != 0) {
        int k = index_of(id);
        CHECK(k >= 0);
        if (k < 0) continue;
        p->holds[k] = 0;
        p->starts[k]++;
        p->plays[k] = 1;
        p->started_ms[k] = g_clock;
    }
    while ((id = coop_scene_waiting(s, &at, &here, &of)) != 0) {
        int k = index_of(id);
        CHECK(here <= of && of <= PLAYERS);
        coop_scene_set_ready(s, id, k >= 0 && distance_ok(p, k));
    }
}

static void run_ms(int ms)
{
    for (int t = 0; t < ms; t += 20) {
        g_clock += 20;
        for (int i = 0; i < g_n; i++) {
            if (!g_player[i].frozen) { coop_game_tick(&g_game[i]); scene_tick(i); }
            if (i) run_proxy(&g_proxy[i], g_player[i].cut);
        }
        if (t % 1000 == 980) Sleep(1);
    }
}

static void start_player(int i)
{
    CoopGameCalls c = { &g_player[i], fake_now, fake_log, fake_read, fake_spawn, fake_move, fake_remove };
    unsigned short port = 0;
    if (i) { open_proxy(&g_proxy[i]); coop_net_local_port(g_proxy[i].near_sock, &port); }
    CHECK(coop_game_start(&g_game[i], &c, i == 0, LOOPBACK_IP, port, "") == 0);
    if (!i) CHECK(coop_net_local_port(g_game[0].relay.sock, &g_host_addr.port) == 0);
}

static void begin(int n)
{
    memset(g_player, 0, sizeof(g_player));
    g_n = n;
    g_drop = 0; g_dup = 10; g_delay = 80; // joining under loss is tested elsewhere
    g_host_addr.ip = LOOPBACK_IP;
    for (int i = 0; i < n; i++) {
        g_player[i].level = 1;
        start_player(i);
    }
    run_ms(2000);
    g_drop = 20;
    run_ms(1000);
    for (int i = 1; i < n; i++) CHECK(g_game[i].relay.slot > 0);
}

static void end(void)
{
    for (int i = g_n - 1; i >= 0; i--) coop_game_stop(&g_game[i]);
    for (int i = 1; i < g_n; i++) close_proxy(&g_proxy[i]);
}

static int slot_of(int i) { return i ? g_game[i].relay.slot : COOP_HOST_SLOT; }
static void come(int i, int scene) { g_player[i].x = kPlace[scene]; }
static void reach(int i, int scene) { come(i, scene); g_player[i].holds[scene] = 1; }

static int starts(int scene)
{
    int n = 0;
    for (int i = 0; i < g_n; i++) n += g_player[i].starts[scene];
    return n;
}

// All those in `who` (a bit per player) have started it `times` times, and within `spread` ms of each other.
static int together(int scene, int who, int times, int spread)
{
    unsigned int first = 0;
    int any = 0;
    for (int i = 0; i < g_n; i++) {
        if (!(who >> i & 1)) continue;
        if (g_player[i].starts[scene] != times) return 0;
        if (!any || (int)(g_player[i].started_ms[scene] - first) < 0) first = g_player[i].started_ms[scene];
        any = 1;
    }
    for (int i = 0; i < g_n; i++)
        if (who >> i & 1 && g_player[i].started_ms[scene] - first > (unsigned int)spread) return 0;
    return any;
}
#define EVERYONE ((1 << g_n) - 1)
#define SPREAD   100 // one way takes 0 to 80 ms here, a frame 20

static void finish_scene(int scene)
{
    for (int i = 0; i < g_n; i++) if (g_player[i].plays[scene]) {
        g_player[i].plays[scene] = 0;
        coop_scene_end(&g_game[i].scene, kScene[scene]);
    }
}

// "n of m are there", as player i sees it. 0 = nobody waits.
static int seen_waiting(int i, int scene, int* of)
{
    int at = 0, here;
    unsigned int id;
    while ((id = coop_scene_waiting(&g_game[i].scene, &at, &here, of)) != 0) if (id == kScene[scene]) return here;
    return 0;
}

// ================= the main rule =================

static void test_everybody_waits(void)
{
    static const int sizes[] = { 2, 3, 8 };
    for (int k = 0; k < 3; k++) for (int first = 0; first < 2; first++) { // the host is first, or last
        int of = 0, all = 0;
        begin(sizes[k]);
        reach(first, 0);
        run_ms(30000);
        for (int step = 1; step < g_n; step++) {
            CHECK(starts(0) == 0);
            for (int i = 0; i < g_n; i++) CHECK(seen_waiting(i, 0, &of) == step && of == g_n);
            come((first + step) % g_n, 0);
            run_ms(step == g_n - 1 ? 700 : 2000);
        }
        run_ms(1500);
        CHECK(together(0, EVERYONE, 1, SPREAD));
        for (int i = 0; i < g_n; i++) all |= 1 << slot_of(i);
        for (int i = 0; i < g_n; i++) {
            CHECK((int)coop_scene_players(&g_game[i].scene) == all && seen_waiting(i, 0, &of) == 0);
            CHECK(coop_scene_hold(&g_game[i].scene, kScene[0], COOP_SCENE_MEET) == COOP_SCENE_RUNNING); // walks into the trigger as well
        }
        run_ms(5000);
        finish_scene(0);
        run_ms(1500);
        for (int i = 0; i < g_n; i++) CHECK(coop_scene_players(&g_game[i].scene) == 0);

        // Someone who joins now, or leaves and comes back, is not sent it.
        coop_game_stop(&g_game[g_n - 1]);
        close_proxy(&g_proxy[g_n - 1]);
        run_ms(1000);
        start_player(g_n - 1);
        run_ms(5000);
        CHECK(together(0, EVERYONE, 1, SPREAD));
        end();
    }
}

// Many starts under loss: nobody misses one or gets one twice, and the clocks agree.
static void test_many_starts(void)
{
    begin(8);
    g_drop = 35; g_delay = 200;
    for (int round = 1; round <= 40; round++) {
        for (int i = 0; i < g_n; i++) come(i, 0);
        reach((int)rnd(8), 0);
        run_ms(4000);
        for (int i = 0; i < g_n; i++) CHECK(g_player[i].starts[0] == round);
        for (int i = 0; i < g_n; i++) { finish_scene(0); g_player[i].dead = 1; } // the next round is after a reload
        run_ms(1500);
        for (int i = 0; i < g_n; i++) g_player[i].dead = 0;
        run_ms(1500);
    }
    CHECK(g_dropped > 1000 && g_doubled > 500 && g_overflow == 0);
    end();
}

// ================= who is waited for =================

// Player 2 cannot take part, in one way or another. The rest start without it, but not at once.
static void test_absent_players(void)
{
    for (int way = 0; way < 6; way++) {
        int grace = way == 1 ? COOP_SCENE_DOWN_MS : COOP_SCENE_GRACE_MS;
        begin(3);
        Player* p = &g_player[2];
        if (way == 0) p->dead = 1;
        if (way == 1) p->down = 1;
        if (way == 2) p->level = 2; // another chapter
        if (way == 3) p->level = 0; // main menu, loading: connected but no hero
        if (way == 4) p->frozen = 1;
        if (way == 5) p->cut = 1;
        reach(0, 0);
        come(1, 0);
        run_ms(grace - 1000);
        CHECK(starts(0) == 0);
        run_ms(3000);
        CHECK(together(0, 3, 1, SPREAD) && p->starts[0] == 0);
        // Back again: the old scene is not for this player.
        p->dead = p->down = p->frozen = p->cut = 0;
        p->level = 1;
        come(2, 0);
        run_ms(8000);
        CHECK(p->starts[0] == 0);
        // It triggers the scene itself: the others have had it, so it plays at once and alone.
        finish_scene(0);
        reach(2, 0);
        run_ms(2000);
        CHECK(p->starts[0] == 1 && g_player[0].starts[0] == 1 && g_player[1].starts[0] == 1);
        end();
    }
    // Back in time: counted again, however long it takes from there.
    for (int way = 0; way < 3; way++) {
        begin(3);
        Player* p = &g_player[2];
        if (way == 0) p->dead = 1;
        if (way == 1) p->down = 1;
        if (way == 2) p->level = 0;
        reach(1, 0);
        come(0, 0);
        run_ms(8000);
        p->dead = p->down = 0;
        p->level = 1;
        run_ms(30000);
        CHECK(starts(0) == 0);
        come(2, 0);
        run_ms(1500);
        CHECK(together(0, EVERYONE, 1, SPREAD));
        end();
    }
    // Bleeds out, then respawns: that takes longer than one grace, and is waited for all the same.
    begin(3);
    g_player[2].down = 1;
    reach(0, 0);
    come(1, 0);
    run_ms(COOP_SCENE_DOWN_MS - 5000);
    g_player[2].down = 0;
    g_player[2].dead = 1;
    run_ms(8000);
    CHECK(starts(0) == 0);
    g_player[2].dead = 0;
    run_ms(20000);
    CHECK(starts(0) == 0);
    come(2, 0);
    run_ms(1500);
    CHECK(together(0, EVERYONE, 1, SPREAD));
    end();
    // Away for long already: no wait at all.
    begin(3);
    g_player[2].dead = 1;
    run_ms(COOP_SCENE_DOWN_MS);
    reach(0, 0);
    come(1, 0);
    run_ms(1500);
    CHECK(together(0, 3, 1, SPREAD));
    end();
}

static void test_leaving_and_joining(void)
{
    // Leaves while the others wait for it: they go at once.
    begin(3);
    g_drop = 0;
    reach(0, 0);
    come(1, 0);
    run_ms(3000);
    CHECK(starts(0) == 0);
    coop_game_stop(&g_game[2]);
    run_ms(1000);
    CHECK(together(0, 3, 1, SPREAD));
    end();

    // Joins while they wait: from then on they wait for it too.
    begin(3);
    g_drop = 0;
    coop_game_stop(&g_game[2]);
    close_proxy(&g_proxy[2]);
    run_ms(1000);
    reach(0, 0);
    run_ms(3000);
    start_player(2);
    run_ms(2000);
    g_drop = 20;
    come(1, 0);
    run_ms(20000);
    CHECK(starts(0) == 0);
    come(2, 0);
    run_ms(1500);
    CHECK(together(0, EVERYONE, 1, SPREAD));
    end();

    // The only one holding it leaves: nothing starts.
    begin(3);
    reach(1, 0);
    come(0, 0);
    run_ms(2000);
    coop_game_stop(&g_game[1]);
    run_ms(COOP_STATE_STALE_MS + 500); // its goodbye may be lost
    come(2, 0);
    run_ms(4000);
    int of;
    CHECK(g_player[0].starts[0] == 0 && g_player[2].starts[0] == 0 && seen_waiting(0, 0, &of) == 0);
    end();
}

static void test_level_gone(void)
{
    begin(3);
    // The one who holds it dies: the wait is over, also for the others.
    reach(1, 0);
    run_ms(2000);
    g_player[1].dead = 1;
    g_player[1].holds[0] = 0;
    run_ms(1000);
    for (int i = 0; i < 3; i++) come(i, 0);
    run_ms(1000);
    g_player[1].dead = 0;
    run_ms(3000);
    int of;
    CHECK(starts(0) == 0 && seen_waiting(0, 0, &of) == 0);
    // It reaches it once more.
    reach(1, 0);
    run_ms(1500);
    CHECK(together(0, EVERYONE, 1, SPREAD));

    // Everybody dies during it, so all are back before it: again together.
    for (int i = 0; i < 3; i++) { g_player[i].dead = 1; g_player[i].plays[0] = 0; g_player[i].x = 0; }
    run_ms(2000);
    for (int i = 0; i < 3; i++) g_player[i].dead = 0;
    run_ms(1000);
    reach(0, 0);
    run_ms(5000);
    CHECK(starts(0) == 3);
    come(1, 0);
    come(2, 0);
    run_ms(1500);
    CHECK(together(0, EVERYONE, 2, SPREAD));
    end();
}

static void test_two_scenes(void)
{
    // One trigger, two scenes: they belong together.
    begin(8);
    for (int i = 0; i < 8; i++) { reach(i, 0); g_player[i].holds[1] = 1; }
    run_ms(2000);
    CHECK(together(0, EVERYONE, 1, SPREAD) && together(1, EVERYONE, 1, SPREAD));
    for (int i = 0; i < 8; i++) CHECK(g_player[i].started_ms[0] - g_player[i].started_ms[1] + 60 <= 120);
    end();

    // Two players at different ones, neither can move: one goes on, and is then free to come to the other.
    begin(2);
    reach(0, 0);
    reach(1, 2);
    run_ms(COOP_SCENE_GRACE_MS - 1000);
    CHECK(starts(0) == 0 && starts(2) == 0);
    run_ms(3000);
    CHECK(g_player[0].starts[0] == 1 && starts(0) == 1 && starts(2) == 0);
    finish_scene(0);
    come(0, 2);
    run_ms(1500);
    CHECK(together(2, EVERYONE, 1, SPREAD));
    end();

    // More at once than there is room for: the rest play without waiting.
    CoopScene s;
    coop_scene_init(&s);
    coop_scene_tick(&s, 0, COOP_HERO_STANDING, 1, 100);
    for (unsigned int i = 1; i <= COOP_SCENES_PER_PLAYER; i++) CHECK(coop_scene_hold(&s, i, COOP_SCENE_MEET) == COOP_SCENE_WAIT);
    CHECK(coop_scene_hold(&s, 99, COOP_SCENE_MEET) == COOP_SCENE_PLAY && coop_scene_hold(&s, 0, COOP_SCENE_MEET) == COOP_SCENE_PLAY);
}

static void pull(int i, int scene) { reach(i, scene); g_player[i].kind[scene] = COOP_SCENE_PULL; }

static void test_pull(void)
{
    static const int sizes[] = { 2, 3, 8 };
    for (int k = 0; k < 3; k++) for (int by = 0; by < 3; by++) { // the host, a client, two at once
        int of;
        begin(sizes[k]);
        g_drop = 10;
        if (by != 1) pull(0, 0);
        if (by != 0) pull(1, 0);
        run_ms(200);
        CHECK(seen_waiting(0, 0, &of) == 0);
        run_ms(1800);
        CHECK(together(0, EVERYONE, 1, SPREAD));
        CHECK(g_clock - g_player[0].started_ms[0] > 800); // nobody was waited for
        run_ms(3000);
        finish_scene(0);
        run_ms(500);

        // Who joins now is not sent it, not even when somebody who died gets there again.
        int last = g_n - 1;
        coop_game_stop(&g_game[last]);
        close_proxy(&g_proxy[last]);
        run_ms(3000);
        memset(&g_player[last], 0, sizeof(g_player[last]));
        g_player[last].level = 1;
        start_player(last);
        run_ms(5000);
        CHECK(g_player[last].starts[0] == 0);
        if (g_n > 2) {
            g_player[1].dead = 1;
            run_ms(1000);
            g_player[1].dead = 0;
            run_ms(1000);
            pull(1, 0);
            run_ms(1500);
            CHECK(g_player[1].starts[0] == 2 && g_player[0].starts[0] == 1 && g_player[last].starts[0] == 0);
        }
        end();
    }

    // The dead, the ones who are down and those in another chapter are left alone.
    begin(5);
    g_drop = 0;
    g_player[2].dead = 1;
    g_player[3].down = 1;
    g_player[4].level = 2;
    run_ms(500);
    pull(1, 0);
    run_ms(1500);
    CHECK(together(0, 3, 1, SPREAD) && starts(0) == 2);
    end();

    // One player holds the same scene the normal way: it waits.
    begin(3);
    reach(0, 0);
    run_ms(1000);
    pull(1, 0);
    run_ms(4000);
    CHECK(starts(0) == 0);
    end();
}

// A second meeting point while a scene plays (after a button mash, each at its own speed).
// One who was pulled in but lacks the scene's level is brought to whoever plays it: never to another who lacks it too.
static void test_pulled_without_level(void)
{
    CoopSceneEntry out[COOP_SCENES_PER_PLAYER];
    begin(3);
    pull(2, 1);
    g_game[0].scene.wanted = g_game[1].scene.wanted = kScene[1];
    run_ms(2000);
    CHECK(starts(1) == 3);
    for (int i = 0; i < 3; i++) {
        coop_scene_fill(&g_game[i].scene, out);
        CHECK(out[0].scene == kScene[1] && out[0].state == (i == 2 ? COOP_SCENE_PLAYING : COOP_SCENE_FAR));
    }
    g_game[0].scene.wanted = 0;
    run_ms(1000);
    CHECK(starts(1) == 3);
    end();
}

static void test_meeting_inside(void)
{
    static const int sizes[] = { 2, 3, 8 };
    for (int k = 0; k < 3; k++) {
        begin(sizes[k]);
        for (int i = 0; i < g_n; i++) reach(i, 0);
        run_ms(1500);
        CHECK(together(0, EVERYONE, 1, SPREAD));
        unsigned int all = coop_scene_players(&g_game[0].scene);
        for (int i = 0; i < g_n; i++) {
            CHECK(starts(2) == 0);
            g_player[i].holds[2] = 1; // done with its buttons; stays where it is
            run_ms(3000);
        }
        CHECK(together(2, EVERYONE, 1, SPREAD) && starts(2) == g_n);
        for (int i = 0; i < g_n; i++) coop_scene_end(&g_game[i].scene, kScene[2]);
        run_ms(1000);
        for (int i = 0; i < g_n; i++) CHECK(coop_scene_players(&g_game[i].scene) == all); // still in the outer one
        finish_scene(0);
        run_ms(1000);
        for (int i = 0; i < g_n; i++) CHECK(coop_scene_players(&g_game[i].scene) == 0);
        end();
    }

    // Player 2 never was in that scene: it does not keep the others, nor is it taken along.
    begin(3);
    g_player[2].dead = 1;
    reach(0, 0);
    come(1, 0);
    run_ms(COOP_SCENE_GRACE_MS + 2000);
    g_player[2].dead = 0;
    run_ms(1000);
    CHECK(together(0, 3, 1, SPREAD));
    g_player[0].holds[2] = 1;
    run_ms(5000);
    CHECK(starts(2) == 0);
    g_player[1].holds[2] = 1;
    run_ms(1500);
    CHECK(together(2, 3, 1, SPREAD) && starts(2) == 2);
    // One dies in the middle: the other gets on.
    g_player[0].plays[2] = g_player[1].plays[2] = 0;
    for (int i = 0; i < 2; i++) coop_scene_end(&g_game[i].scene, kScene[2]);
    run_ms(500);
    g_player[1].dead = 1;
    reach(0, 1);
    run_ms(COOP_SCENE_GRACE_MS + 1500);
    CHECK(g_player[0].starts[1] == 1 && starts(1) == 1);
    end();
}

// ================= the host =================

static void test_host_trouble(void)
{
    // The host loads a level: longer than the clients keep the connection.
    begin(3);
    reach(1, 0);
    come(2, 0);
    run_ms(1000);
    g_player[0].frozen = 1;
    run_ms(8000);
    CHECK(g_game[1].relay.slot < 0 && starts(0) == 0);
    g_player[0].frozen = 0;
    run_ms(8000);
    CHECK(starts(0) == 0);
    come(0, 0);
    run_ms(1500);
    CHECK(together(0, EVERYONE, 1, SPREAD));
    end();

    // It says goodbye: whoever holds one goes on at once, and new ones are not held.
    begin(3);
    g_drop = 0;
    reach(1, 0);
    run_ms(1000);
    coop_game_stop(&g_game[0]);
    run_ms(300);
    CHECK(g_player[1].starts[0] == 1 && g_player[2].starts[0] == 0);
    CHECK(coop_scene_hold(&g_game[2].scene, kScene[0], COOP_SCENE_MEET) == COOP_SCENE_PLAY);
    end();

    // It vanishes.
    begin(3);
    reach(1, 0);
    run_ms(1000);
    g_player[0].frozen = 1;
    run_ms(COOP_RELAY_TIMEOUT_MS + COOP_SCENE_GRACE_MS + 1000);
    CHECK(g_player[1].starts[0] == 1 && g_player[2].starts[0] == 0);
    end();

    // Nobody there: no wait. Co-op stopped while one is held: it starts.
    begin(1);
    reach(0, 0);
    run_ms(60);
    CHECK(g_player[0].starts[0] == 1);
    coop_scene_hold(&g_game[0].scene, kScene[2], COOP_SCENE_MEET);
    coop_game_stop(&g_game[0]);
    CHECK(coop_scene_next_start(&g_game[0].scene) == kScene[2] && coop_scene_next_start(&g_game[0].scene) == 0);

    // Never started at all.
    static CoopScene off;
    CHECK(coop_scene_hold(&off, 5, COOP_SCENE_MEET) == COOP_SCENE_PLAY && coop_scene_next_start(&off) == 0 && coop_scene_players(&off) == 0);
}

// The host comes back from a level load, or a player reconnects: one of two is heard first.
static void test_heard_one_by_one(void)
{
    for (int way = 0; way < 2; way++) {
        static CoopScene s;
        CoopPlayerState st;
        unsigned int now = 1000;
        memset(&st, 0, sizeof(st));
        st.level = 1;
        coop_scene_init(&s);
        for (int i = 0; i < 2; i++, now += 20) {
            st.hdr.seq++;
            for (int k = 1; k <= 2; k++) coop_scene_receive(&s, k, &st, now);
            coop_scene_tick(&s, 0, COOP_HERO_STANDING, 1, now);
        }
        if (way == 0) now += COOP_SCENE_GRACE_MS + 2000; // stood still
        else { coop_scene_join(&s, 2, now); coop_scene_join(&s, 1, now); }
        st.scene[0].scene = 7;
        st.scene[0].state = COOP_SCENE_HELD;
        for (int t = 0; t < COOP_SCENE_GRACE_MS + 1000; t += 20, now += 20) {
            st.hdr.seq++;
            coop_scene_receive(&s, 1, &st, now);
            coop_scene_tick(&s, 0, COOP_HERO_STANDING, 1, now);
            coop_scene_set_ready(&s, 7, 1);
            unsigned int id = coop_scene_next_start(&s);
            if (t < COOP_SCENE_GRACE_MS - 1000) CHECK(id == 0);
            if (id) st.scene[0].state = COOP_SCENE_PLAYING;
        }
        CHECK(coop_scene_players(&s) == 3); // and it does not wait for ever
    }
}

// A scene held before there is a hero (the start of a chapter) must not wait for ever.
static void test_no_hero(void)
{
    begin(2);
    g_player[0].level = 0;
    run_ms(500);
    reach(0, 0);
    run_ms(COOP_SCENE_GRACE_MS - 2000);
    CHECK(starts(0) == 0);
    run_ms(4000);
    CHECK(g_player[0].starts[0] == 1);
    end();
}

// A checkpoint loaded from the menu, in the same chapter: a new hero with no moment in between.
static void test_checkpoint_loaded(void)
{
    begin(2);
    reach(0, 0);
    come(1, 0);
    run_ms(3000);
    CHECK(g_player[0].starts[0] == 1 && g_player[1].starts[0] == 1);
    finish_scene(0);
    run_ms(500);

    // Both load it: the scene waits for both again.
    for (int i = 0; i < 2; i++) coop_scene_forget(&g_game[i].scene);
    g_player[1].x = 0;
    reach(0, 0);
    run_ms(COOP_SCENE_GRACE_MS + 5000);
    CHECK(g_player[0].starts[0] == 1 && g_player[1].starts[0] == 1);
    come(1, 0);
    run_ms(3000);
    CHECK(g_player[0].starts[0] == 2 && g_player[1].starts[0] == 2);
    finish_scene(0);
    run_ms(500);

    // One loads it: the other had the scene and is not waited for.
    coop_scene_forget(&g_game[1].scene);
    reach(1, 0);
    run_ms(3000);
    CHECK(g_player[0].starts[0] == 2 && g_player[1].starts[0] == 3);
    end();
}

// ================= bad packets =================

static CoopScene g_s;

static void ready_client(void) // slot 2, standing, ready for scene 7, which the host holds
{
    CoopPlayerState st;
    memset(&st, 0, sizeof(st));
    st.level = 1;
    st.hdr.seq = 50;
    st.scene[0].scene = 7;
    st.scene[0].state = COOP_SCENE_HELD;
    coop_scene_init(&g_s);
    coop_scene_tick(&g_s, 2, COOP_HERO_STANDING, 1, 1000);
    coop_scene_receive(&g_s, 0, &st, 1000);
    coop_scene_tick(&g_s, 2, COOP_HERO_STANDING, 1, 1020);
}

static void test_start_message(void)
{
    CoopMessage m = { 7, 5300, 0x05, 0, COOP_MSG_SCENE_START, COOP_SLOT_ALL, 0 };
    ready_client();
    coop_scene_start(&g_s, &m, 5000, 1020);
    coop_scene_start(&g_s, &m, 5000, 1020); // twice
    coop_scene_tick(&g_s, 2, COOP_HERO_STANDING, 1, 1300);
    CHECK(coop_scene_next_start(&g_s) == 0); // 300 ms are not over
    coop_scene_tick(&g_s, 2, COOP_HERO_STANDING, 1, 1320);
    CHECK(coop_scene_next_start(&g_s) == 7 && coop_scene_next_start(&g_s) == 0);
    coop_scene_start(&g_s, &m, 5400, 1420);  // while it plays
    coop_scene_end(&g_s, 7);
    coop_scene_start(&g_s, &m, 5400, 1420);  // and after
    coop_scene_tick(&g_s, 2, COOP_HERO_STANDING, 1, 2000);
    CHECK(coop_scene_next_start(&g_s) == 0);

    // Not for this slot; no hero to start it with.
    ready_client();
    m.type = 0x03;
    coop_scene_start(&g_s, &m, 5300, 1020);
    m.type = 0xFF;
    coop_scene_tick(&g_s, 2, COOP_HERO_NONE, 1, 1040);
    coop_scene_start(&g_s, &m, 5300, 1040);
    coop_scene_tick(&g_s, 2, COOP_HERO_STANDING, 1, 3000);
    CHECK(coop_scene_next_start(&g_s) == 0);

    // Whatever the clocks say, it is never far off.
    for (int host = 0; host < 65536; host += 251) {
        ready_client();
        coop_scene_start(&g_s, &m, (unsigned int)host, 1020);
        coop_scene_tick(&g_s, 2, COOP_HERO_STANDING, 1, 1020 + COOP_SCENE_LEAD_MS);
        CHECK(coop_scene_next_start(&g_s) == 7);
    }
}

// The host does not want to wait any longer: near or not, everybody standing in the chapter gets it, once.
static void test_host_starts_at_once(void)
{
    for (int first = 0; first < 2; first++) {
        begin(4);
        CHECK(!coop_scene_to_start(&g_game[0].scene));
        coop_scene_start_now(&g_game[0].scene); // nobody waits: nothing, also not later
        g_player[3].level = 2;                  // in another chapter
        run_ms(1000);
        reach(first, 0);
        run_ms(5000);
        CHECK(starts(0) == 0 && coop_scene_to_start(&g_game[0].scene) == kScene[0] && !coop_scene_to_start(&g_game[1].scene));
        coop_scene_start_now(&g_game[1].scene); // a client cannot
        run_ms(1000);
        CHECK(starts(0) == 0);
        coop_scene_start_now(&g_game[0].scene);
        coop_scene_start_now(&g_game[0].scene);
        run_ms(1500);
        CHECK(together(0, 7, 1, SPREAD) && starts(0) == 3);
        CHECK(!coop_scene_to_start(&g_game[0].scene));
        coop_scene_start_now(&g_game[0].scene);
        run_ms(3000);
        CHECK(starts(0) == 3);
        end();
    }
    // Two wait at different places: the host's own comes first, then the other one.
    begin(3);
    reach(1, 2);
    reach(0, 0);
    run_ms(2000);
    CHECK(coop_scene_to_start(&g_game[0].scene) == kScene[0]);
    coop_scene_start_now(&g_game[0].scene);
    run_ms(1500);
    CHECK(g_player[0].starts[0] == 1 && g_player[2].starts[0] == 1 && starts(2) == 0);
    g_player[1].cut = 1; // the host hears a moment later that it is over there as well
    finish_scene(0);
    run_ms(600);
    g_player[1].cut = 0;
    run_ms(2000);
    CHECK(starts(2) == 0);
    CHECK(coop_scene_to_start(&g_game[0].scene) == kScene[2]);
    coop_scene_start_now(&g_game[0].scene);
    run_ms(1500);
    CHECK(together(2, EVERYONE, 1, SPREAD));
    end();
}

static void test_bad_packets(void)
{
    // A client cannot order a start, and a state with nonsense in it is thrown away.
    begin(3);
    g_drop = g_dup = 0;
    reach(1, 0);
    run_ms(1000);
    CoopEventPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.hdr.magic = COOP_MAGIC;
    pkt.hdr.version = COOP_PROTO_VERSION;
    pkt.hdr.type = COOP_PKT_MESSAGE;
    pkt.stream = g_game[1].relay.peers[COOP_HOST_SLOT].stream;
    pkt.count = 1;
    pkt.entry[0].order = 1;
    CoopMessage m = { kScene[0], 0, 0xFF, 0, COOP_MSG_SCENE_START, COOP_SLOT_ALL, 0 };
    pkt.entry[0].msg = m;
    unsigned int before = g_game[0].relay.stats.rx_invalid;
    coop_net_send(g_game[1].relay.sock, &pkt, coop_event_packet_size(1), &g_game[1].relay.host_addr);
    CoopPlayerState st;
    memset(&st, 0, sizeof(st));
    st.hdr = pkt.hdr;
    st.hdr.type = COOP_PKT_PLAYER_STATE;
    st.hdr.seq = 1000000;
    st.level = 1;
    st.scene[3].scene = kScene[0];
    st.scene[3].state = 200;
    coop_net_send(g_game[1].relay.sock, &st, (int)sizeof(st), &g_game[1].relay.host_addr);
    run_ms(1000);
    CHECK(g_game[0].relay.stats.rx_invalid == before + 2 && starts(0) == 0);
    end();

    // Anything that passes the checks: no harm, and the logic still works for the others.
    coop_scene_init(&g_s);
    for (int i = 0; i < 200000; i++) {
        unsigned int now = 1000 + (unsigned int)i * 20;
        memset(&st, 0, sizeof(st));
        st.flags = (unsigned char)rnd(256);
        st.misc = (unsigned char)rnd(256);
        st.level = rnd(3);
        st.hdr.seq = rnd(4) ? (unsigned int)i : rnd(0xFFFFFF);
        for (int k = 0; k < COOP_SCENES_PER_PLAYER; k++) if (rnd(3)) {
            st.scene[k].scene = rnd(2) ? 1 + rnd(6) : 1 + rnd(0xFFFFFF);
            st.scene[k].state = (unsigned char)(1 + rnd(COOP_SCENE_PULLS));
        }
        coop_scene_receive(&g_s, (int)rnd(12) - 2, &st, now);
        m.id = 1 + rnd(6);
        m.type = (unsigned char)rnd(256);
        m.amount = (short)rnd(65536);
        int slot = i / 5000 % 2 ? 3 : 0;
        if (slot && !rnd(20)) coop_scene_start(&g_s, &m, rnd(65536), now);
        if (!rnd(10)) coop_scene_hold(&g_s, 1 + rnd(6), (int)rnd(2));
        if (!rnd(10)) coop_scene_end(&g_s, 1 + rnd(6));
        coop_scene_tick(&g_s, slot, (int)rnd(20) ? COOP_HERO_STANDING : COOP_HERO_NONE, 1, now);
        CHECK(g_s.waits >= 0 && g_s.waits <= COOP_SCENE_WAITS);
        coop_scene_fill(&g_s, st.scene);
        for (int k = 0; k < COOP_SCENES_PER_PLAYER; k++) CHECK(!st.scene[k].scene == !st.scene[k].state && st.scene[k].state <= COOP_SCENE_PULLS);
        while (coop_scene_outgoing(&g_s, &m)) CHECK(coop_message_ok(&m) && slot == 0);
        coop_scene_next_start(&g_s);
    }
    // They fall silent; the player left goes on alone.
    for (int k = 0; k < SCENES; k++) coop_scene_end(&g_s, kScene[k]);
    for (unsigned int i = 1; i <= 6; i++) coop_scene_end(&g_s, i);
    CHECK(coop_scene_hold(&g_s, 77, COOP_SCENE_MEET) == COOP_SCENE_WAIT);
    for (int t = 0; t < COOP_SCENE_DOWN_MS + 5000; t += 20) coop_scene_tick(&g_s, 0, COOP_HERO_STANDING, 1, 1000 + 200000 * 20 + (unsigned int)t);
    CHECK(coop_scene_next_start(&g_s) == 77);
}

void test_entry(void)
{
    g_clock = 0xFFFFE000u; // wraps during the first test
    g_rng = 4242;
    CHECK(coop_net_init() == 0);
    RUN(test_everybody_waits);
    RUN(test_many_starts);
    RUN(test_absent_players);
    RUN(test_leaving_and_joining);
    RUN(test_level_gone);
    RUN(test_two_scenes);
    RUN(test_pull);
    RUN(test_pulled_without_level);
    RUN(test_meeting_inside);
    RUN(test_host_trouble);
    RUN(test_heard_one_by_one);
    RUN(test_no_hero);
    RUN(test_checkpoint_loaded);
    RUN(test_start_message);
    RUN(test_host_starts_at_once);
    RUN(test_bad_packets);
    coop_net_shutdown();
    finish("scene_test");
}
