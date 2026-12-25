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
    CHECK(sizeof(CoopPlayerState) == 72);
    CHECK(sizeof(CoopPose) == 4);
    CHECK(sizeof(CoopWorldEvent) == 12);
    CHECK(sizeof(CoopEventPacket) == 16 + 16 * 24);
    CHECK(sizeof(CoopEventAck) == 16);
    CHECK(sizeof(CoopLeave) == 12);
    CHECK(sizeof(CoopJoin) == 44);
    CHECK(sizeof(CoopEnemy) == 36);
    CHECK(sizeof(CoopMessage) == sizeof(CoopWorldEvent)); // they share CoopEventEntry
    CHECK(sizeof(CoopEnemyPacket) == 16 + 16 * 36);
    CHECK(COOP_PACKET_MAX >= (int)sizeof(CoopEventPacket) && COOP_PACKET_MAX <= 1200); // fits every VPN
    CHECK(sizeof(CoopJoinAck) == 40);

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
    CHECK(OFFSET_OF(CoopPlayerState, scene) == 52);

    CHECK(OFFSET_OF(CoopEventPacket, entry) == COOP_EVENT_PACKET_HEAD);
    CHECK(OFFSET_OF(CoopEventEntry, catch_up) == 20);
    CHECK(sizeof(CoopJoinAck) <= sizeof(CoopJoin)); // the host cannot be used to flood someone
    CHECK(OFFSET_OF(CoopEnemyPacket, enemy) == COOP_ENEMY_PACKET_HEAD);
}

static float float_bits(unsigned int bits)
{
    union { unsigned int u; float f; } v;
    v.u = bits;
    return v.f;
}

static void test_validate(void)
{
    unsigned char raw[sizeof(CoopPlayerState) + 8];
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

    // The receiver counts players by this number.
    st->slot = 7;            CHECK(coop_packet_validate(raw, len));
    st->slot = 8;            CHECK(!coop_packet_validate(raw, len));
    st->slot = 0;

    // Cutscenes: a known state and an id, or neither. The last place is checked as well.
    static const struct { CoopSceneEntry e; int ok; } scenes[] = {
        { { 9, COOP_SCENE_FAR }, 1 }, { { 0xFFFFFFFFu, COOP_SCENE_PULLS }, 1 }, { { 9, 0 }, 0 },
        { { 0, COOP_SCENE_HELD }, 0 }, { { 9, COOP_SCENE_PULLS + 1 }, 0 }, { { 9, 255 }, 0 }, { { 0, 0 }, 1 },
    };
    for (int i = 0; i < (int)(sizeof(scenes) / sizeof(scenes[0])); i++) {
        st->scene[COOP_SCENES_PER_PLAYER - 1] = scenes[i].e;
        CHECK(coop_packet_validate(raw, len) == scenes[i].ok);
    }
    CoopLeave leave = { st->hdr, 7 };
    leave.hdr.type = COOP_PKT_LEAVE;
    CHECK(coop_packet_validate(&leave, (int)sizeof(leave)));
    leave.slot = 255;
    CHECK(!coop_packet_validate(&leave, (int)sizeof(leave)));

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
        { { 180, 0.0f, COOP_EVENT_CHECKPOINT, COOP_CHECKPOINT_BACK, 0 }, 1 }, { { 180, 0.0f, COOP_EVENT_CHECKPOINT, 2, 0 }, 0 },
        { { 255, 0.0f, COOP_EVENT_ITEM, 0, 0 }, 1 },    { { 256, 0.0f, COOP_EVENT_ITEM, 0, 0 }, 0 },
        { { 1, 0.0f, 0, 0, 0 }, 0 },                    { { 1, 0.0f, 6, 0, 0 }, 0 },
        { { 7, 0.0f, COOP_EVENT_REVIVE, 0xF2, 9 }, 1 }, { { 8, 0.0f, COOP_EVENT_REVIVE, 0, 0 }, 0 },
        { { 1, 0.0f, COOP_EVENT_REVIVE, 3, 0 }, 0 },    { { 1, 0.0f, COOP_EVENT_REVIVE, 0x81, 0 }, 0 },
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

static void test_validate_messages_and_enemies(void)
{
    CoopEventPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.hdr.magic = COOP_MAGIC;
    pkt.hdr.version = COOP_PROTO_VERSION;
    pkt.hdr.type = COOP_PKT_MESSAGE;
    pkt.count = 1;
    pkt.entry[0].order = 1;
    static const struct { CoopMessage m; int ok; } messages[] = {
        { { 0, 32767, 255, 1, COOP_MSG_DAMAGE, 7, 0 }, 1 }, { { 5, 0, 0, 0, COOP_MSG_DAMAGE, COOP_SLOT_ALL, 0 }, 1 },
        { { 5, -1, 0, 0, COOP_MSG_DAMAGE, 1, 0 }, 0 },      { { 5, 1, 0, 2, COOP_MSG_DAMAGE, 1, 0 }, 0 },
        { { 5, 1, 0, 0, COOP_MSG_DAMAGE, 0, 0 }, 0 },       { { 5, 1, 0, 0, COOP_MSG_DAMAGE, 8, 0 }, 0 },
        { { 5, 1, 0, 0, 0, 1, 0 }, 0 },                     { { 5, 1, 0, 0, 3, 1, 0 }, 0 },
        { { 5, -9, 255, 0, COOP_MSG_SCENE_START, COOP_SLOT_ALL, 0 }, 1 }, { { 0, 1, 3, 0, COOP_MSG_SCENE_START, COOP_SLOT_ALL, 0 }, 0 },
        { { 5, 1, 0, 0, COOP_MSG_SCENE_START, COOP_SLOT_ALL, 0 }, 0 },    { { 5, 1, 3, 1, COOP_MSG_SCENE_START, COOP_SLOT_ALL, 0 }, 0 },
        { { 5, 1, 3, 0, COOP_MSG_SCENE_START, 1, 0 }, 0 },
    };
    for (int i = 0; i < (int)(sizeof(messages) / sizeof(messages[0])); i++) {
        pkt.entry[0].msg = messages[i].m;
        CHECK(coop_packet_validate(&pkt, coop_event_packet_size(1)) == messages[i].ok);
    }

    CoopEnemyPacket en;
    const CoopEnemy good = { 1, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f }, 0, 0, 65535, 14, 1, 1, 7 };
    const int size = coop_enemy_packet_size(2);
    memset(&en, 0, sizeof(en));
    en.hdr = pkt.hdr;
    en.hdr.type = COOP_PKT_ENEMY_STATE;
    en.part = 1;
    en.parts = 2;
    en.count = 2;
    en.enemy[0] = en.enemy[1] = good;
    CHECK(coop_packet_validate(&en, size));
    CHECK(!coop_packet_validate(&en, size - 1) && !coop_packet_validate(&en, 12));
    CoopEnemy* e = &en.enemy[1]; // every enemy is checked, not just the first
#define BAD(change) do { change; CHECK(!coop_packet_validate(&en, size)); *e = good; } while (0)
    BAD(e->id = 0);
    BAD(e->pos[2] = float_bits(0x7FC00000u));
    BAD(e->pos[0] = 262145.0f);
    BAD(e->vel[1] = -5001.0f);
    BAD(e->vel[0] = float_bits(0x7F800000u));
    BAD(e->loco = 15);
    BAD(e->style = 2);
    BAD(e->anim_loops = 2);
    BAD(e->target = 8);
    e->target = COOP_SLOT_NONE;
    CHECK(coop_packet_validate(&en, size));
    en.part = 2; CHECK(!coop_packet_validate(&en, size)); en.part = 1;
    en.parts = 3; CHECK(!coop_packet_validate(&en, size)); en.parts = 2;
    en.count = 17; CHECK(!coop_packet_validate(&en, coop_enemy_packet_size(17)));
}

