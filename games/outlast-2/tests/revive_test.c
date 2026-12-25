// Offline tests for the down-and-revive rules: several copies on a fake network that can
// lose, repeat and delay messages.

#include "test_util.h"
#include "coop_revive.h"

int _fltused = 1; // the compiler wants it once floats are used

#define STEP 40                         // ms per frame
#define PIPE 256

typedef struct { int used, from, to; unsigned int due; CoopReviveStatus s; } Packet;

static CoopRevive c[3];
static CoopReviveInput in[3];
static int cut[3], got_up[3], died[3], went_down[3], n, loss, repeat, delay, silent, loading;
static unsigned int now, rng;
static Packet pipe[PIPE];
static int hero_id[3];

static unsigned int rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static void setup(int players, unsigned int start)
{
    n = players; now = start; rng = 12345; loss = repeat = delay = silent = loading = 0;
    memset(in, 0, sizeof(in)); memset(pipe, 0, sizeof(pipe));
    for (int i = 0; i < 3; i++) {
        coop_revive_init(&c[i]);
        cut[i] = got_up[i] = died[i] = went_down[i] = 0;
        in[i].hero = &hero_id[i];
        in[i].pos[0] = 100.0f * i;
    }
}

// silent = 1: a cut player says no goodbye. loading = 1: a missing hero did not die.
static void post(int from, int to, const CoopReviveStatus* s)
{
    for (int i = 0; i < PIPE; i++) if (!pipe[i].used) {
        pipe[i].used = 1; pipe[i].from = from; pipe[i].to = to; pipe[i].s = *s;
        pipe[i].due = now + (delay ? rnd() % delay : 0);
        return;
    }
    CHECK(!"pipe full");
}

static void step(void)
{
    now += STEP;
    for (int k = 0; k < PIPE; k++) if (pipe[k].used && (int)(now - pipe[k].due) >= 0) {
        CoopWorldEvent ev;
        CoopReviveStatus s;
        pipe[k].used = 0;
        coop_revive_to_event(pipe[k].from, &pipe[k].s, &ev);
        CHECK(coop_event_ok(&ev));
        int slot = coop_revive_from_event(&ev, &s);
        if (!cut[pipe[k].from] && !cut[pipe[k].to]) coop_revive_receive(&c[pipe[k].to], slot, &s, 0, now);
    }
    for (int i = 0; i < n; i++) {
        CoopReviveStatus s;
        for (int j = 0; j < n; j++) {
            in[i].peer[j].present = i != j && !cut[i] && !cut[j];
            in[i].peer[j].left = !silent && (cut[i] || cut[j]);
            for (int k = 0; k < 3; k++) in[i].peer[j].pos[k] = in[i].peer[j].present ? in[j].pos[k] : 9999.0f;
        }
        in[i].dead = !in[i].hero && !loading;
        int what = coop_revive_tick(&c[i], i, &in[i], now);
        got_up[i] += what == COOP_REVIVE_GOT_UP;
        if (what == COOP_REVIVE_DIE) { died[i]++; CHECK(coop_revive_lethal(&c[i], now) == COOP_LETHAL_DIE); in[i].hero = NULL; }
        if (!coop_revive_outgoing(&c[i], now, &s)) continue;
        coop_revive_sent(&c[i], now);
        for (int j = 0; j < n; j++) {
            if (j == i || (loss && (int)(rnd() % 100) < loss)) continue;
            post(i, j, &s);
            if (repeat) post(i, j, &s);
        }
    }
}

static void run(unsigned int ms) { for (unsigned int t = 0; t < ms; t += STEP) step(); }

static int hurt(int i)
{
    int r = coop_revive_lethal(&c[i], now);
    if (r == COOP_LETHAL_DOWN) went_down[i]++;
    if (r == COOP_LETHAL_DIE) in[i].hero = NULL;
    return r;
}

static void test_alone_dies(void)
{
    setup(1, 1000); run(1000);
    CHECK(!coop_revive_would_save(&c[0]));
    CHECK(hurt(0) == COOP_LETHAL_DIE);
    // A player who is present but never said anything cannot be counted on (older version).
    setup(2, 1000); cut[1] = 1; run(1000);
    in[0].peer[1].present = 1;
    coop_revive_tick(&c[0], 0, &in[0], now);
    CHECK(hurt(0) == COOP_LETHAL_DIE);
}

