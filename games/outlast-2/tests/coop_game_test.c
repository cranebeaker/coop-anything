// Two real co-op sessions over UDP loopback, each driving a fake game (no Outlast 2 needed).
// Freestanding (no CRT), like the proxy DLL. Build + run: games/outlast-2/tests/run.bat

#include "test_util.h"
#include "coop_game.h"

#define LOOPBACK_IP 0x0100007Fu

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
    f->hero.level = 1;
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
    return coop_game_start(&g_client, &c, 0, LOOPBACK_IP, port, "");
}

static unsigned short start_pair(void)
{
    CoopGameCalls h = fake_calls(&g_host_fake, 100.0f);
    unsigned short port = 0;
    CHECK(coop_game_start(&g_host, &h, 1, LOOPBACK_IP, 0, "") == 0);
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
    coop_game_stop(&g_client); // says goodbye
    CHECK(g_client_fake.removes == 1);
    run_ms(20, 0);
    CHECK(g_host_fake.live == 0 && g_host_fake.removes == 1);
    CHECK(g_host.left[1]);
    CHECK(coop_relay_player_count(&g_host.relay) == 0);

    CHECK(start_client(port) == 0);
    run_ms(500, 1);
    CHECK(g_host_fake.live == 1 && g_host_fake.spawns == 2 && !g_host.left[1]);

    // A crash or a hang (level load) says nothing: silence removes the puppet.
    run_ms(COOP_INTERP_SILENCE_MS - 500, 0);
    CHECK(g_host_fake.live == 1);
    run_ms(1000, 0);
    CHECK(g_host_fake.live == 0 && g_host_fake.removes == 2 && !g_host.left[1]);
    run_ms(COOP_RELAY_TIMEOUT_MS, 0);
    CHECK(coop_relay_player_count(&g_host.relay) == 0);
    run_ms(2500, 1); // it was a hang: the same session carries on
    CHECK(g_host_fake.live == 1 && g_client_fake.live == 1);
    stop_pair();
}

static void test_host_gone(void)
{
    start_pair();
    coop_game_stop(&g_host); // says goodbye
    run_ms(20, 1);
    CHECK(g_client_fake.live == 0 && g_client_fake.removes == 1);
    CHECK(g_client.relay.slot == -1);
    stop_pair();

    start_pair();
    for (int t = 0; t < COOP_RELAY_TIMEOUT_MS + 1500; t += 10) { // hangs instead
        g_clock += 10;
        coop_game_tick(&g_client);
        if (t == COOP_INTERP_SILENCE_MS + 500) CHECK(g_client_fake.live == 0 && g_client.relay.slot == 1);
    }
    CHECK(g_client.relay.slot == -1);
    stop_pair();
}

static void test_levels(void)
{
    start_pair();
    g_client_fake.hero.level = 7; // the client moves on to another level
    run_ms(300, 1);
    CHECK(g_host_fake.live == 0 && g_client_fake.live == 0);
    int spawns = g_host_fake.spawns;
    run_ms(500, 1);
    CHECK(g_host_fake.spawns == spawns);
    g_host_fake.hero.level = 7;   // and the host follows
    run_ms(300, 1);
    CHECK(g_host_fake.live == 1 && g_client_fake.live == 1);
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

    // The game destroyed the puppet: its handle is dropped at once (stop_pair checks for dead
    // handles), and a new one comes after the same wait.
    int removes = g_host_fake.removes, spawns = g_host_fake.spawns;
    g_host_fake.destroyed = 1;
    run_ms(COOP_GAME_SPAWN_RETRY_MS - 100, 1);
    CHECK(g_host_fake.live == 0 && g_host_fake.spawns == spawns);
    run_ms(300, 1);
    CHECK(g_host_fake.live == 1 && g_host_fake.spawns == spawns + 1 && g_host_fake.removes == removes);

    // Faster than the protocol allows: slowed down, not lost.
    g_client_fake.hero.vel[2] = -9000.0f;
    run_ms(COOP_INTERP_SILENCE_MS + 500, 1);
    CHECK(g_host_fake.live == 1 && g_host_fake.drawn.vel[2] == -5000.0f);
    stop_pair();
}

// ================= a client's own slot =================

static void from_host(void* pkt, int len, unsigned char type)
{
    CoopPacketHeader* hdr = (CoopPacketHeader*)pkt;
    CoopNetAddress to = { LOOPBACK_IP, 0 };
    hdr->magic = COOP_MAGIC;
    hdr->version = COOP_PROTO_VERSION;
    hdr->type = type;
    hdr->seq = 1;
    CHECK(coop_net_local_port(g_client.relay.sock, &to.port) == 0);
    CHECK(coop_net_send(g_host.relay.sock, pkt, len, &to) == len);
}

