// Two real co-op sessions over UDP loopback, each driving a fake game (no Outlast 2 needed).
// Freestanding (no CRT), like the proxy DLL. Build + run: games/outlast-2/tests/run.bat

#include "test_util.h"
#include "coop_game.h"

#define LOOPBACK_IP 0x0100007Fu
__declspec(dllimport) BOOL WINAPI SetEnvironmentVariableA(LPCSTR name, LPCSTR value);

// ================= fake game =================

typedef struct Fake {
    int             has_hero, spawn_works, destroyed; // destroyed: the game removed the puppet itself
    CoopPlayerState hero;
    int             reads, spawns, removes, live, last_slot, bad_handle;
    CoopPlayerState drawn;
    char            last_log[80];
} Fake;

static unsigned int g_clock;

static unsigned int fake_now(void* user) { return g_clock; }

static void fake_log(void* user, const char* line)
{
    Fake* f = (Fake*)user;
    int i = 0;
    for (; line[i] && i < (int)sizeof(f->last_log) - 1; i++) f->last_log[i] = line[i];
    f->last_log[i] = '\0';
}

static int fake_read(void* user, CoopPlayerState* out)
{
    Fake* f = (Fake*)user;
    if (!f->has_hero) return 0;
    f->reads++;
    *out = f->hero;
    return 1;
}

static void* fake_spawn(void* user, int slot, const CoopPlayerState* at)
{
    Fake* f = (Fake*)user;
    f->spawns++;
    if (!f->spawn_works) return NULL;
    f->live++;
    f->last_slot = slot;
    f->drawn = *at;
    return &f->drawn;
}

static int fake_move(void* user, void* puppet, const CoopPlayerState* to)
{
    Fake* f = (Fake*)user;
    if (puppet != &f->drawn || !f->live) f->bad_handle++;
    if (f->destroyed) { f->destroyed = 0; f->live--; return 0; }
    f->drawn = *to;
    return 1;
}

static void fake_remove(void* user, void* puppet)
{
    Fake* f = (Fake*)user;
    if (puppet != &f->drawn || !f->live) f->bad_handle++;
    f->removes++;
    f->live--;
}

static CoopGameCalls fake_calls(Fake* f, float x)
{
    CoopGameCalls c = { f, fake_now, fake_log, fake_read, fake_spawn, fake_move, fake_remove };
    memset(f, 0, sizeof(*f));
    f->has_hero = f->spawn_works = 1;
    f->hero.pos[0] = x;
    f->hero.level = 7;
    return c;
}

// ================= two sessions =================

static CoopGame g_host, g_client;
static Fake g_host_fake, g_client_fake;

static void run_ms(int ms, int client_runs)
{
    for (int t = 0; t < ms; t += 10) {
        g_clock += 10;
        if (client_runs) coop_game_tick(&g_client);
        coop_game_tick(&g_host);
        if (t % 50 == 0) Sleep(1);
    }
}

static int start_client(unsigned short port)
{
    CoopGameCalls c = fake_calls(&g_client_fake, 500.0f);
    return coop_game_start(&g_client, &c, 0, LOOPBACK_IP, port);
}

static unsigned short start_pair(void)
{
    CoopGameCalls h = fake_calls(&g_host_fake, 100.0f);
    unsigned short port = 0;
    CHECK(coop_game_start(&g_host, &h, 1, LOOPBACK_IP, 0) == 0);
    CHECK(coop_net_local_port(g_host.relay.sock, &port) == 0);
    CHECK(start_client(port) == 0);
    run_ms(500, 1);
    return port;
}

static void stop_pair(void)
{
    coop_game_stop(&g_client);
    coop_game_stop(&g_host);
    CHECK(g_host_fake.live == 0 && g_client_fake.live == 0);
    CHECK(g_host_fake.bad_handle == 0 && g_client_fake.bad_handle == 0);
}

static int near(float a, float b) { return a - b < 1.0f && b - a < 1.0f; }

