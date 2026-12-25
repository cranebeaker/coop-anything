// Offline tests for the remote-puppet interpolation layer (no game needed).
// Covers: basic lerp + playback delay, stale/reordered/duplicate rejection,
// loss gaps, extrapolation limits, teleport snapping, shortest-arc angles,
// and a scripted lossy/reordered fake network run.
//
// Freestanding (no CRT): built with /NODEFAULTLIB like the proxy DLL.
// Build + run: games/outlast-2/tests/run.bat

#include "test_util.h"
#include "coop_protocol.h"
#include "coop_interp.h"


static float abs_f(float v)
{
    return v < 0.0f ? -v : v;
}

static int near_f(float a, float b, float eps)
{
    return abs_f(a - b) <= eps;
}

// Builds a state for `slot`/`seq` with position x and optional velocity/flags.
static CoopPlayerState make_state(unsigned char slot, unsigned int seq, float x,
                                  float vx, unsigned char flags, float yaw, float pitch)
{
    CoopPlayerState st;
    memset(&st, 0, sizeof(st));
    st.hdr.magic = COOP_MAGIC;
    st.hdr.version = COOP_PROTO_VERSION;
    st.hdr.type = COOP_PKT_PLAYER_STATE;
    st.hdr.seq = seq;
    st.slot = slot;
    st.flags = flags;
    st.stamina = 50;
    st.pos[0] = x;
    st.pos[1] = 0.0f;
    st.pos[2] = 0.0f;
    st.vel[0] = vx;
    st.vel[1] = 0.0f;
    st.vel[2] = 0.0f;
    st.yaw = yaw;
    st.pitch = pitch;
    return st;
}

// ================= 1. basic lerp + playback delay =================

static void test_lerp_and_delay(void)
{
    static CoopInterp it;
    coop_interp_init(&it, COOP_INTERP_DELAY_MS);

    CoopPlayerState a = make_state(0, 1, 0.0f, 0.0f, COOP_FLAG_CROUCH, 0.0f, 0.0f);
    CoopPlayerState b = make_state(0, 2, 100.0f, 0.0f, COOP_FLAG_SPRINT, 0.0f, 0.0f);
    CHECK(coop_interp_push(&it, &a, 0) == 1);
    CHECK(coop_interp_push(&it, &b, 100) == 1);

    CoopPlayerState out;

    // now=50 -> playback time 0 (delay 100): hold the oldest snapshot.
    CHECK(coop_interp_sample(&it, 0, 50, &out) == 1);
    CHECK(near_f(out.pos[0], 0.0f, 0.001f));

    // now=150 -> playback 50: halfway between the two snapshots.
    CHECK(coop_interp_sample(&it, 0, 150, &out) == 1);
    CHECK(near_f(out.pos[0], 50.0f, 0.01f));

    // Discrete state comes from the older snapshot (no mid-blend flicker).
    CHECK(out.flags == COOP_FLAG_CROUCH);
    CHECK(out.stamina == 50);

    // Unknown slot has no output.
    CHECK(coop_interp_sample(&it, 5, 150, &out) == 0);
}

// ================= 2. stale / reordered / duplicate =================

static void test_reorder_reject(void)
{
    static CoopInterp it;
    coop_interp_init(&it, 0);

    CoopPlayerState s1 = make_state(0, 1, 10.0f, 0.0f, 0, 0.0f, 0.0f);
    CoopPlayerState s3 = make_state(0, 3, 30.0f, 0.0f, 0, 0.0f, 0.0f);
    CoopPlayerState s2 = make_state(0, 2, 20.0f, 0.0f, 0, 0.0f, 0.0f);

    CHECK(coop_interp_push(&it, &s1, 0) == 1);
    CHECK(coop_interp_push(&it, &s3, 80) == 1);
    CHECK(coop_interp_push(&it, &s2, 40) == 0);  // late older packet
    CHECK(coop_interp_push(&it, &s3, 80) == 0);  // duplicate
    CHECK(it.players[0].count == 2);
    CHECK(it.players[0].last_seq == 3);

    // A late packet never rewinds the puppet.
    CoopPlayerState out;
    CHECK(coop_interp_sample(&it, 0, 80, &out) == 1);
    CHECK(out.pos[0] == 30.0f);
}

// ================= 3. loss gaps + extrapolation limit =================