static void test_revive(void)
{
    setup(2, 1000); run(1000);
    CHECK(!coop_revive_shielded(&c[0]) && coop_revive_would_save(&c[0]));
    unsigned char seq = c[0].me.seq;
    CHECK(hurt(0) == COOP_LETHAL_DOWN);
    CHECK(c[0].me.seq == (unsigned char)(seq + 1));     // else a late message could undo it
    CHECK(coop_revive_shielded(&c[0]));
    CHECK(hurt(0) == COOP_LETHAL_KEEP);
    CHECK(coop_revive_seconds_left(&c[0], now) == 30);
    run(200);
    CHECK(coop_revive_peer_down(&c[1], 0));
    in[1].hold = 1;
    run(COOP_REVIVE_HOLD_MS - 200);
    CHECK(!got_up[0]);
    run(400);
    CHECK(got_up[0] == 1 && c[0].me.state == COOP_REVIVE_UP);
    CHECK(!coop_revive_peer_down(&c[1], 0) && c[1].me.target == COOP_SLOT_NONE);
    // no damage for 2 s, then an ordinary player again
    CHECK(coop_revive_shielded(&c[0]));
    CHECK(hurt(0) == COOP_LETHAL_KEEP);
    run(COOP_REVIVE_PROTECT_MS);
    CHECK(!coop_revive_shielded(&c[0]));
    CHECK(hurt(0) == COOP_LETHAL_DOWN);
    CHECK(c[0].me.down_no == 2);
}

static void test_the_host_orders_it(void)
{
    setup(2, 1000); run(1000);
    CHECK(!coop_revive_get_up(&c[0], now) && c[0].me.state == COOP_REVIVE_UP);
    hurt(0); run(500);
    CHECK(coop_revive_peer_down(&c[1], 0));
    CHECK(coop_revive_get_up(&c[0], now) && !coop_revive_get_up(&c[0], now));
    CHECK(coop_revive_shielded(&c[0]));
    run(500);
    CHECK(c[0].me.state == COOP_REVIVE_UP && !coop_revive_peer_down(&c[1], 0) && got_up[0] == 0 && !died[0]);
    run(COOP_REVIVE_BLEED_MS + 1000);
    CHECK(!died[0] && !coop_revive_shielded(&c[0]));
    CHECK(hurt(0) == COOP_LETHAL_DOWN);
}

static void test_letting_go_or_leaving_starts_over(void)
{
    for (int leave = 0; leave < 2; leave++) {
        setup(2, 1000); run(500); hurt(0);
        in[1].hold = 1; run(3000);
        if (leave) in[1].pos[0] = 300.0f; else in[1].hold = 0;
        run(200);
        CHECK(c[1].me.target == COOP_SLOT_NONE && !c[0].being_helped);
        in[1].pos[0] = 100.0f; in[1].hold = 1;
        run(3000);
        CHECK(!got_up[0]);
        run(1400);
        CHECK(got_up[0] == 1);
    }
}

static void test_distance(void)
{
    setup(2, 1000); in[1].pos[0] = 151.0f; run(500); hurt(0);
    in[1].hold = 1; run(6000);
    CHECK(!got_up[0]);
    in[1].pos[0] = 149.0f; run(4400);
    CHECK(got_up[0] == 1);
    // The down player checks the distance as well, and NaN is never near.
    volatile float zero = 0.0f;
    for (int k = 0; k < 2; k++) {
        setup(2, 1000); run(500); hurt(0);
        CoopReviveStatus s = { COOP_REVIVE_UP, 0, 1, 50 };
        in[0].peer[1].pos[0] = k ? zero / zero : 201.0f;
        coop_revive_receive(&c[0], 1, &s, 0, now);
        coop_revive_tick(&c[0], 0, &in[0], now);
        CHECK(!c[0].being_helped);
        in[0].peer[1].pos[0] = 199.0f;
        coop_revive_tick(&c[0], 0, &in[0], now);
        CHECK(c[0].being_helped);
    }
}

