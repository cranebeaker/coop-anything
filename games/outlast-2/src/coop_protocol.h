#ifndef COOP_PROTOCOL_H
#define COOP_PROTOCOL_H

// ================= Outlast 2 co-op sync protocol (Phase 3 design) =================
// Host-authoritative model, adapted from OpenOL (Outlast 1) architecture.
//
// Authority split:
//   - Host: enemy AI, doors, items, checkpoints / level streaming, story events,
//           damage & struggle/execution sequences, enemy relay to clients.
//   - Client: local pawn physics, camera, stamina; broadcasts own state at
//           20-30 Hz (unreliable UDP) and receives host-relayed state for others.
//
// Packet framing: single UDP socket, little-endian, fixed-size structs below.
// Sequence numbers order player states on the receiver side.
//
// Delivery: PLAYER_STATE and ENEMY_STATE are sent constantly and never resent. WORLD_EVENT and
// MESSAGE are resent until acknowledged and arrive once, in order (coop_events.h).
//
// Joining can need a password, see coop_auth.h for what that does and does not protect.

#include "coop_auth.h"

#define COOP_MAGIC          0x4F4C // 'OL'
#define COOP_PROTO_VERSION  8
#define COOP_MAX_PLAYERS    8      // the host plus 7 clients
#define COOP_HOST_SLOT      0      // clients get 1..7
#define COOP_SLOT_NONE      0xFF
#define COOP_SLOT_ALL       0xFF   // a message to every client
#define COOP_TICK_RATE      25     // Hz, player state broadcast
#define COOP_ENEMY_RATE     15     // Hz, the host's enemies
#define COOP_STATE_STALE_MS 2000   // a player state older than this no longer counts
#define COOP_WORLD_LIMIT    262144.0f // the UE3 world is +/- this
#define COOP_SPEED_LIMIT    5000.0f   // per axis; faster is not a player

// Packet types
#define COOP_PKT_PLAYER_STATE  0x01 // COOP_TICK_RATE, client -> host -> other clients
#define COOP_PKT_WORLD_EVENT   0x02 // client -> host -> other clients, reliable
#define COOP_PKT_EVENT_ACK     0x03 // either way: last world event applied
#define COOP_PKT_ENEMY_STATE   0x04 // COOP_ENEMY_RATE, host -> clients only
#define COOP_PKT_JOIN          0x05 // client -> host, repeated every second (keep-alive)
#define COOP_PKT_JOIN_ACK      0x06 // host -> client: your slot, or why not
#define COOP_PKT_LEAVE         0x07 // client -> host; host -> clients: this slot has left
#define COOP_PKT_MESSAGE       0x08 // host -> one or all clients, reliable, laid out as WORLD_EVENT
#define COOP_PKT_MESSAGE_ACK   0x09 // client -> host: last message received

// Player movement / state flags (u8 flags byte)
#define COOP_FLAG_CROUCH     0x01
#define COOP_FLAG_PRONE      0x02 // crawling
#define COOP_FLAG_SLIDE      0x04
#define COOP_FLAG_SWIM       0x08
#define COOP_FLAG_DIVE       0x10
#define COOP_FLAG_SPRINT     0x20
#define COOP_FLAG_DEAD       0x40
// 0x80 is free: the camcorder is in misc

// Extra state byte (u8 misc)
#define COOP_MISC_NIGHTVISION 0x01
#define COOP_MISC_MIC         0x02 // directional microphone extended
#define COOP_MISC_BLEEDING    0x04
#define COOP_MISC_BANDAGE     0x08
#define COOP_MISC_DOWN        0x10 // waiting to be revived
#define COOP_MISC_CAMCORDER_SHIFT 5 // bits 5-7, the camcorder: 0 away, 1 raised, 2 raising, 3 lowering, 4 and 5 new battery

// What a player has to do with a cutscene, see coop_scene.h
#define COOP_SCENE_FAR      1 // someone waits for it, this player is not there yet
#define COOP_SCENE_READY    2 // there, but has not triggered it
#define COOP_SCENE_HELD     3 // triggered it and waits
#define COOP_SCENE_PLAYING  4
#define COOP_SCENE_PLAYED   5 // since this player's last death or level load
#define COOP_SCENE_PULLS    6 // triggered one that cannot wait: start it for all
#define COOP_SCENES_PER_PLAYER 4

