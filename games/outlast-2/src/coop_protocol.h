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
// shortcut: nothing is retransmitted yet, so a lost WORLD_EVENT, LEVEL_BARRIER or
// ENEMY_STATE is gone. Add acks and resends before syncing doors, items or story.
// shortcut: JOIN carries no room password, so anyone who can reach the port can take a
// slot. Fine on a private VPN; add a token before exposing a host to the internet.

#define COOP_MAGIC          0x4F4C // 'OL'
#define COOP_PROTO_VERSION  4
#define COOP_MAX_PLAYERS    8      // the host plus 7 clients
#define COOP_HOST_SLOT      0      // clients get 1..7
#define COOP_SLOT_NONE      0xFF
#define COOP_TICK_RATE      25     // Hz, player state broadcast

// Packet types
#define COOP_PKT_PLAYER_STATE  0x01 // COOP_TICK_RATE, client -> host -> other clients
#define COOP_PKT_WORLD_EVENT   0x02 // client -> host as a request; host -> clients as fact
#define COOP_PKT_LEVEL_BARRIER 0x03 // host -> clients, client -> host "ready"
#define COOP_PKT_ENEMY_STATE   0x04 // host -> clients only (AI state, chase target)
#define COOP_PKT_JOIN          0x05 // client -> host, repeated every second (keep-alive)
#define COOP_PKT_JOIN_ACK      0x06 // host -> client: your slot, or COOP_SLOT_NONE = full

// Player movement / state flags (u8 flags byte)
#define COOP_FLAG_CROUCH     0x01
#define COOP_FLAG_PRONE      0x02 // crawling
#define COOP_FLAG_SLIDE      0x04
#define COOP_FLAG_SWIM       0x08
#define COOP_FLAG_DIVE       0x10
#define COOP_FLAG_SPRINT     0x20
#define COOP_FLAG_DEAD       0x40
#define COOP_FLAG_CAMCORDER  0x80 // raised (camcorder in hand)

// Extra state byte (u8 misc)
#define COOP_MISC_NIGHTVISION 0x01
#define COOP_MISC_MIC         0x02 // directional microphone extended
#define COOP_MISC_BLEEDING    0x04
#define COOP_MISC_BANDAGE     0x08
#define COOP_MISC_INTERACT    0x10 // holding use/interact

#pragma pack(push, 1)

typedef struct CoopPacketHeader {
    unsigned short magic;   // COOP_MAGIC
    unsigned char  version; // COOP_PROTO_VERSION
    unsigned char  type;    // COOP_PKT_*
    unsigned int   seq;     // monotonic per sender
} CoopPacketHeader;

typedef struct CoopJoinAck {
    CoopPacketHeader hdr;
    unsigned char  slot;    // COOP_SLOT_NONE when the session is full
    unsigned char  reserved[3];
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
    CoopPose       pose;
    unsigned int   level;   // hash of the chapter name, the same in every copy; 0 = unknown
} CoopPlayerState;

typedef struct CoopWorldEvent {
    CoopPacketHeader hdr;
    unsigned char  kind;    // door open/close/lock, item pickup, story trigger...
    unsigned char  actorId; // host-assigned stable id for the actor
    unsigned char  arg0;
    unsigned char  arg1;
    float          extra;   // event-specific (e.g., door angle, battery level)
} CoopWorldEvent;

typedef struct CoopLevelBarrier {
    CoopPacketHeader hdr;
    unsigned char  levelId;   // streaming persistent map id
    unsigned char  phase;     // 0=host requests, 1=client ready, 2=resume
    unsigned short reserved;
} CoopLevelBarrier;

typedef struct CoopEnemyState {
    CoopPacketHeader hdr;
    unsigned char  enemyId;  // host-assigned id for OLEnemyPawn
    unsigned char  state;    // idle / patrol / chase / attack / stunned
    unsigned char  targetSlot; // 0-7 = which player is being chased
    unsigned char  reserved;
} CoopEnemyState;

#pragma pack(pop)

// ================= Packet validation helpers =================

// Expected wire size for a packet type, or 0 when the type is unknown.
static __inline unsigned int coop_packet_size(unsigned char type)
{
    switch (type) {
    case COOP_PKT_PLAYER_STATE:  return (unsigned int)sizeof(CoopPlayerState);
    case COOP_PKT_WORLD_EVENT:   return (unsigned int)sizeof(CoopWorldEvent);
    case COOP_PKT_LEVEL_BARRIER: return (unsigned int)sizeof(CoopLevelBarrier);
    case COOP_PKT_ENEMY_STATE:   return (unsigned int)sizeof(CoopEnemyState);
    case COOP_PKT_JOIN_ACK:      return (unsigned int)sizeof(CoopJoinAck);
    case COOP_PKT_JOIN:          return (unsigned int)sizeof(CoopPacketHeader);
    default:                     return 0;
    }
}

// Finite and of a believable size (the UE3 world is +/-262144 units). NaN fails too,
// because it compares false with everything.
static __inline int coop_float_ok(float v)
{
    return v > -1.0e6f && v < 1.0e6f;
}

// Returns 1 when buf holds a complete, well-formed packet: at least a header,
// matching magic and version, a known type, an exact length and sane floats.
static __inline int coop_packet_validate(const void* buf, int len)
{
    const CoopPacketHeader* hdr = (const CoopPacketHeader*)buf;
    unsigned int expected;
    if (!buf || len < (int)sizeof(CoopPacketHeader))
        return 0;
    if (hdr->magic != COOP_MAGIC || hdr->version != COOP_PROTO_VERSION)
        return 0;
    expected = coop_packet_size(hdr->type);
    if (expected == 0)
        return 0;
    if ((unsigned int)len != expected)
        return 0;
    if (hdr->type == COOP_PKT_PLAYER_STATE) {
        const CoopPlayerState* st = (const CoopPlayerState*)buf;
        for (int i = 0; i < 3; i++)
            if (!coop_float_ok(st->pos[i]) || !coop_float_ok(st->vel[i])) return 0;
        return coop_float_ok(st->yaw) && coop_float_ok(st->pitch);
    }
    if (hdr->type == COOP_PKT_WORLD_EVENT)
        return coop_float_ok(((const CoopWorldEvent*)buf)->extra);
    return 1;
}

#endif // COOP_PROTOCOL_H