static void test_time_runs_out(void)
{
    setup(2, 1000); run(500); hurt(0);
    run(COOP_REVIVE_BLEED_MS - 400);
    CHECK(!died[0]);
    CHECK(coop_revive_seconds_left(&c[0], now) == 1);
    run(600);
    CHECK(died[0] == 1 && c[0].me.state == COOP_REVIVE_DEAD);
    CHECK(coop_revive_seconds_left(&c[0], now) == 0);
    // the respawned hero is a new one
    in[0].hero = &hero_id[2]; run(500);
    CHECK(c[0].me.state == COOP_REVIVE_UP);
    CHECK(hurt(0) == COOP_LETHAL_DOWN);
}

static void test_everyone_down_dies_at_once(void)
{
    setup(2, 1000); run(500);
    CHECK(hurt(0) == COOP_LETHAL_DOWN); run(1000);
    CHECK(hurt(1) == COOP_LETHAL_DIE);
    run(200);
    CHECK(died[0] == 1);
    // in the same frame: both go down, both find out
    setup(2, 1000); run(500);
    CHECK(hurt(0) == COOP_LETHAL_DOWN && hurt(1) == COOP_LETHAL_DOWN);
    run(200);
    CHECK(died[0] == 1 && died[1] == 1);
    // with a third player up, two may be down
    setup(3, 1000); run(500);
    hurt(0); hurt(1); run(1000);
    CHECK(!died[0] && !died[1]);
    CHECK(hurt(2) == COOP_LETHAL_DIE);
    run(200);
    CHECK(died[0] == 1 && died[1] == 1);
}

static void test_two_helpers_finish_together(void)
{
    setup(3, 1000); in[2].pos[0] = -100.0f; run(500); hurt(0);
    in[1].hold = in[2].hold = 1;
    run(6000);
    CHECK(got_up[0] == 1 && c[0].me.state == COOP_REVIVE_UP && c[0].me.down_no == 1);
    CHECK(c[1].me.target == COOP_SLOT_NONE && c[2].me.target == COOP_SLOT_NONE);
}

static void test_helper_keeps_target(void)
{
    setup(3, 1000); in[2].pos[0] = 100.0f; in[1].pos[0] = 20.0f; run(500); hurt(0); run(200);
    in[2].hold = 1; run(1000);
    CHECK(c[2].me.target == 0);
    hurt(1); run(200);                                  // nearer, but later
    CHECK(c[2].me.target == 0);
}

static void test_revived_as_time_runs_out(void)
{
    setup(2, 1000); run(500); hurt(0); run(200);
    in[1].hold = 1; run(200);
    c[0].down_ms = now - c[0].bleed_ms + COOP_REVIVE_HOLD_MS - (now - c[0].help_ms);   // same millisecond
    run(5000);
    CHECK(got_up[0] == 1 && died[0] == 0);
}

static void test_helper_disconnects_or_falls(void)
{
    setup(2, 1000); run(500); hurt(0); in[1].hold = 1; run(2000);
    cut[1] = 1; run(200);
    CHECK(died[0] == 1 && !got_up[0]);                  // nobody left
    setup(3, 1000); run(500); hurt(0); in[1].hold = 1; run(2000);
    cut[1] = 1; run(4000);
    CHECK(!died[0] && !got_up[0]);                      // the third can still come
    in[2].pos[0] = 100.0f; in[2].hold = 1; run(4400);
    CHECK(got_up[0] == 1);
    setup(3, 1000); run(500); hurt(0); in[1].hold = 1; run(2000);
    hurt(1); run(4000);
    CHECK(!got_up[0]);                                  // the helper is down too
    // the player who is down leaves: the helper lets go
    setup(2, 1000); run(500); hurt(0); in[1].hold = 1; run(1000);
    cut[0] = 1; run(200);
    CHECK(c[1].me.target == COOP_SLOT_NONE);
}