static void test_gap_and_extrapolation(void)
{
    static CoopInterp it;
    coop_interp_init(&it, 0);

    // A 300 ms gap between packets 2 and 3 is filled by interpolation.
    CoopPlayerState s1 = make_state(0, 1, 0.0f, 0.0f, 0, 0.0f, 0.0f);
    CoopPlayerState s2 = make_state(0, 2, 100.0f, 0.0f, 0, 0.0f, 0.0f);
    CoopPlayerState s3 = make_state(0, 3, 400.0f, 0.0f, 0, 0.0f, 0.0f);
    CHECK(coop_interp_push(&it, &s1, 0) == 1);
    CHECK(coop_interp_push(&it, &s2, 100) == 1);
    CHECK(coop_interp_push(&it, &s3, 400) == 1);

    CoopPlayerState out;
    CHECK(coop_interp_sample(&it, 0, 250, &out) == 1);
    CHECK(near_f(out.pos[0], 250.0f, 0.01f));

    // After the newest packet: extrapolate on velocity, capped at 150 ms.
    static CoopInterp ex;
    coop_interp_init(&ex, 0);
    CoopPlayerState m = make_state(0, 1, 0.0f, 10.0f, 0, 0.0f, 0.0f); // 10 units/s
    CHECK(coop_interp_push(&ex, &m, 0) == 1);

    CHECK(coop_interp_sample(&ex, 0, 100, &out) == 1);
    CHECK(out.vel[0] == 10.0f);
    CHECK(coop_interp_sample(&ex, 0, 200, &out) == 1);
    CHECK(near_f(out.pos[0], 1.5f, 0.001f)); // 10 * 0.15 s, not 10 * 0.2 s
    CHECK(out.vel[0] == 0.0f); // stands still, so it must not play a walk

    // Extrapolating never leaves the world.
    static CoopInterp edge;
    coop_interp_init(&edge, 0);
    m = make_state(0, 1, COOP_WORLD_LIMIT - 1.0f, 5000.0f, 0, 0.0f, 0.0f);
    CHECK(coop_interp_push(&edge, &m, 0) == 1);
    CHECK(coop_interp_sample(&edge, 0, 100, &out) == 1);
    CHECK(out.pos[0] == COOP_WORLD_LIMIT - 1.0f);

    CHECK(coop_interp_sample(&ex, 0, 1000, &out) == 1);
    CHECK(near_f(out.pos[0], 1.5f, 0.001f)); // holds once the cap is reached
}

// ================= 4. teleport snapping =================

static void test_teleport_snap(void)
{
    static CoopInterp it;
    coop_interp_init(&it, 0);

    CoopPlayerState a = make_state(0, 1, 0.0f, 0.0f, 0, 0.0f, 0.0f);
    CoopPlayerState b = make_state(0, 2, 5000.0f, 0.0f, 0, 0.0f, 0.0f); // > 800 units
    CHECK(coop_interp_push(&it, &a, 0) == 1);
    CHECK(coop_interp_push(&it, &b, 100) == 1);

    CoopPlayerState out;
    CHECK(coop_interp_sample(&it, 0, 50, &out) == 1);
    // Mid-blend would be 2500: the layer must snap instead of sliding.
    CHECK(near_f(out.pos[0], 5000.0f, 0.001f));
}

// ================= 5. shortest-arc angles =================

static void test_angle_wrap(void)
{
    static CoopInterp it;
    coop_interp_init(&it, 0);

    CoopPlayerState a = make_state(0, 1, 0.0f, 0.0f, 0, 350.0f, -170.0f);
    CoopPlayerState b = make_state(0, 2, 0.0f, 0.0f, 0, 10.0f, 170.0f);
    CHECK(coop_interp_push(&it, &a, 0) == 1);
    CHECK(coop_interp_push(&it, &b, 100) == 1);

    CoopPlayerState out;
    CHECK(coop_interp_sample(&it, 0, 50, &out) == 1);

    // 350 -> 10 must pass through 0, not sweep backwards through 180.
    CHECK(near_f(out.yaw, 0.0f, 0.01f) || near_f(abs_f(out.yaw), 360.0f, 0.01f));

    // -170 -> 170 must pass through +/-180.
    CHECK(near_f(abs_f(out.pitch), 180.0f, 0.01f));
}

// ================= 6. scripted lossy / reordered fake network =================