// World event kinds
#define COOP_EVENT_DOOR       1 // id = coop_door_id, value = open ratio (-1 to 1), flags = COOP_DOOR_*
#define COOP_EVENT_STORY      2 // id = index in the game's state list (0-255), flags = 1 on, 0 off
#define COOP_EVENT_CHECKPOINT 3 // id = index in the game's checkpoint list, flags = COOP_CHECKPOINT_BACK or 0, value = how often the host has ordered everybody to a checkpoint
#define COOP_EVENT_REVIVE     4 // id = slot of the player it is about, the rest see coop_revive_to_event
#define COOP_EVENT_ITEM       5 // id = index in the mod's list of key items (0-255): everybody has it now

#define COOP_EVENT_ADMIN      6 // from the host only: id = COOP_ADMIN_NO_DAMAGE or _ENEMIES_OFF, flags = 1 on, 0 off

#define COOP_CHECKPOINT_BACK     0x01 // from the host: go there even if that is further back
#define COOP_DOOR_LOCKED         0x01
#define COOP_DOOR_BROKEN         0x02
#define COOP_DOOR_BROKEN_FORWARD 0x04 // which way it broke

// Message kinds
#define COOP_MSG_DAMAGE       1 // to the player hit: id = enemy (0 = none), amount, type, flags
#define COOP_MSG_SCENE_START  2 // to all: id = cutscene, type = one bit per slot that starts it, amount = when: low 16 bits of the host's clock

#define COOP_MSG_ADMIN        3 // to one or all: type = COOP_ADMIN_BRING, _REVIVE or _SUPPLIES

#define COOP_DAMAGE_NON_FATAL 0x01

// What the host can order, see ol_admin.h
#define COOP_ADMIN_BRING       1
#define COOP_ADMIN_GOTO        2
#define COOP_ADMIN_CHECKPOINT  3
#define COOP_ADMIN_START_SCENE 4
#define COOP_ADMIN_REVIVE      5
#define COOP_ADMIN_NO_DAMAGE   6
#define COOP_ADMIN_ENEMIES_OFF 7 // for the tests only, not in the menu: a hero that enemies ignore seems unable to walk
#define COOP_ADMIN_SUPPLIES    8

// Answers to a JOIN
#define COOP_JOIN_OK             0
#define COOP_JOIN_FULL           1
#define COOP_JOIN_PROVE          2 // join again with a proof for this challenge
#define COOP_JOIN_WRONG_PASSWORD 3
#define COOP_JOIN_VERSION        4 // never sent: the client works it out from the header

#pragma pack(push, 1)

typedef struct CoopPacketHeader {
    unsigned short magic;   // COOP_MAGIC
    unsigned char  version; // COOP_PROTO_VERSION
    unsigned char  type;    // COOP_PKT_*
    unsigned int   seq;     // monotonic per sender
} CoopPacketHeader;

typedef struct CoopJoin {
    CoopPacketHeader hdr;
    unsigned int   nonce;    // new for every client start: tells a restarted client from a repeat
    unsigned char  challenge[COOP_PROOF_SIZE]; // the host's, zero until it has sent one
    unsigned char  proof[COOP_PROOF_SIZE];     // HMAC(password key, challenge + nonce)
} CoopJoin;

typedef struct CoopJoinAck {
    CoopPacketHeader hdr;
    unsigned int   join_seq; // hdr.seq of the JOIN answered, so an old answer is recognised
    unsigned int   stream;   // id of this connection's event stream
    unsigned char  slot;     // COOP_SLOT_NONE = not in, see answer
    unsigned char  answer;   // COOP_JOIN_*
    unsigned char  reserved[2];
    unsigned char  challenge[COOP_PROOF_SIZE]; // with COOP_JOIN_PROVE
    unsigned int   now_ms;   // the host's clock, so that both can start something at one moment
} CoopJoinAck;