static void test_level_change_while_down(void)
{
    setup(2, 1000); run(500); hurt(0); in[1].hold = 1; run(1000);
    in[0].hero = &hero_id[2]; run(200);
    CHECK(c[0].me.state == COOP_REVIVE_UP && !died[0] && !got_up[0]);
    CHECK(!coop_revive_shielded(&c[0]));
    CHECK(c[1].me.target == COOP_SLOT_NONE);
    setup(2, 1000); run(500); hurt(0); run(500);
    in[0].hero = NULL; run(500);                        // loading, or a death that cannot be survived
    CHECK(c[0].me.state == COOP_REVIVE_DEAD);
    in[0].hero = &hero_id[0]; run(500);
    CHECK(c[0].me.state == COOP_REVIVE_UP && !died[0]);
}

static void test_late_and_repeated_messages(void)
{
    CoopReviveStatus help = { COOP_REVIVE_UP, 0, 1, 40 }, old = { COOP_REVIVE_DOWN, COOP_SLOT_NONE, 9, 39 };
    setup(2, 1000); run(500); hurt(0);
    coop_revive_receive(&c[0], 1, &help, 0, now);
    coop_revive_receive(&c[0], 1, &old, 0, now + 10);      // sent before, arrives after
    CHECK(c[0].peer[1].status.seq == 40);
    coop_revive_receive(&c[0], 1, &help, 0, now + 20);     // again
    CHECK(c[0].peer[1].status.target == 0);
    // Help for the first down does nothing for the second.
    setup(2, 1000); run(500); hurt(0); in[1].hold = 1; run(4400); in[1].hold = 0; run(3000);
    CHECK(got_up[0] == 1 && hurt(0) == COOP_LETHAL_DOWN);
    help.seq = (unsigned char)(c[0].peer[1].status.seq + 1);
    for (int i = 0; i < 150; i++) {
        now += STEP;
        coop_revive_receive(&c[0], 1, &help, 0, now);
        CHECK(coop_revive_tick(&c[0], 0, &in[0], now) == COOP_REVIVE_NOTHING);
    }
    // sequence numbers wrap
    setup(2, 1000); run(500);
    c[1].me.seq = 254; c[0].peer[1].status.seq = 254;
    for (int i = 0; i < 6; i++) { hurt(1); run(200); CHECK(coop_revive_peer_down(&c[0], 1)); in[1].hero = i & 1 ? &hero_id[1] : &hero_id[2]; run(200); CHECK(!coop_revive_peer_down(&c[0], 1)); }
    // a player who started again counts from 0
    help.seq = 0; c[0].peer[1].status.seq = 100; now += 5000;
    coop_revive_receive(&c[0], 1, &help, 0, now);
    CHECK(c[0].peer[1].status.seq == 0);
}