static void test_never_shows_itself(void)
{
    CoopPlayerState st;
    CoopJoinAck ack;
    start_pair();
    memset(&st, 0, sizeof(st));
    st.slot = 1; // the client's own
    st.level = 1;
    from_host(&st, (int)sizeof(st), COOP_PKT_PLAYER_STATE);
    run_ms(200, 1);
    CHECK(g_client_fake.spawns == 1 && g_client_fake.last_slot == 0);

    // It sees player 2, then the host tells it that it is player 2 itself (new address).
    st.slot = 2;
    from_host(&st, (int)sizeof(st), COOP_PKT_PLAYER_STATE);
    run_ms(50, 1);
    CHECK(g_client.puppets[2] != NULL);
    memset(&ack, 0, sizeof(ack));
    ack.join_seq = g_client.relay.acked_join_seq + 1;
    ack.stream = g_client.relay.peers[COOP_HOST_SLOT].stream;
    ack.slot = 2;
    from_host(&ack, (int)sizeof(ack), COOP_PKT_JOIN_ACK);
    run_ms(20, 1);
    CHECK(g_client.relay.slot == 2 && g_client.puppets[2] == NULL);
    coop_game_stop(&g_client);
    coop_game_stop(&g_host);
}

// ================= password =================

static int text_is(const char* a, const char* b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int start_with_passwords(const char* host, const char* client)
{
    CoopGameCalls h = fake_calls(&g_host_fake, 0.0f), c = fake_calls(&g_client_fake, 0.0f);
    unsigned short port = 0;
    CHECK(coop_game_start(&g_host, &h, 1, LOOPBACK_IP, 0, host) == 0);
    CHECK(coop_net_local_port(g_host.relay.sock, &port) == 0);
    CHECK(coop_game_start(&g_client, &c, 0, LOOPBACK_IP, port, client) == 0);
    run_ms(2500, 1);
    return coop_relay_player_count(&g_host.relay);
}

static void test_password(void)
{
    static const unsigned char want_key[COOP_KEY_SIZE] = { 0xC2, 0xEF, 0x6D, 0xE8, 0x29, 0x52, 0xD4, 0xB6, 0x26, 0xC1, 0x35, 0x6D, 0x6D, 0xE8, 0x2F, 0xE9, 0x31, 0x44, 0x65, 0xEA, 0xA4, 0x31, 0x7B, 0xEE, 0xC4, 0xD9, 0xDE, 0xA8, 0x47, 0x87, 0x7B, 0x0D };
    static const unsigned char want_mac[COOP_PROOF_SIZE] = { 0x00, 0x31, 0xBB, 0x3E, 0xCB, 0x61, 0x5D, 0xD3, 0x86, 0x2A, 0xB1, 0x15, 0x15, 0x1F, 0xCC, 0x09 };
    static const struct { const char* host; const char* client; int in; } cases[] = {
        { "correct horse", "correct horse", 1 }, { "correct horse", "correct horsf", 0 },
        { "correct horse", "", 0 }, { "", "anything", 1 }, { "", "", 1 },
    };
    unsigned char key[COOP_KEY_SIZE], mac[COOP_PROOF_SIZE];
    int wrong = 0;
    // Against Python's hashlib.pbkdf2_hmac and hmac.
    CHECK(coop_auth_key("correct horse", key) == 0 && coop_auth_mac(key, "abc", 3, mac) == 0);
    for (int i = 0; i < COOP_KEY_SIZE; i++) wrong += key[i] != want_key[i];
    for (int i = 0; i < COOP_PROOF_SIZE; i++) wrong += mac[i] != want_mac[i];
    CHECK(wrong == 0);

    for (int i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
        CHECK(start_with_passwords(cases[i].host, cases[i].client) == cases[i].in);
        CHECK(g_client_fake.live == cases[i].in && g_host_fake.live == cases[i].in);
        CHECK(text_is(g_client_fake.last_log, "[COOP ERROR] wrong password") == !cases[i].in);
        stop_pair();
    }
}

static void test_make_password(void)
{
    static const char allowed[] = "abcdefghjkmnpqrstuvwxyz23456789"; // 31
    static int seen[128];
    char p[COOP_PASSWORD_MAX + 2];
    int other = 0;
    p[9] = 'x';
    CHECK(coop_auth_make_password(p, 8) == 0 && p[8] == '\0' && p[9] == 'x');
    CHECK(coop_auth_make_password(p, 0) == -1 && p[0] == '\0');
    CHECK(coop_auth_make_password(p, COOP_PASSWORD_MAX + 1) == -1 && p[0] == '\0');

    for (int i = 0; i < 5000; i++) {
        CHECK(coop_auth_make_password(p, COOP_PASSWORD_MAX) == 0 && p[COOP_PASSWORD_MAX] == '\0');
        for (int k = 0; k < COOP_PASSWORD_MAX; k++) seen[p[k] & 127]++;
    }
    // 10161 of each on average, give or take 100. Without the unbiased draw the first ones get 11074.
    for (int i = 0; allowed[i]; i++) {
        CHECK(seen[allowed[i]] > 9561 && seen[allowed[i]] < 10761);
        seen[allowed[i]] = 0;
    }
    for (int i = 0; i < 128; i++) other += seen[i];
    CHECK(other == 0);
}

// Someone on the network records everything a client sends, and tries to use it.
static void test_password_on_the_wire(void)
{
    const char* password = "correct horse";
    unsigned char buf[COOP_PACKET_MAX];
    CoopNetAddress from, client = { 0, 0 }, host = { LOOPBACK_IP, 0 }, middle = { LOOPBACK_IP, 0 };
    CoopJoin good;
    int n, leaks = 0;
    CoopGameCalls h = fake_calls(&g_host_fake, 0.0f), c = fake_calls(&g_client_fake, 0.0f);
    CHECK(coop_game_start(&g_host, &h, 1, LOOPBACK_IP, 0, password) == 0);
    CHECK(coop_net_local_port(g_host.relay.sock, &host.port) == 0);
    unsigned long long near_sock = coop_net_open(LOOPBACK_IP, 0), far_sock = coop_net_open(LOOPBACK_IP, 0);
    CHECK(coop_net_local_port(near_sock, &middle.port) == 0);
    CHECK(coop_game_start(&g_client, &c, 0, LOOPBACK_IP, middle.port, password) == 0);
    memset(&good, 0, sizeof(good));
    for (int t = 0; t < 300; t++) {
        run_ms(10, 1);
        while ((n = coop_net_recv(near_sock, buf, sizeof(buf), &client)) > 0) {
            for (int i = 0; i + 4 <= n; i++)
                leaks += buf[i] == 'c' && buf[i + 1] == 'o' && buf[i + 2] == 'r' && buf[i + 3] == 'r';
            if (((CoopPacketHeader*)buf)->type == COOP_PKT_JOIN) good = *(CoopJoin*)buf;
            coop_net_send(far_sock, buf, n, &host);
        }
        while ((n = coop_net_recv(far_sock, buf, sizeof(buf), &from)) > 0) coop_net_send(near_sock, buf, n, &client);
    }
    CHECK(leaks == 0);
    CHECK(coop_relay_player_count(&g_host.relay) == 1);

    unsigned long long thief = coop_net_open(LOOPBACK_IP, 0);
    coop_net_send(thief, &good, (int)sizeof(good), &host); // the same JOIN from another address
    run_ms(50, 0);
    CHECK(coop_relay_player_count(&g_host.relay) == 1);
    CHECK(coop_net_recv(thief, buf, sizeof(buf), &from) == (int)sizeof(CoopJoinAck));
    CHECK(((CoopJoinAck*)buf)->slot == COOP_SLOT_NONE && ((CoopJoinAck*)buf)->answer == COOP_JOIN_PROVE);
    coop_net_send(far_sock, &good, (int)sizeof(good), &host); // from the right address it is fine
    run_ms(50, 0);
    CHECK(coop_relay_player_count(&g_host.relay) == 1);

    // One wrong byte anywhere in the proof is a wrong password.
    while (coop_net_recv(far_sock, buf, sizeof(buf), &from) != COOP_NET_EMPTY) {}
    for (int i = 0; i < COOP_PROOF_SIZE; i++) {
        CoopJoin bad = good;
        bad.proof[i] ^= 1;
        coop_net_send(far_sock, &bad, (int)sizeof(bad), &host);
        run_ms(50, 0);
        int answer = -1;
        while ((n = coop_net_recv(far_sock, buf, sizeof(buf), &from)) != COOP_NET_EMPTY)
            if (n == (int)sizeof(CoopJoinAck) && ((CoopJoinAck*)buf)->hdr.type == COOP_PKT_JOIN_ACK) answer = ((CoopJoinAck*)buf)->answer;
        CHECK(answer == COOP_JOIN_WRONG_PASSWORD);
    }

    // In a later session on the same ports it is worthless.
    coop_game_stop(&g_host);
    CHECK(coop_game_start(&g_host, &h, 1, LOOPBACK_IP, host.port, password) == 0);
    coop_net_send(far_sock, &good, (int)sizeof(good), &host);
    run_ms(50, 0);
    CHECK(coop_relay_player_count(&g_host.relay) == 0);
    coop_net_close(thief);
    coop_net_close(near_sock);
    coop_net_close(far_sock);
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
    CHECK(g_client.level == 8);   // still in the level: its enemies go on
    g_client_fake.hero.flags = 0;
    run_ms(500, 1);
    CHECK(g_client_fake.live == 1 && g_host_fake.live == 1);

    g_host_fake.hero.level = g_client_fake.hero.level = 0; // unknown never matches
    run_ms(500, 1);
    CHECK(g_host_fake.live == 0 && g_client_fake.live == 0);
    stop_pair();
}

// ================= another version =================

static void test_other_version(void)
{
    CoopGameCalls h = fake_calls(&g_host_fake, 0.0f), c = fake_calls(&g_client_fake, 0.0f);
    unsigned char buf[COOP_PACKET_MAX];
    CoopPacketHeader old = { COOP_MAGIC, COOP_PROTO_VERSION - 1, COOP_PKT_JOIN, 1 };
    CoopNetAddress host = { LOOPBACK_IP, 0 }, from;
    int n = 0;

    CHECK(coop_net_init() == 0); // our own socket outlives the host
    // An older client: the host says so once, and answers.
    CHECK(coop_game_start(&g_host, &h, 1, LOOPBACK_IP, 0, "") == 0);
    CHECK(coop_net_local_port(g_host.relay.sock, &host.port) == 0);
    unsigned long long sock = coop_net_open(LOOPBACK_IP, 0);
    coop_net_send(sock, &old, (int)sizeof(old), &host);
    run_ms(50, 0);
    CHECK(text_is(g_host_fake.last_log, "[COOP ERROR] a player with another version of the mod tried to join"));
    CHECK(coop_net_recv(sock, buf, sizeof(buf), &from) == (int)sizeof(CoopPacketHeader));
    CHECK(((CoopPacketHeader*)buf)->type == COOP_PKT_JOIN_ACK && ((CoopPacketHeader*)buf)->version == COOP_PROTO_VERSION);
    g_host_fake.last_log[0] = 0;
    coop_net_send(sock, &old, (int)sizeof(old), &host);
    run_ms(50, 0);
    CHECK(g_host_fake.last_log[0] == 0);
    CHECK(coop_relay_player_count(&g_host.relay) == 0);
    coop_game_stop(&g_host);

    // A host of another version: the client knows why it cannot join, and keeps trying.
    CHECK(coop_net_local_port(sock, &host.port) == 0);
    CHECK(coop_game_start(&g_client, &c, 0, LOOPBACK_IP, host.port, "") == 0);
    old.type = COOP_PKT_JOIN_ACK;
    for (int t = 0; t < 1500; t += 10) {
        g_clock += 10;
        coop_game_tick(&g_client);
        while (coop_net_recv(sock, buf, sizeof(buf), &from) > 0) { n++; coop_net_send(sock, &old, (int)sizeof(old), &from); }
        Sleep(1);
    }
    CHECK(n > 2); // one at once, one in the first frame, then one a second
    CHECK(text_is(g_client_fake.last_log, "[COOP ERROR] the host has another version of the mod"));
    coop_net_close(sock);
    coop_game_stop(&g_client);
    coop_net_shutdown();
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

    SetEnvironmentVariableA("COOP_PASSWORD", "0123456789012345678901234567890123456789012345678901234567890123"); // 64
    CHECK(start_env(&g_client, &g_client_fake, "client", "127.0.0.1", "7777") == -1);
    CHECK(g_client_fake.last_log[0] == '[');

    // Find a free port, then host and join on it through the environment.
    CoopGameCalls h = fake_calls(&g_host_fake, 0.0f);
    CHECK(coop_game_start(&g_host, &h, 1, LOOPBACK_IP, 0, "") == 0);
    CHECK(coop_net_local_port(g_host.relay.sock, &port) == 0);
    coop_game_stop(&g_host);
    int n = 5, v = port;
    port_text[n] = '\0';
    do { port_text[--n] = (char)('0' + v % 10); v /= 10; } while (v);
    SetEnvironmentVariableA("COOP_PASSWORD", "p4ss");
    CHECK(start_env(&g_host, &g_host_fake, "host", "127.0.0.1", port_text + n) == 0);
    SetEnvironmentVariableA("COOP_PASSWORD", "not it");
    CHECK(start_env(&g_client, &g_client_fake, "client", "127.0.0.1", port_text + n) == 0);
    run_ms(500, 1);
    CHECK(g_host_fake.live == 0 && g_client_fake.live == 0);
    coop_game_stop(&g_client);
    SetEnvironmentVariableA("COOP_PASSWORD", "p4ss");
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
    RUN(test_levels);
    RUN(test_game_side_trouble);
    RUN(test_levels_and_death);
    RUN(test_never_shows_itself);
    RUN(test_password);
    RUN(test_make_password);
    RUN(test_password_on_the_wire);
    RUN(test_other_version);
    RUN(test_environment);
    finish("coop_game_test");
}