static void test_fake_network(void)
{
    static CoopInterp it;
    coop_interp_init(&it, COOP_INTERP_DELAY_MS);

    // 25 Hz sender for 2 s: 50 packets, x advances 100 units per packet.
    // Every 3rd packet is lost, every 7th duplicated, adjacent pairs are
    // swapped now and then, and arrival jitters by up to 10 ms.
    static CoopPlayerState st[64]; // too large for the stack without the CRT
    unsigned int send_ms[64];
    int n = 0;
    for (int tick = 0; tick < 50; tick++) {
        if (tick % 3 == 2) continue; // loss
        st[n] = make_state(0, (unsigned int)(tick + 1), (float)tick * 100.0f,
                           2500.0f, COOP_FLAG_SPRINT, 0.0f, 0.0f);
        send_ms[n] = (unsigned int)tick * 40; // 25 Hz stream time
        n++;
    }

    unsigned int recv_base = 0;
    for (int i = 0; i < n; i++) {
        int j = i;
        if (i + 1 < n && i % 5 == 3) j = i + 1;       // reorder pair
        else if (i > 0 && (i - 1) % 5 == 3) j = i - 1; // its partner
        if (j < 0 || j >= n) j = i;

        unsigned int jitter = (unsigned int)((j * 7) % 11); // 0..10 ms
        unsigned int recv_ms = recv_base + send_ms[j] + jitter;
        coop_interp_push(&it, &st[j], recv_ms);
    }
    // Duplicates of the last packet must be rejected.
    CHECK(coop_interp_push(&it, &st[n - 1], recv_base + 2000) == 0);

    // Sample at 25 Hz like the render loop would, after the buffer fills.
    CoopPlayerState out;
    float prev_x = -1.0f;
    int samples = 0;
    for (unsigned int now = 200; now <= 2300; now += 40) {
        if (!coop_interp_sample(&it, 0, now, &out)) continue;
        samples++;

        // Never NaN, never rewinds, never jumps absurdly far per frame.
        CHECK(out.pos[0] == out.pos[0]);
        if (prev_x >= 0.0f) {
            CHECK(out.pos[0] >= prev_x - 0.001f);
            CHECK(out.pos[0] - prev_x <= 160.0f);
        }
        prev_x = out.pos[0];
    }
    CHECK(samples > 40);
    CHECK(prev_x > 4000.0f); // tracked the sender to the end of the run

    // Buffer is bounded regardless of how many packets arrived.
    CHECK(it.players[0].count <= COOP_INTERP_BUFFER);

    // Removing a player stops its output.
    coop_interp_remove(&it, 0);
    CHECK(coop_interp_sample(&it, 0, 2300, &out) == 0);
}

// ================= 7. silence, slot reuse, clock wrap, fast senders =================

static void test_silence_and_slot_reuse(void)
{
    static CoopInterp it;
    CoopPlayerState out;
    coop_interp_init(&it, 0);
    CoopPlayerState a = make_state(3, 900, 10.0f, 0.0f, 0, 0.0f, 0.0f);
    CHECK(coop_interp_push(&it, &a, 1000) == 1);
    CHECK(coop_interp_sample(&it, 3, 1000 + COOP_INTERP_SILENCE_MS - 1, &out) == 1);
    CHECK(coop_interp_sample(&it, 3, 1000 + COOP_INTERP_SILENCE_MS, &out) == 0);

    // A new player in the slot starts at seq 1 and must not blend from the old position.
    CoopPlayerState b = make_state(3, 1, 70.0f, 0.0f, 0, 0.0f, 0.0f);
    CHECK(coop_interp_push(&it, &b, 1000 + COOP_INTERP_SILENCE_MS) == 1);
    CHECK(it.players[3].count == 1);

    CoopPlayerState bad = make_state(COOP_MAX_PLAYERS, 1, 0.0f, 0.0f, 0, 0.0f, 0.0f);
    CHECK(coop_interp_push(&it, &bad, 0) == 0);
}

// Runs a sender at gap_ms from start_ms / start_seq; every sample must follow the motion.
static void check_smooth(unsigned int start_ms, unsigned int start_seq, unsigned int gap_ms)
{
    static CoopInterp it;
    CoopPlayerState out;
    coop_interp_init(&it, COOP_INTERP_DELAY_MS);
    for (unsigned int i = 0; i < 200; i++) {
        unsigned int ms = i * gap_ms;
        CoopPlayerState s = make_state(0, start_seq + i, (float)ms, 0.0f, 0, 0.0f, 0.0f);
        CHECK(coop_interp_push(&it, &s, start_ms + ms) == 1);
        if (ms < 2 * COOP_INTERP_DELAY_MS) continue;
        CHECK(coop_interp_sample(&it, 0, start_ms + ms, &out) == 1);
        // 1 unit per ms, played 100 ms late; coalescing may shift it by under one gap.
        CHECK(near_f(out.pos[0], (float)(ms - COOP_INTERP_DELAY_MS), (float)COOP_INTERP_MIN_GAP_MS));
    }
}

static void test_clock_seq_and_rate(void)
{
    check_smooth(0, 1, 40);
    check_smooth(0xFFFFF000u, 0xFFFFFFC0u, 40); // clock and seq both wrap mid-run
    check_smooth(5000, 1, 8);                   // 125 Hz sender
}

static void test_huge_angles_terminate(void)
{
    static CoopInterp it;
    CoopPlayerState out;
    coop_interp_init(&it, 0);
    CoopPlayerState a = make_state(0, 1, 0.0f, 0.0f, 0, 999999.0f, 1.0e30f);
    CoopPlayerState b = make_state(0, 2, 0.0f, 0.0f, 0, -999999.0f, -1.0e30f);
    coop_interp_push(&it, &a, 0);
    coop_interp_push(&it, &b, 100);
    CHECK(coop_interp_sample(&it, 0, 50, &out) == 1); // must return, not spin
    CHECK(out.yaw >= -180.0f && out.yaw <= 180.0f);
}