static void test_next_player_in_a_slot(void)
{
    static const int kLast[2] = { COOP_REVIVE_DOWN, COOP_REVIVE_DEAD };
    for (int k = 0; k < 2; k++) {
        // Player 1 leaves while down or dead. Player 2, who joins later, is told so by the host.
        setup(3, 1000); cut[2] = 1; run(500);
        CHECK(hurt(1) == COOP_LETHAL_DOWN);
        if (kLast[k] == COOP_REVIVE_DEAD) in[1].hero = NULL;
        run(200);
        CoopReviveStatus stale = c[1].me;
        CHECK(stale.state == kLast[k] && c[0].peer[1].status.state == kLast[k]);
        cut[1] = 1; run(100);
        CHECK(!c[0].peer[1].known && !coop_revive_peer_down(&c[0], 1));
        cut[2] = 0;
        coop_revive_receive(&c[2], 1, &stale, 1, now);
        run(200);
        CHECK(!c[2].peer[1].known && c[2].peer[0].known);
        // Someone else gets the slot, counting from 0. Until they speak they are neither down nor help.
        coop_revive_init(&c[1]); in[1].hero = &hero_id[1];
        for (int i = 0; i < 3; i += 2) {
            in[i].peer[1].present = 1;
            coop_revive_tick(&c[i], i, &in[i], now);
            CHECK(!coop_revive_peer_down(&c[i], 1) && !c[i].peer[1].known);
        }
        cut[1] = 0; run(3 * STEP);
        for (int i = 0; i < 3; i += 2) CHECK(c[i].peer[1].known && c[i].peer[1].status.state == COOP_REVIVE_UP);
        for (int i = 0; i < 3; i += 2) CHECK(c[1].peer[i].known);
        CHECK(hurt(1) == COOP_LETHAL_DOWN);                 // and a full member of the group
        run(200);
        CHECK(coop_revive_peer_down(&c[0], 1) && coop_revive_peer_down(&c[2], 1));
    }
    // In another level: heard, but no help.
    CoopReviveStatus up = { COOP_REVIVE_UP, COOP_SLOT_NONE, 0, 1 };
    setup(1, 1000); run(500);
    coop_revive_receive(&c[0], 1, &up, 0, now);
    CHECK(c[0].peer[1].known && hurt(0) == COOP_LETHAL_DIE);
    // One who crashed says no goodbye: forgotten after a while.
    setup(2, 1000); silent = 1; run(500); hurt(1); run(200); cut[1] = 1;
    run(COOP_REVIVE_GRACE_MS - 200);
    CHECK(coop_revive_peer_down(&c[0], 1));
    run(400);
    CHECK(!c[0].peer[1].known);
    // One side loses sight for a moment, the other notices nothing: known again within seconds.
    setup(2, 1000); run(10000);
    in[0].peer[1].present = 0; in[0].peer[1].left = 1;
    coop_revive_tick(&c[0], 0, &in[0], now);
    CHECK(!c[0].peer[1].known);
    run(3 * COOP_REVIVE_REPEAT_MS + 200);
    CHECK(c[0].peer[1].known && hurt(0) == COOP_LETHAL_DOWN);
}

static void test_friend_out_of_sight(void)
{
    // Nobody helps yet: still down after a gap, and can be revived afterwards.
    setup(2, 1000); silent = 1; run(500); hurt(0); run(1000);
    cut[1] = 1; run(COOP_REVIVE_GRACE_MS - 200);
    CHECK(c[0].me.state == COOP_REVIVE_DOWN && !died[0]);
    cut[1] = 0; in[1].hold = 1; run(4400);
    CHECK(got_up[0] == 1 && !died[0]);
    // The gap falls into a revive, at any moment of it: it never ends in a death.
    for (unsigned int into = 100; into < COOP_REVIVE_HOLD_MS; into += 300) {
        setup(2, 1000); silent = 1; run(500); hurt(0); in[1].hold = 1; run(into);
        cut[1] = 1; run(4000); cut[1] = 0; run(5000);
        CHECK(got_up[0] == 1 && !died[0]);
    }
    // the same just before the 30 s are over
    setup(2, 1000); silent = 1; run(500); hurt(0); run(COOP_REVIVE_BLEED_MS - 4600); in[1].hold = 1; run(1000);
    cut[1] = 1; run(2500); cut[1] = 0; run(2000);
    CHECK(got_up[0] == 1 && !died[0]);
    // A lethal hit during the gap, or just after it.
    setup(2, 1000); silent = 1; run(10000); cut[1] = 1; run(2000);
    CHECK(hurt(0) == COOP_LETHAL_DOWN);
    setup(2, 1000); silent = 1; run(10000); cut[1] = 1; run(4000); cut[1] = 0; run(STEP);
    CHECK(hurt(0) == COOP_LETHAL_DOWN);
    // Not back in time: over, and no earlier. Also for a hit that comes later.
    setup(2, 1000); silent = 1; run(500); hurt(0); cut[1] = 1; run(COOP_REVIVE_GRACE_MS - 100);
    CHECK(!died[0]);
    run(300);
    CHECK(died[0] == 1);
    setup(2, 1000); silent = 1; run(500); cut[1] = 1; run(COOP_REVIVE_GRACE_MS + 100);
    CHECK(hurt(0) == COOP_LETHAL_DIE);
    // A goodbye, a death or a fall ends it at once.
    setup(2, 1000); run(500); hurt(0); run(200); cut[1] = 1; run(2 * STEP);
    CHECK(died[0] == 1);
    setup(2, 1000); silent = 1; run(500); hurt(0); run(200); in[1].hero = NULL; run(3 * STEP);
    CHECK(died[0] == 1);
    setup(2, 1000); silent = 1; run(500); hurt(0); run(200); hurt(1); run(3 * STEP);
    CHECK(died[0] == 1);
    // The friend's level loads for a second: not a death. For too long: it is.
    setup(2, 1000); loading = 1; run(500); hurt(0); in[1].hold = 1; run(1000);
    in[1].hero = NULL; run(1000);
    CHECK(!died[0] && c[1].me.state == COOP_REVIVE_UP && c[1].me.target == COOP_SLOT_NONE);
    in[1].hero = &hero_id[2]; run(4400);
    CHECK(got_up[0] == 1);
    setup(2, 1000); loading = 1; run(500); hurt(0); in[1].hero = NULL; run(COOP_REVIVE_GRACE_MS + 200);
    CHECK(died[0] == 1);
}