// What the body is doing, 4 bytes. The game side checks every value before use.
typedef struct CoopPose {
    unsigned int mode   : 6; // the game's ELocomotionMode: 0 walk, 1 fall, 16 crawl, 28 swim...
    unsigned int style  : 3; // 0 normal, 1 wading, 2 limping, 3 hobbling, 4 child
    unsigned int crawl  : 2; // 0 free, 1 in a tunnel, 2 and 3 looking back
    unsigned int turn   : 2; // turning on the spot while crawling: 0 no, 1 and 2 each way
    unsigned int hobble : 4; // how badly, 0-15
    unsigned int anim   : 9; // whole-body move being played (vault, climb...), 0 = none
    unsigned int loop   : 1; // that move repeats
    signed int   lean   : 5; // -15 left .. 15 right
} CoopPose;

typedef struct CoopSceneEntry {
    unsigned int   scene;   // hash of the cutscene's object path, 0 = unused
    unsigned char  state;   // COOP_SCENE_*, 0 = unused
} CoopSceneEntry;

typedef struct CoopPlayerState {
    CoopPacketHeader hdr;
    unsigned char  slot;    // player id, always set by the host
    unsigned char  flags;   // COOP_FLAG_*
    unsigned char  misc;    // COOP_MISC_*
    unsigned char  stamina; // 0-100
    float          pos[3];  // world position (UE3 coords)
    float          vel[3];  // velocity, for interpolation/physics prediction
    float          yaw;     // rotation, degrees
    float          pitch;   // head / camera pitch, degrees
    unsigned int   level;   // hash of the chapter name; a puppet is shown only when equal. 0 = none
    CoopPose       pose;
    CoopSceneEntry scene[COOP_SCENES_PER_PLAYER];
} CoopPlayerState;

// One change to the shared world, as the game code sees it.
typedef struct CoopWorldEvent {
    unsigned int   id;
    float          value;
    unsigned char  kind;    // COOP_EVENT_*
    unsigned char  flags;
    unsigned short reserved;
} CoopWorldEvent;

// A moment, not a state: whoever is not connected when it is sent never gets it.
typedef struct CoopMessage {
    unsigned int   id;
    short          amount;
    unsigned char  type;    // the game's damage type
    unsigned char  flags;
    unsigned char  kind;    // COOP_MSG_*
    unsigned char  to;      // client slot, or COOP_SLOT_ALL
    unsigned short reserved;
} CoopMessage;

typedef struct CoopEventEntry {
    unsigned int   order;    // increasing, with gaps where the receiver needs nothing
    unsigned int   seen;     // client -> host: last host event applied when this one was made
    union { CoopWorldEvent ev; CoopMessage msg; };
    unsigned char  catch_up; // current state for someone who missed the changes themselves
    unsigned char  reserved[3];
} CoopEventEntry;

// Repeats everything not yet acknowledged, so any one packet that arrives repairs the loss
// and reordering before it. Sent at its real length, see coop_event_packet_size.
#define COOP_EVENTS_PER_PACKET 16
typedef struct CoopEventPacket {
    CoopPacketHeader hdr;
    unsigned int   stream;
    unsigned int   count;    // 1 to COOP_EVENTS_PER_PACKET
    CoopEventEntry entry[COOP_EVENTS_PER_PACKET];
} CoopEventPacket;
#define COOP_EVENT_PACKET_HEAD 16

typedef struct CoopEventAck {
    CoopPacketHeader hdr;
    unsigned int   stream;
    unsigned int   order;    // everything up to here has been applied
} CoopEventAck;

typedef struct CoopLeave {
    CoopPacketHeader hdr;
    unsigned char  slot;     // set by the host; the host's own slot = the session is over
    unsigned char  reserved[3];
} CoopLeave;

// One enemy, as the host's game sees it.
typedef struct CoopEnemy {
    unsigned int   id;        // same enemy in every copy, never 0
    float          pos[3];
    float          vel[2];
    unsigned int   anim;      // hash of the one-off animation (attack, vault...), 0 = none
    unsigned short anim_ms;   // where it is in it
    unsigned short yaw;       // 65536 = 360 degrees
    unsigned char  loco;      // the game's EAILocoMode
    unsigned char  style;     // 0 unaware, 1 alert
    unsigned char  anim_loops;
    unsigned char  target;    // slot of the player it hunts, COOP_SLOT_NONE = nobody
} CoopEnemy;

