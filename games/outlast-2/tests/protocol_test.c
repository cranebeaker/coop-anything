// Offline tests for the Outlast 2 co-op sync protocol (no game needed).
// Verifies packed wire layout, field offsets, packet validation and
// flag-bit invariants from games/outlast-2/src/coop_protocol.h.
//
// Freestanding (no CRT): built with /NODEFAULTLIB like the proxy DLL, because
// this VS environment has no SDK/CRT headers.
//
// Build + run: games/outlast-2/tests/run.bat

#include "test_util.h"
#include "coop_protocol.h"

// MSVC emits a reference to _fltused when floating point is used; the CRT
// normally provides it. Define it here for the freestanding (no CRT) build.
int _fltused = 0;

#define OFFSET_OF(type, member) ((unsigned long long)&(((type*)0)->member))

static void test_wire_layout(void)
{
    CHECK(sizeof(CoopPacketHeader) == 8);
    CHECK(sizeof(CoopPlayerState) == 52);
    CHECK(sizeof(CoopPose) == 4);
    CHECK(sizeof(CoopWorldEvent) == 12);
    CHECK(sizeof(CoopEventPacket) == 16 + 16 * 24);
    CHECK(sizeof(CoopEventAck) == 16);
    CHECK(sizeof(CoopLeave) == 12);
    CHECK(sizeof(CoopJoin) == 44);
    CHECK(sizeof(CoopEnemyState) == 12);
    CHECK(sizeof(CoopJoinAck) == 36);

    CHECK(OFFSET_OF(CoopPacketHeader, magic) == 0);
    CHECK(OFFSET_OF(CoopPacketHeader, version) == 2);
    CHECK(OFFSET_OF(CoopPacketHeader, type) == 3);
    CHECK(OFFSET_OF(CoopPacketHeader, seq) == 4);

    CHECK(OFFSET_OF(CoopPlayerState, slot) == 8);
    CHECK(OFFSET_OF(CoopPlayerState, flags) == 9);
    CHECK(OFFSET_OF(CoopPlayerState, misc) == 10);
    CHECK(OFFSET_OF(CoopPlayerState, stamina) == 11);
    CHECK(OFFSET_OF(CoopPlayerState, pos) == 12);
    CHECK(OFFSET_OF(CoopPlayerState, vel) == 24);
    CHECK(OFFSET_OF(CoopPlayerState, yaw) == 36);
    CHECK(OFFSET_OF(CoopPlayerState, pitch) == 40);
    CHECK(OFFSET_OF(CoopPlayerState, level) == 44);
    CHECK(OFFSET_OF(CoopPlayerState, pose) == 48);

    CHECK(OFFSET_OF(CoopEventPacket, entry) == COOP_EVENT_PACKET_HEAD);
    CHECK(OFFSET_OF(CoopEventEntry, catch_up) == 20);
    CHECK(sizeof(CoopJoinAck) <= sizeof(CoopJoin)); // the host cannot be used to flood someone
    CHECK(OFFSET_OF(CoopEnemyState, hdr) == 0);
}

static float float_bits(unsigned int bits)
{
    union { unsigned int u; float f; } v;
    v.u = bits;
    return v.f;
}

