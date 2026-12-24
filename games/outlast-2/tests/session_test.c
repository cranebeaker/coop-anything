// Unit tests for the co-op relay session layer (no game, no sockets).
// Covers: join/find/duplicate join, capacity, slot reuse, touch+expire,
// relay fan-out targets, and late-join snapshot.
//
// Freestanding (no CRT): built with /NODEFAULTLIB like the proxy DLL.
// Build + run: games/outlast-2/tests/run.bat

#include "test_util.h"
#include "coop_protocol.h"
#include "coop_net.h"
#include "coop_session.h"

int _fltused = 0;


static CoopNetAddress addr(unsigned int ip, unsigned short port)
{
    CoopNetAddress a;
    a.ip = ip;
    a.port = port;
    return a;
}

static void test_join_find(void)
{
    CoopSession s;
    coop_session_init(&s);
    CHECK(coop_session_count(&s) == 0);

    CoopNetAddress a = addr(0x0100007Fu, 5001);
    CoopNetAddress b = addr(0x0100007Fu, 5002);

    int slot_a = coop_session_add(&s, &a);
    int slot_b = coop_session_add(&s, &b);
    CHECK(slot_a == 1); // slot 0 is the host's own player
    CHECK(slot_b == 2);
    CHECK(coop_session_count(&s) == 2);

    // Duplicate join returns the existing slot.
    CHECK(coop_session_add(&s, &a) == slot_a);

    // Find by address.
    CHECK(coop_session_find(&s, &a) == slot_a);
    CHECK(coop_session_find(&s, &b) == slot_b);
    CoopNetAddress unknown = addr(0x0100007Fu, 5999);
    CHECK(coop_session_find(&s, &unknown) == -1);
}

static void test_capacity_and_reuse(void)
{
    CoopSession s;
    coop_session_init(&s);

    for (int i = 1; i < COOP_SESSION_MAX; i++) {
        CoopNetAddress a = addr(0x0100007Fu, (unsigned short)(6000 + i));
        CHECK(coop_session_add(&s, &a) == i);
    }
    CHECK(coop_session_count(&s) == COOP_SESSION_MAX - 1);

    CoopNetAddress overflow = addr(0x0100007Fu, 7000);
    CHECK(coop_session_add(&s, &overflow) == -1);

    // Free slot 1, then a new player reuses it without inheriting the old state.
    CoopPlayerState st;
    memset(&st, 0, sizeof(st));
    CHECK(coop_session_update_state(&s, 1, &st, 1000) == 0);
    CHECK(coop_session_remove(&s, 1) == 0);
    CHECK(coop_session_count(&s) == COOP_SESSION_MAX - 2);
    CHECK(coop_session_add(&s, &overflow) == 1);
    CHECK(s.players[1].has_state == 0);

    // The host's own slot cannot be removed.
    CHECK(coop_session_remove(&s, COOP_HOST_SLOT) == -1);

    // Removing an empty slot fails.
    CHECK(coop_session_remove(&s, COOP_SESSION_MAX) == -1);
    CHECK(coop_session_remove(&s, -1) == -1);
}

static void test_touch_expire(void)
{
    CoopSession s;
    coop_session_init(&s);
    CoopNetAddress a = addr(0x0100007Fu, 8001);
    int slot = coop_session_add(&s, &a);
    CHECK(slot >= 0);

    coop_session_touch(&s, slot, 100);
    CHECK(coop_session_expire(&s, 120, 50) == 0); // 20 ms since touch
    CHECK(coop_session_expire(&s, 160, 50) == 1); // 60 ms since touch
    CHECK(coop_session_count(&s) == 0);
    CHECK(s.players[COOP_HOST_SLOT].active); // the host never expires

    // The millisecond clock may wrap between two packets.
    slot = coop_session_add(&s, &a);
    coop_session_touch(&s, slot, 0xFFFFFFF0u);
    CHECK(coop_session_expire(&s, 0xFFFFFFF8u, 50) == 0);
    CHECK(coop_session_expire(&s, 10, 50) == 0);
    CHECK(coop_session_expire(&s, 40, 50) == 1);
}