// All of the host's enemies, in one or more parts. The parts of one list have consecutive
// hdr.seq, so seq - part tells which list a part belongs to. An enemy missing from a complete
// list is gone. Sent at its real length, see coop_enemy_packet_size.
#define COOP_ENEMIES_PER_PACKET 16
#define COOP_ENEMY_PARTS        2
#define COOP_ENEMY_MAX          (COOP_ENEMIES_PER_PACKET * COOP_ENEMY_PARTS)
typedef struct CoopEnemyPacket {
    CoopPacketHeader hdr;
    unsigned int   level;     // as CoopPlayerState.level
    unsigned char  part;      // 0 to parts - 1
    unsigned char  parts;
    unsigned char  count;     // in this part
    unsigned char  reserved;
    CoopEnemy      enemy[COOP_ENEMIES_PER_PACKET];
} CoopEnemyPacket;
#define COOP_ENEMY_PACKET_HEAD 16

#pragma pack(pop)

#define COOP_PACKET_MAX ((int)sizeof(CoopEnemyPacket)) // the largest

// ================= Packet validation helpers =================

static __inline int coop_event_packet_size(unsigned int count)
{
    return COOP_EVENT_PACKET_HEAD + (int)(count * sizeof(CoopEventEntry));
}

static __inline int coop_enemy_packet_size(unsigned int count)
{
    return COOP_ENEMY_PACKET_HEAD + (int)(count * sizeof(CoopEnemy));
}

// Expected wire size for a fixed-size packet type, or 0 when the type is unknown.
static __inline unsigned int coop_packet_size(unsigned char type)
{
    switch (type) {
    case COOP_PKT_PLAYER_STATE:  return (unsigned int)sizeof(CoopPlayerState);
    case COOP_PKT_EVENT_ACK:
    case COOP_PKT_MESSAGE_ACK:   return (unsigned int)sizeof(CoopEventAck);
    case COOP_PKT_JOIN_ACK:      return (unsigned int)sizeof(CoopJoinAck);
    case COOP_PKT_JOIN:          return (unsigned int)sizeof(CoopJoin);
    case COOP_PKT_LEAVE:         return (unsigned int)sizeof(CoopLeave);
    default:                     return 0;
    }
}

// Finite and within +/- limit. NaN fails too, because it compares false with everything.
static __inline int coop_float_ok(float v, float limit)
{
    return v >= -limit && v <= limit;
}

// A known kind with values the game code can use without checking again.
static __inline int coop_event_ok(const CoopWorldEvent* ev)
{
    switch (ev->kind) {
    case COOP_EVENT_DOOR:       return ev->id != 0 && ev->flags <= 7 && ev->value >= -1.0f && ev->value <= 1.0f;
    case COOP_EVENT_STORY:      return ev->id <= 255 && ev->flags <= 1;
    case COOP_EVENT_CHECKPOINT: return ev->id < 181 && ev->flags <= COOP_CHECKPOINT_BACK && ev->value >= 0.0f && ev->value <= 255.0f;
    case COOP_EVENT_ITEM:       return ev->id <= 255;
    case COOP_EVENT_ADMIN:      return (ev->id == COOP_ADMIN_NO_DAMAGE || ev->id == COOP_ADMIN_ENEMIES_OFF) && ev->flags <= 1;
    case COOP_EVENT_REVIVE:     return ev->id < COOP_MAX_PLAYERS && (ev->flags & 0x0F) <= 2 &&
                                       (ev->flags >> 4 < COOP_MAX_PLAYERS || ev->flags >> 4 == 0x0F);
    default:                    return 0;
    }
}

static __inline int coop_message_ok(const CoopMessage* m)
{
    if (m->kind == COOP_MSG_SCENE_START) return m->id != 0 && m->type != 0 && m->flags == 0 && m->to == COOP_SLOT_ALL;
    if (m->kind == COOP_MSG_ADMIN ? m->flags || m->amount || (m->type != COOP_ADMIN_BRING && m->type != COOP_ADMIN_REVIVE && m->type != COOP_ADMIN_SUPPLIES)
                                  : m->kind != COOP_MSG_DAMAGE || m->amount < 0 || m->flags > 1) return 0;
    return (m->to > COOP_HOST_SLOT && m->to < COOP_MAX_PLAYERS) || m->to == COOP_SLOT_ALL;
}