static void test_validate(void)
{
    unsigned char raw[64];
    memset(raw, 0, sizeof(raw));
    CoopPlayerState* st = (CoopPlayerState*)raw;
    const int len = (int)sizeof(CoopPlayerState);
    st->hdr.magic = COOP_MAGIC;
    st->hdr.version = COOP_PROTO_VERSION;
    st->hdr.type = COOP_PKT_PLAYER_STATE;
    CHECK(coop_packet_validate(raw, len));
    CHECK(!coop_packet_validate(raw, len - 1));
    CHECK(!coop_packet_validate(raw, len + 1));
    CHECK(!coop_packet_validate(raw, 0));

    // NaN, +Inf and huge values, in every float field.
    float bad[3];
    bad[0] = float_bits(0x7FC00000u);
    bad[1] = float_bits(0x7F800000u);
    bad[2] = -1.0e30f;
    for (int off = 12; off < (int)OFFSET_OF(CoopPlayerState, level); off += 4) {
        for (int k = 0; k < 3; k++) {
            *(float*)(raw + off) = bad[k];
            CHECK(!coop_packet_validate(raw, len));
        }
        *(float*)(raw + off) = 0.0f;
    }

    // The edge of the world and the speed limit.
    st->pos[1] = -262144.0f; CHECK(coop_packet_validate(raw, len));
    st->pos[1] = -262145.0f; CHECK(!coop_packet_validate(raw, len));
    st->pos[1] = 0.0f;
    st->vel[2] = 5000.0f;    CHECK(coop_packet_validate(raw, len));
    st->vel[2] = 5001.0f;    CHECK(!coop_packet_validate(raw, len));
    st->vel[2] = 0.0f;

    CoopEventPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.hdr = st->hdr;
    pkt.hdr.type = COOP_PKT_WORLD_EVENT;
    pkt.count = 2;
    pkt.entry[0].order = 4;
    pkt.entry[1].order = 6;
    static const struct { CoopWorldEvent ev; int ok; } events[] = {
        { { 5, 1.0f, COOP_EVENT_DOOR, 7, 0 }, 1 },      { { 5, -1.0f, COOP_EVENT_DOOR, 0, 0 }, 1 },
        { { 0, 1.0f, COOP_EVENT_DOOR, 0, 0 }, 0 },      { { 5, 1.1f, COOP_EVENT_DOOR, 0, 0 }, 0 },
        { { 5, 1.0f, COOP_EVENT_DOOR, 8, 0 }, 0 },      { { 255, 0.0f, COOP_EVENT_STORY, 1, 0 }, 1 },
        { { 256, 0.0f, COOP_EVENT_STORY, 1, 0 }, 0 },   { { 1, 0.0f, COOP_EVENT_STORY, 2, 0 }, 0 },
        { { 180, 0.0f, COOP_EVENT_CHECKPOINT, 0, 0 }, 1 }, { { 256, 0.0f, COOP_EVENT_CHECKPOINT, 0, 0 }, 0 },
        { { 1, 0.0f, 0, 0, 0 }, 0 },                    { { 1, 0.0f, 200, 0, 0 }, 0 },
        { { 7, 0.0f, COOP_EVENT_REVIVE, 0xF1, 0 }, 1 }, { { 8, 0.0f, COOP_EVENT_REVIVE, 0xF1, 0 }, 0 },
    };
    for (int i = 0; i < (int)(sizeof(events) / sizeof(events[0])); i++) {
        pkt.entry[0].ev = events[0].ev;
        pkt.entry[1].ev = events[i].ev; // every entry is checked, not just the first
        CHECK(coop_packet_validate(&pkt, coop_event_packet_size(2)) == events[i].ok);
    }
    const int size = coop_event_packet_size(2);
    pkt.entry[1].ev = events[0].ev;
    CHECK(coop_packet_validate(&pkt, size));
    CHECK(!coop_packet_validate(&pkt, size - 1));
    CHECK(!coop_packet_validate(&pkt, 12)); // cut off before the count
    pkt.entry[1].ev.value = bad[0];
    CHECK(!coop_packet_validate(&pkt, size));
    pkt.entry[1].ev.value = 0.0f;
    pkt.entry[1].order = 4;
    CHECK(!coop_packet_validate(&pkt, size));
    pkt.entry[1].order = 6;
    pkt.count = 0;
    CHECK(!coop_packet_validate(&pkt, coop_event_packet_size(0)));
    pkt.count = 0x10000002u; // a size that wraps
    CHECK(!coop_packet_validate(&pkt, size));
}

static void test_flag_bits(void)
{
    unsigned char flags[8];
    flags[0] = COOP_FLAG_CROUCH;
    flags[1] = COOP_FLAG_PRONE;
    flags[2] = COOP_FLAG_SLIDE;
    flags[3] = COOP_FLAG_SWIM;
    flags[4] = COOP_FLAG_DIVE;
    flags[5] = COOP_FLAG_SPRINT;
    flags[6] = COOP_FLAG_DEAD;
    flags[7] = COOP_FLAG_CAMCORDER;

    for (unsigned i = 0; i < 8; i++) {
        CHECK(flags[i] != 0);
        CHECK((flags[i] & (flags[i] - 1)) == 0);
        for (unsigned j = i + 1; j < 8; j++) {
            CHECK((flags[i] & flags[j]) == 0);
        }
    }

    unsigned char misc[5];
    misc[0] = COOP_MISC_NIGHTVISION;
    misc[1] = COOP_MISC_MIC;
    misc[2] = COOP_MISC_BLEEDING;
    misc[3] = COOP_MISC_BANDAGE;
    misc[4] = COOP_MISC_INTERACT;

    for (unsigned i = 0; i < 5; i++) {
        CHECK(misc[i] != 0);
        CHECK((misc[i] & (misc[i] - 1)) == 0);
    }
}

static void test_packet_types_distinct(void)
{
    unsigned char types[7];
    types[0] = COOP_PKT_PLAYER_STATE;
    types[1] = COOP_PKT_WORLD_EVENT;
    types[2] = COOP_PKT_EVENT_ACK;
    types[3] = COOP_PKT_ENEMY_STATE;
    types[4] = COOP_PKT_JOIN;
    types[5] = COOP_PKT_JOIN_ACK;
    types[6] = COOP_PKT_LEAVE;

    for (unsigned i = 0; i < 7; i++) {
        for (unsigned j = i + 1; j < 7; j++) {
            CHECK(types[i] != types[j]);
        }
    }
}

void test_entry(void)
{
    RUN(test_wire_layout);
    RUN(test_validate);
    RUN(test_flag_bits);
    RUN(test_packet_types_distinct);
    finish("outlast-2 coop protocol tests");
}