static void test_bad_messages(void)
{
    CoopReviveStatus s = { 3, 0, 0, 100 };
    CoopWorldEvent ev;
    setup(2, 1000); run(500);
    coop_revive_receive(&c[0], 1, &s, 0, now);
    CHECK(c[0].peer[1].status.state == COOP_REVIVE_UP);
    s.state = COOP_REVIVE_DOWN;
    coop_revive_receive(&c[0], 0, &s, 0, now);             // nobody else speaks for this player
    coop_revive_receive(&c[0], -1, &s, 0, now);
    coop_revive_receive(&c[0], COOP_MAX_PLAYERS, &s, 0, now);
    CHECK(c[0].me.state == COOP_REVIVE_UP && !c[0].peer[0].known);
    CHECK(!coop_revive_peer_down(&c[0], -1) && !coop_revive_peer_down(&c[0], COOP_MAX_PLAYERS));
    s.target = COOP_SLOT_NONE; s.down_no = 200; s.seq = 255;
    coop_revive_to_event(7, &s, &ev);
    CHECK(coop_event_ok(&ev));
    CoopReviveStatus back;
    CHECK(coop_revive_from_event(&ev, &back) == 7);
    CHECK(back.state == s.state && back.target == s.target && back.down_no == 200 && back.seq == 255);
    ev.id = 8; CHECK(!coop_event_ok(&ev));
    ev.id = 0; ev.flags = 0xF3; CHECK(!coop_event_ok(&ev));
    ev.flags = 0x80; CHECK(!coop_event_ok(&ev));
    ev.flags = 0x70; CHECK(coop_event_ok(&ev));
}

static void test_clock_wrap(void)
{
    // starts so that the wrap falls into the hold, the shield, or the countdown
    for (unsigned int back = 1000; back < 9000; back += 1000) {
        setup(2, 0u - back); run(500); hurt(0); in[1].hold = 1; run(3600);
        CHECK(!got_up[0] && !died[0]);
        run(700);
        CHECK(got_up[0] == 1 && coop_revive_shielded(&c[0]));
        in[1].hold = 0;
        run(COOP_REVIVE_PROTECT_MS);
        CHECK(!coop_revive_shielded(&c[0]));
    }
    setup(2, 0u - 10000u); run(500); hurt(0); run(29000);
    CHECK(!died[0]);
    run(1200);
    CHECK(died[0] == 1);
}

static void test_told_to_die_but_alive(void)
{
    setup(2, 1000); run(500); hurt(0);
    c[0].bleed_ms = 1000;
    for (int i = 0; i < 26; i++) { now += STEP; if (coop_revive_tick(&c[0], 0, &in[0], now) == COOP_REVIVE_DIE) break; }
    CHECK(c[0].me.state == COOP_REVIVE_DEAD);           // the game's own god mode keeps the hero
    CHECK(coop_revive_lethal(&c[0], now) == COOP_LETHAL_DIE);
    run(1000);
    CHECK(c[0].me.state == COOP_REVIVE_DEAD);
    run(1200);
    CHECK(c[0].me.state == COOP_REVIVE_UP);
}