static __inline int coop_enemy_ok(const CoopEnemy* e)
{
    for (int i = 0; i < 3; i++) if (!coop_float_ok(e->pos[i], COOP_WORLD_LIMIT)) return 0;
    return e->id != 0 && coop_float_ok(e->vel[0], COOP_SPEED_LIMIT) && coop_float_ok(e->vel[1], COOP_SPEED_LIMIT) &&
           e->loco <= 14 && e->style <= 1 && e->anim_loops <= 1 &&
           (e->target < COOP_MAX_PLAYERS || e->target == COOP_SLOT_NONE);
}

// Returns 1 when buf holds a complete, well-formed packet: at least a header,
// matching magic and version, a known type, an exact length, sane floats and slots.
static __inline int coop_packet_validate(const void* buf, int len)
{
    const CoopPacketHeader* hdr = (const CoopPacketHeader*)buf;
    unsigned int expected;
    if (!buf || len < (int)sizeof(CoopPacketHeader))
        return 0;
    if (hdr->magic != COOP_MAGIC || hdr->version != COOP_PROTO_VERSION)
        return 0;
    if (hdr->type == COOP_PKT_WORLD_EVENT || hdr->type == COOP_PKT_MESSAGE) {
        const CoopEventPacket* pkt = (const CoopEventPacket*)buf;
        if (len < COOP_EVENT_PACKET_HEAD || pkt->count < 1 || pkt->count > COOP_EVENTS_PER_PACKET ||
            len != coop_event_packet_size(pkt->count)) return 0;
        for (unsigned int i = 0; i < pkt->count; i++) {
            const CoopEventEntry* e = &pkt->entry[i];
            if (e->order <= (i ? pkt->entry[i - 1].order : 0)) return 0;
            if (!(hdr->type == COOP_PKT_MESSAGE ? coop_message_ok(&e->msg) : coop_event_ok(&e->ev))) return 0;
        }
        return 1;
    }
    if (hdr->type == COOP_PKT_ENEMY_STATE) {
        const CoopEnemyPacket* pkt = (const CoopEnemyPacket*)buf;
        if (len < COOP_ENEMY_PACKET_HEAD || pkt->count > COOP_ENEMIES_PER_PACKET || pkt->parts > COOP_ENEMY_PARTS ||
            pkt->part >= pkt->parts || len != coop_enemy_packet_size(pkt->count)) return 0;
        for (int i = 0; i < pkt->count; i++) if (!coop_enemy_ok(&pkt->enemy[i])) return 0;
        return 1;
    }
    expected = coop_packet_size(hdr->type);
    if (expected == 0)
        return 0;
    if ((unsigned int)len != expected)
        return 0;
    if (hdr->type == COOP_PKT_PLAYER_STATE) {
        const CoopPlayerState* st = (const CoopPlayerState*)buf;
        for (int i = 0; i < 3; i++)
            if (!coop_float_ok(st->pos[i], COOP_WORLD_LIMIT) || !coop_float_ok(st->vel[i], COOP_SPEED_LIMIT)) return 0;
        for (int i = 0; i < COOP_SCENES_PER_PLAYER; i++)
            if (st->scene[i].state > COOP_SCENE_PULLS || !st->scene[i].scene != !st->scene[i].state) return 0;
        return st->slot < COOP_MAX_PLAYERS && coop_float_ok(st->yaw, 360.0f) && coop_float_ok(st->pitch, 360.0f);
    }
    if (hdr->type == COOP_PKT_LEAVE) return ((const CoopLeave*)buf)->slot < COOP_MAX_PLAYERS;
    return 1;
}

// ================= Ids that are the same on every PC =================

// FNV-1a.
static __inline unsigned int coop_hash(const void* data, int len)
{
    const unsigned char* b = (const unsigned char*)data;
    unsigned int h = 2166136261u;
    for (int i = 0; i < len; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}

// Door id from the 16 bytes of OLDoor.DoorGuid. 0 = no guid: the game then invents one that
// differs per PC, so do not sync that door. Two doors may collide: check when a level loads.
static __inline unsigned int coop_door_id(const void* guid)
{
    const unsigned char* b = (const unsigned char*)guid;
    unsigned int h, any = 0;
    for (int i = 0; i < 16; i++) any |= b[i];
    h = coop_hash(guid, 16);
    return any ? (h ? h : 1) : 0;
}

#endif // COOP_PROTOCOL_H