static void test_each_sees_the_other(void)
{
    start_pair();
    CHECK(g_host_fake.spawns == 1 && g_host_fake.live == 1 && g_host_fake.last_slot == 1);
    CHECK(g_client_fake.spawns == 1 && g_client_fake.live == 1 && g_client_fake.last_slot == 0);
    CHECK(near(g_host_fake.drawn.pos[0], 500.0f));
    CHECK(near(g_client_fake.drawn.pos[0], 100.0f));

    // One second at the protocol's rate.
    int before = g_client_fake.reads;
    run_ms(1000, 1);
    CHECK(g_client_fake.reads - before >= COOP_TICK_RATE - 1 && g_client_fake.reads - before <= COOP_TICK_RATE + 1);

    // A walk arrives smoothly: between start and end on the way, never a jump.
    float last = g_host_fake.drawn.pos[0], biggest = 0.0f;
    for (int i = 0; i < 100; i++) {
        g_client_fake.hero.pos[0] += 3.0f; // 300 units/s
        g_client_fake.hero.vel[0] = 300.0f;
        g_client_fake.hero.yaw = 90.0f;
        run_ms(10, 1);
        float step = g_host_fake.drawn.pos[0] - last;
        if (step > biggest) biggest = step;
        last = g_host_fake.drawn.pos[0];
    }
    CHECK(last > 700.0f && last < 800.0f);
    CHECK(biggest < 12.0f);
    CHECK(near(g_host_fake.drawn.yaw, 90.0f));
    CHECK(g_host_fake.spawns == 1);
    stop_pair();
}

static void test_leave_and_return(void)
{
    unsigned short port = start_pair();
    coop_game_stop(&g_client); // leaves
    CHECK(g_client_fake.removes == 1);
    run_ms(COOP_INTERP_SILENCE_MS - 500, 0);
    CHECK(g_host_fake.live == 1);
    run_ms(1000, 0);
    CHECK(g_host_fake.live == 0 && g_host_fake.removes == 1);
    run_ms(COOP_RELAY_TIMEOUT_MS, 0);
    CHECK(coop_relay_player_count(&g_host.relay) == 0);

    CHECK(start_client(port) == 0);
    run_ms(500, 1);
    CHECK(g_host_fake.live == 1 && g_host_fake.spawns == 2);

    // A hang (level load) instead of leaving: the same session carries on afterwards.
    run_ms(COOP_RELAY_TIMEOUT_MS + 1000, 0);
    CHECK(g_host_fake.live == 0);
    run_ms(2500, 1);
    CHECK(g_host_fake.live == 1 && g_client_fake.live == 1);
    stop_pair();
}

static void test_host_gone(void)
{
    start_pair();
    coop_game_stop(&g_host);
    run_ms(COOP_INTERP_SILENCE_MS + 500, 1);
    CHECK(g_client_fake.live == 0 && g_client_fake.removes == 1);
    run_ms(COOP_RELAY_TIMEOUT_MS, 1);
    CHECK(g_client.relay.slot == -1);
    stop_pair();
}

static void test_game_side_trouble(void)
{
    start_pair();
    g_client_fake.has_hero = 0; // no hero (loading): nothing is sent
    run_ms(COOP_INTERP_SILENCE_MS + 500, 1);
    CHECK(g_host_fake.live == 0);
    CHECK(coop_relay_player_count(&g_host.relay) == 1);

    // A failing spawn is retried once a second, not every frame.
    g_host_fake.spawn_works = 0;
    g_host_fake.spawns = 0;
    g_client_fake.has_hero = 1;
    run_ms(3000, 1);
    CHECK(g_host_fake.spawns >= 2 && g_host_fake.spawns <= 4);
    g_host_fake.spawn_works = 1;
    run_ms(1200, 1);
    CHECK(g_host_fake.live == 1);

    // The game destroyed the puppet: its handle is dropped at once, even while the spawn
    // fails (stop_pair checks for dead handles), and it is never removed twice.
    int removes = g_host_fake.removes, spawns = g_host_fake.spawns;
    g_host_fake.destroyed = 1;
    g_host_fake.spawn_works = 0;
    run_ms(100, 1);
    CHECK(g_host_fake.live == 0);
    g_host_fake.spawn_works = 1;
    run_ms(1000, 1);
    CHECK(g_host_fake.live == 1 && g_host_fake.spawns == spawns + 2 && g_host_fake.removes == removes);
    stop_pair();
}