// Quiet when nothing happens; a send that failed is tried again.
static void test_traffic(void)
{
    CoopReviveStatus s;
    int sent = 0;
    setup(2, 1000); run(8000);
    for (int i = 0; i < 30000 / STEP; i++) {
        now += STEP;
        coop_revive_tick(&c[0], 0, &in[0], now);
        if (coop_revive_outgoing(&c[0], now, &s)) { sent++; coop_revive_sent(&c[0], now); }
    }
    CHECK(sent >= 9 && sent <= 10);                     // once every 3 s when nothing happens
    hurt(0);
    CHECK(coop_revive_outgoing(&c[0], now, &s) && s.state == COOP_REVIVE_DOWN);
    CHECK(coop_revive_outgoing(&c[0], now, &s));
    coop_revive_sent(&c[0], now);
    CHECK(!coop_revive_outgoing(&c[0], now, &s));
    CHECK(coop_revive_outgoing(&c[0], now + COOP_REVIVE_REPEAT_MS, &s));
    // someone new appears: they hear about it
    setup(2, 1000); cut[1] = 1; run(9000); cut[1] = 0; run(200);
    CHECK(c[1].peer[0].known);
    // not connected yet: nothing to send to
    coop_revive_init(&c[0]);
    coop_revive_tick(&c[0], -1, &in[0], now);
    CHECK(!coop_revive_outgoing(&c[0], now, &s));
}

// Random play over a bad network. Once it calms down, everybody must agree.
static void test_bad_network(void)
{
    int ups = 0, deaths = 0, downs = 0;
    for (unsigned int seed = 1; seed <= 60; seed++) {
        setup(3, seed * 977u); rng = seed * 2654435761u;
        loss = 40; repeat = 1; delay = 900; silent = seed & 1;
        run(3000);
        for (int k = 0; k < 400; k++) {
            int i = rnd() % 3;
            switch (rnd() % 8) {
            case 0: if (in[i].hero) hurt(i); break;
            case 1: in[i].hold = 0; break;
            case 2: case 3: case 4: in[i].hold = 1; break;
            case 5: in[i].pos[0] = (float)(rnd() % 300); break;
            case 6: if (!in[i].hero) in[i].hero = &hero_id[i]; break;
            case 7: if (rnd() % 6 == 0) { cut[i] = !cut[i]; } break;
            }
            run(200 + rnd() % 400);
            for (i = 0; i < 3; i++) CHECK(c[i].me.state != COOP_REVIVE_DOWN || now - c[i].down_ms <= COOP_REVIVE_BLEED_MS + STEP);
        }
        for (int i = 0; i < 3; i++) { ups += got_up[i]; deaths += died[i]; downs += went_down[i]; }
        loss = 0; delay = 0;
        for (int i = 0; i < 3; i++) { cut[i] = 0; in[i].hold = 0; }
        run(4000);
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) if (i != j) {
            CHECK(c[i].peer[j].status.state == c[j].me.state);
            CHECK(c[i].peer[j].status.target == c[j].me.target);
        }
        run(32000);
        for (int i = 0; i < 3; i++) CHECK(c[i].me.state != COOP_REVIVE_DOWN);
    }
    CHECK(downs > 300 && ups > 30 && deaths > 100);     // the test did exercise it
    CHECK(ups + deaths <= downs);
}

void test_entry(void)
{
    RUN(test_alone_dies);
    RUN(test_revive);
    RUN(test_the_host_orders_it);
    RUN(test_letting_go_or_leaving_starts_over);
    RUN(test_distance);
    RUN(test_time_runs_out);
    RUN(test_everyone_down_dies_at_once);
    RUN(test_two_helpers_finish_together);
    RUN(test_helper_keeps_target);
    RUN(test_revived_as_time_runs_out);
    RUN(test_helper_disconnects_or_falls);
    RUN(test_level_change_while_down);
    RUN(test_late_and_repeated_messages);
    RUN(test_next_player_in_a_slot);
    RUN(test_friend_out_of_sight);
    RUN(test_bad_messages);
    RUN(test_clock_wrap);
    RUN(test_told_to_die_but_alive);
    RUN(test_traffic);
    RUN(test_bad_network);
    finish("revive");
}