static void test_relay_targets(void)
{
    CoopSession s;
    coop_session_init(&s);
    CoopNetAddress a = addr(0x0100007Fu, 9001);
    CoopNetAddress b = addr(0x0100007Fu, 9002);
    CoopNetAddress c = addr(0x0100007Fu, 9003);
    coop_session_add(&s, &a);
    coop_session_add(&s, &b);
    coop_session_add(&s, &c);

    CoopNetAddress out[COOP_SESSION_MAX];
    int n = coop_session_relay_targets(&s, 1, out, COOP_SESSION_MAX);
    CHECK(n == 2);
    CHECK(out[0].port == 9002);
    CHECK(out[1].port == 9003);
    for (int i = 0; i < n; i++)
        CHECK(out[i].port != 9001); // never relay back to the sender
}

static void test_snapshot(void)
{
    CoopSession s;
    coop_session_init(&s);
    CoopNetAddress a = addr(0x0100007Fu, 9101);
    CoopNetAddress b = addr(0x0100007Fu, 9102);
    CoopNetAddress c = addr(0x0100007Fu, 9103);
    coop_session_add(&s, &a);
    coop_session_add(&s, &b);
    coop_session_add(&s, &c);

    CoopPlayerState st;
    st.hdr.magic = COOP_MAGIC;
    st.hdr.version = COOP_PROTO_VERSION;
    st.hdr.type = COOP_PKT_PLAYER_STATE;

    st.hdr.seq = 11;
    CHECK(coop_session_update_state(&s, 1, &st, 1000) == 0);
    st.hdr.seq = 22;
    CHECK(coop_session_update_state(&s, 2, &st, 1000) == 0);
    // slot 3 has joined but sent no state yet

    CoopPlayerState out[COOP_SESSION_MAX];
    int n = coop_session_snapshot(&s, 1, 1000, out, COOP_SESSION_MAX);
    CHECK(n == 1); // only slot 2 has state, slot 1 excluded
    CHECK(out[0].hdr.seq == 22);

    st.hdr.seq = 33;
    CHECK(coop_session_update_state(&s, 3, &st, 1000) == 0);
    n = coop_session_snapshot(&s, 2, 1000, out, COOP_SESSION_MAX);
    CHECK(n == 2); // slots 1 (11) and 3 (33), slot 2 excluded
    CHECK(out[0].hdr.seq == 11);
    CHECK(out[1].hdr.seq == 33);

    // A reordered older state never replaces a newer one.
    st.hdr.seq = 32;
    CHECK(coop_session_update_state(&s, 3, &st, 1000) == -1);
    CHECK(s.players[3].state.hdr.seq == 33);

    // Snapshot honours the output cap.
    n = coop_session_snapshot(&s, -1, 1000, out, 1);
    CHECK(n == 1);

    // Restarted behind the same address: its low seq counts once the old state is stale.
    st.hdr.seq = 1;
    CHECK(coop_session_update_state(&s, 3, &st, 1000 + COOP_STATE_STALE_MS - 1) == -1);
    CHECK(coop_session_update_state(&s, 3, &st, 1000 + COOP_STATE_STALE_MS) == 0);
    st.hdr.seq = 2;
    CHECK(coop_session_update_state(&s, 3, &st, 1001 + COOP_STATE_STALE_MS) == 0);

    // Stale states (1 and 2, from 1000) are not shown to a joining player.
    n = coop_session_snapshot(&s, -1, 1001 + COOP_STATE_STALE_MS, out, COOP_SESSION_MAX);
    CHECK(n == 1 && out[0].hdr.seq == 2);
}

void test_entry(void)
{
    RUN(test_join_find);
    RUN(test_capacity_and_reuse);
    RUN(test_touch_expire);
    RUN(test_relay_targets);
    RUN(test_snapshot);
    finish("outlast-2 coop session tests");
}