// ================= enemies =================

static CoopEnemies g_es;
static CoopEnemy g_list[COOP_ENEMY_MAX];
static unsigned int g_level;

// One part of a list, with enemies first..first+count-1 at x.
static int push_list(unsigned int seq, int part, int parts, int first, int count, float x, unsigned int ms)
{
    CoopEnemyPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.hdr.seq = seq + part;
    pkt.level = g_level;
    pkt.part = (unsigned char)part;
    pkt.parts = (unsigned char)parts;
    pkt.count = (unsigned char)count;
    for (int i = 0; i < count; i++) {
        pkt.enemy[i].id = first + i;
        pkt.enemy[i].pos[0] = x;
        pkt.enemy[i].yaw = (unsigned short)(65536 - 100 + (int)x); // passes north
        pkt.enemy[i].anim = seq;
    }
    return coop_enemies_push(&g_es, &pkt, ms);
}

static void test_enemy_lists(void)
{
    coop_enemies_reset(&g_es);
    CHECK(coop_enemies_sample(&g_es, 0, 0, g_list) == -1);
    push_list(10, 0, 2, 1, 16, 0.0f, 1000);
    push_list(10, 1, 2, 17, 16, 0.0f, 1000);
    CHECK(coop_enemies_sample(&g_es, 0, 1000, g_list) == 32);
    CHECK(coop_enemies_sample(&g_es, 1, 1000, g_list) == -1); // other level

    // Half a list says nothing about the other half, and moves smoothly, also past north.
    push_list(20, 0, 2, 1, 16, 200.0f, 1100);
    CHECK(coop_enemies_sample(&g_es, 0, 1150, g_list) == 32);
    CHECK(near_f(g_list[0].pos[0], 100.0f, 0.1f) && g_list[0].anim == 10);
    CHECK((unsigned short)(g_list[0].yaw + 2) <= 4);

    // A complete list does: 17 to 32 are gone, and the late half of list 20 brings nothing back.
    push_list(30, 0, 1, 1, 16, 200.0f, 1200);
    CHECK(coop_enemies_sample(&g_es, 0, 1200, g_list) == 16);
    CHECK(push_list(20, 1, 2, 17, 16, 0.0f, 1210) == 0);
    CHECK(coop_enemies_sample(&g_es, 0, 1210, g_list) == 16);

    // All of them replaced at once: the new ones fit as soon as the old are known to be gone.
    push_list(40, 1, 2, 117, 16, 0.0f, 1300);
    push_list(40, 0, 2, 101, 16, 0.0f, 1300);
    push_list(50, 0, 2, 101, 16, 0.0f, 1400);
    push_list(50, 1, 2, 117, 16, 0.0f, 1400);
    CHECK(coop_enemies_sample(&g_es, 0, 1400, g_list) == 32);
    for (int i = 0; i < 32; i++) CHECK(g_list[i].id > 100);

    // Another level: even half a list ends the old ones.
    g_level = 5;
    push_list(55, 0, 2, 101, 16, 0.0f, 1420);
    CHECK(coop_enemies_sample(&g_es, 5, 1420, g_list) == 16);
    g_level = 0;
    push_list(57, 0, 1, 101, 1, 0.0f, 1440);

    // A teleport snaps. A restarted host counts from 1 again: accepted after the silence.
    push_list(60, 0, 1, 101, 1, 5000.0f, 1500);
    CHECK(coop_enemies_sample(&g_es, 0, 1550, g_list) == 1 && g_list[0].pos[0] == 5000.0f);
    CHECK(push_list(1, 0, 1, 7, 1, 0.0f, 1600) == 0);
    CHECK(coop_enemies_sample(&g_es, 0, 1500 + COOP_INTERP_SILENCE_MS, g_list) == -1);
    CHECK(push_list(1, 0, 1, 7, 1, 0.0f, 1500 + COOP_INTERP_SILENCE_MS) == 1);
    CHECK(coop_enemies_sample(&g_es, 0, 1500 + COOP_INTERP_SILENCE_MS, g_list) == 1 && g_list[0].id == 7);
}

void test_entry(void)
{
    RUN(test_lerp_and_delay);
    RUN(test_reorder_reject);
    RUN(test_gap_and_extrapolation);
    RUN(test_teleport_snap);
    RUN(test_angle_wrap);
    RUN(test_fake_network);
    RUN(test_silence_and_slot_reuse);
    RUN(test_clock_seq_and_rate);
    RUN(test_huge_angles_terminate);
    RUN(test_enemy_lists);
    finish("outlast-2 coop interpolation tests");
}