static void test_levels_and_death(void)
{
    start_pair();
    g_client_fake.hero.level = 8; // another map: neither sees the other
    run_ms(500, 1);
    CHECK(g_host_fake.live == 0 && g_client_fake.live == 0);
    g_host_fake.hero.level = 8;   // the host follows
    run_ms(500, 1);
    CHECK(g_host_fake.live == 1 && g_client_fake.live == 1);

    // Dead: no puppet beside the dead player; the others keep the puppet and see the flag.
    g_client_fake.hero.flags = COOP_FLAG_DEAD;
    run_ms(500, 1);
    CHECK(g_client_fake.live == 0 && g_host_fake.live == 1);
    CHECK(g_host_fake.drawn.flags & COOP_FLAG_DEAD);
    g_client_fake.hero.flags = 0;
    run_ms(500, 1);
    CHECK(g_client_fake.live == 1 && g_host_fake.live == 1);

    g_host_fake.hero.level = g_client_fake.hero.level = 0; // unknown never matches
    run_ms(500, 1);
    CHECK(g_host_fake.live == 0 && g_client_fake.live == 0);
    stop_pair();
}

// ================= environment =================

static int start_env(CoopGame* g, Fake* f, const char* role, const char* address, const char* port)
{
    CoopGameCalls c = fake_calls(f, 0.0f);
    SetEnvironmentVariableA("COOP_ROLE", role);
    SetEnvironmentVariableA("COOP_ADDRESS", address);
    SetEnvironmentVariableA("COOP_PORT", port);
    g->relay.started = 0;
    return coop_game_start_from_env(g, &c);
}

static void test_environment(void)
{
    static const char* const bad[][3] = {
        { "Host", "127.0.0.1", "7777" }, { "hos", "127.0.0.1", "7777" }, { "hostage", "127.0.0.1", "7777" },
        { "hosting-it", "127.0.0.1", "7777" }, { "x", "127.0.0.1", "7777" },
        { "client", "0.0.0.0", "7777" }, { "client", "127.0.0", "7777" }, { "client", "127.0.0.1.", "7777" },
        { "client", "127.0.0.256", "7777" }, { "client", "localhost", "7777" }, { "client", NULL, "7777" },
        { "client", "127.0.0.1", "0" }, { "client", "127.0.0.1", "65536" }, { "client", "127.0.0.1", "77x" },
        { "client", "127.0.0.1", NULL }, { "client", "127.0.0.1", "99999999999" },
    };
    char port_text[6];
    unsigned short port = 0;

    CHECK(start_env(&g_client, &g_client_fake, NULL, "127.0.0.1", "7777") == -1);
    CHECK(g_client_fake.last_log[0] == '\0'); // off is not an error
    coop_game_tick(&g_client);                // and ticking is harmless
    for (int i = 0; i < (int)(sizeof(bad) / sizeof(bad[0])); i++) {
        CHECK(start_env(&g_client, &g_client_fake, bad[i][0], bad[i][1], bad[i][2]) == -1);
        CHECK(g_client_fake.last_log[0] == '[');
    }

    // Find a free port, then host and join on it through the environment.
    CoopGameCalls h = fake_calls(&g_host_fake, 0.0f);
    CHECK(coop_game_start(&g_host, &h, 1, LOOPBACK_IP, 0) == 0);
    CHECK(coop_net_local_port(g_host.relay.sock, &port) == 0);
    coop_game_stop(&g_host);
    int n = 5, v = port;
    port_text[n] = '\0';
    do { port_text[--n] = (char)('0' + v % 10); v /= 10; } while (v);
    CHECK(start_env(&g_host, &g_host_fake, "host", "127.0.0.1", port_text + n) == 0);
    CHECK(start_env(&g_client, &g_client_fake, "client", "127.0.0.1", port_text + n) == 0);
    run_ms(500, 1);
    CHECK(g_host_fake.live == 1 && g_client_fake.live == 1);
    stop_pair();
}

void test_entry(void)
{
    g_clock = 0xFFFFFE00u; // the millisecond clock wraps during the first test
    RUN(test_each_sees_the_other);
    RUN(test_leave_and_return);
    RUN(test_host_gone);
    RUN(test_game_side_trouble);
    RUN(test_levels_and_death);
    RUN(test_environment);
    finish("coop_game_test");
}