static void test_flag_bits(void)
{
    unsigned char flags[7];
    flags[0] = COOP_FLAG_CROUCH;
    flags[1] = COOP_FLAG_PRONE;
    flags[2] = COOP_FLAG_SLIDE;
    flags[3] = COOP_FLAG_SWIM;
    flags[4] = COOP_FLAG_DIVE;
    flags[5] = COOP_FLAG_SPRINT;
    flags[6] = COOP_FLAG_DEAD;

    for (unsigned i = 0; i < 7; i++) {
        CHECK(flags[i] != 0);
        CHECK((flags[i] & (flags[i] - 1)) == 0);
        for (unsigned j = i + 1; j < 7; j++) {
            CHECK((flags[i] & flags[j]) == 0);
        }
    }

    // no bit of misc has two meanings, the camcorder's three included
    unsigned misc[6] = { COOP_MISC_NIGHTVISION, COOP_MISC_MIC, COOP_MISC_BLEEDING, COOP_MISC_BANDAGE, COOP_MISC_DOWN, 7u << COOP_MISC_CAMCORDER_SHIFT };
    for (unsigned i = 0; i < 6; i++) {
        CHECK(misc[i] != 0 && misc[i] <= 0xFF);
        for (unsigned j = i + 1; j < 6; j++) CHECK((misc[i] & misc[j]) == 0);
    }
}

static void test_packet_types_distinct(void)
{
    unsigned char types[9];
    types[0] = COOP_PKT_PLAYER_STATE;
    types[1] = COOP_PKT_WORLD_EVENT;
    types[2] = COOP_PKT_EVENT_ACK;
    types[3] = COOP_PKT_ENEMY_STATE;
    types[4] = COOP_PKT_JOIN;
    types[5] = COOP_PKT_JOIN_ACK;
    types[6] = COOP_PKT_LEAVE;
    types[7] = COOP_PKT_MESSAGE;
    types[8] = COOP_PKT_MESSAGE_ACK;

    for (unsigned i = 0; i < 9; i++) {
        for (unsigned j = i + 1; j < 9; j++) {
            CHECK(types[i] != types[j]);
        }
    }
}

void test_entry(void)
{
    RUN(test_wire_layout);
    RUN(test_validate);
    RUN(test_validate_messages_and_enemies);
    RUN(test_flag_bits);
    RUN(test_packet_types_distinct);
    finish("outlast-2 coop protocol tests");
}
