// Everything about how a remote player looks beyond standing, walking and crouching:
// ReadPose packs it from the real hero into CoopPose (4 bytes), ApplyPose shows it on the puppet.
// The puppet runs the game's own player animation tree, whose nodes read these hero fields
// every frame. Included by dinput8proxy.c.

#define PAWN_GROUND_SPEED_OFF     0x032C
#define PAWN_SPEED_MODIFIER_OFF   0x0354
#define OLPAWN_FORWARD_OFF        0x07A0       /* unit vectors along and across the body */
#define OLPAWN_RIGHT_OFF          0x07AC
#define OLPAWN_BODY_SLOT_OFF      0x07BC       /* plays vaults, climbs and other whole-body moves */
#define OLPAWN_REAL_VELOCITY_OFF  0x07CC       /* measured from movement; Velocity is 0 on a ladder */
#define OLPAWN_STEP_WALK_OFF      0x65F4       /* AkEvent */
#define OLPAWN_STEP_RUN_OFF       0x65FC
#define HERO_CAMERA_MESH_OFF      0x66AC       /* the camcorder in the hand */
#define HERO_SHADOW_MESH_OFF      0x669C
#define HERO_SCREEN_LIGHT_OFF     0x683C       /* glow of the camcorder screen */
#define HERO_CAMCORDER_OFF        0x68BD       /* 0 away, 1 raised, 2 raising, 3 lowering, 4 reloading raised */
#define HERO_FORCED_STYLE_OFF     0x68BF       /* walking style: 0 normal, 1 water, 2 limping, 3 hobbling, 4 child */
#define HERO_FLAGS2_OFF           0x68D0
#define HERO_LIMPING              0x4000u
#define HERO_HOBBLING             0x8000u
#define HERO_FLAGS3_OFF           0x68D4
#define HERO_YOUNG                0x80000000u
#define HERO_NODES_OFF            0x74C8       /* the body's animation nodes, then the same for the shadow copy */
#define HERO_SHADOW_NODES_OFF     0x76A0
#define NODES_CRAWL_MODE          0xB8         /* 0 free, 1 in a tunnel, 2 and 3 looking back */
#define NODES_CRAWL_TURN          0xC8
#define HERO_SHADOW_SLOT_OFF      0x7878
#define HERO_LEAN_OFF             0x7C58       /* -1 left .. 1 right */
#define HERO_HOBBLE_OFF           0x7F9C       /* 0 .. 1 */
#define HERO_MOVE_DIRECTION_OFF   0x82C4       /* unit vector; drives crawl, ladder, ledge and squeeze steps */
#define HERO_ANIM_NAMES_OFF       0x9FBC       /* AnimNameJumpFromWalk .. AnimNameCrawlScrambleFwd, all FNames */
#define HERO_ANIM_NAMES           473
#define NODE_CHILDREN_OFF         0x0128       /* TArray of 0x20 bytes each, the node at +8 */
#define LIST_ACTIVE_OFF           0x0154
#define SLOT_FLAGS_OFF            0x0140       /* bit 1 = playing */
#define SLOT_CHILD_OFF            0x0148
#define SEQ_FLAGS_OFF             0x0134       /* bit 2 = looping */
#define SEQ_ROOT_OPTIONS_OFF      0x018C       /* 3 translation axes, then 3 rotation axes; 1 = discard */
#define SEQ_SIZE                  0x01A4
#define MESH_ATTACHMENTS_OFF      0x045C       /* 0x34 bytes each: component, bone, location, rotation, scale */
#define DIRECTION_FLAGS_OFF       0x0140       /* OLAnimBlendDirectional */
#define DIRECTION_BY_ACCEL        0x10u        /* bUseAcceleration */
#define LIGHT_FLAGS_OFF           0x01B0       /* 0x10 = enabled */
#define COMP_FLAGS_OFF            0x0188       /* 0x4 = hidden */

typedef float (*fn_PlayCustomAnim)(BYTE* slot, uintptr_t name, float rate, float blendIn, float blendOut,
                                   int looping, int restart, float start, float end);
typedef void  (*fn_StopCustomAnim)(BYTE* slot, float blendOut);
typedef void  (*fn_SetActiveChild)(BYTE* node, int child, float blend);
typedef void  (*fn_RotationMatrix)(float* out, const FRot* rot, const FVec* origin);
typedef void  (*fn_Reattach)(BYTE* component);
typedef BYTE* (*fn_AudioDevice)(BYTE* client);
typedef DWORD (*fn_PostEvent)(BYTE* device, void* event, BYTE* actor, void*, int, void*, void*, BYTE, BYTE);
#define PLAY_CUSTOM_ANIM_RVA      0x003F0070
#define STOP_CUSTOM_ANIM_RVA      0x003F0600
#define SET_ACTIVE_CHILD_VTBL     0x0400
#define ROTATION_MATRIX_RVA       0x0007EBA0
#define REATTACH_RVA              0x003C4A20
#define GENGINE_CLIENT_OFF        0x07C8
#define AUDIO_DEVICE_VTBL         0x02A8
#define POST_EVENT_RVA            0x00CBCA80

/* sqrtf would need the C library, and so does the header that declares this instruction */
typedef union __declspec(intrin_type) __declspec(align(16)) __m128 { float m128_f32[4]; } __m128;
__m128 _mm_sqrt_ss(__m128);
#pragma intrinsic(_mm_sqrt_ss)
static float Length(const FVec* v)
{
    __m128 sum = { { v->x * v->x + v->y * v->y + v->z * v->z, 0.0f, 0.0f, 0.0f } };
    return _mm_sqrt_ss(sum).m128_f32[0];
}

// A node of the hero's tree, or NULL when it is missing or not of the expected class.
static BYTE* AnimNode(const BYTE* hero, int offset, const char* wanted, uintptr_t size)
{
    BYTE* node = *(BYTE* const*)(hero + offset);
    char cls[32];
    return Readable(node, size) && ObjName(*(void**)(node + UOBJECT_CLASS_OFF), cls, sizeof(cls)) && StrEq(cls, wanted) ? node : NULL;
}

static BYTE* SlotNode(const BYTE* hero, int offset) { return AnimNode(hero, offset, "OLAnimNodeSlot", 0x168); }

// The sequence a slot is playing, or NULL.
static BYTE* SlotSequence(const BYTE* slot)
{
    if (!slot || !(*(const DWORD*)(slot + SLOT_FLAGS_OFF) & 1)) return NULL;
    CoopTArray children = *(const CoopTArray*)(slot + NODE_CHILDREN_OFF);
    int i = *(const int*)(slot + SLOT_CHILD_OFF);
    if (i <= 0 || i >= children.Num || children.Num > 64 || !Readable(children.Data, (uintptr_t)children.Num * 0x20)) return NULL;
    BYTE* seq = *(BYTE**)((BYTE*)children.Data + i * 0x20 + 8);
    return Readable(seq, SEQ_SIZE) ? seq : NULL;
}

static int ActiveChild(const BYTE* hero, int offset, int count)
{
    const BYTE* node = AnimNode(hero, offset, "AnimNodeBlendList", 0x160);
    int i = node ? *(const int*)(node + LIST_ACTIVE_OFF) : 0;
    return i > 0 && i < count ? i : 0;
}

static void ReadPose(const BYTE* hero, CoopPlayerState* out)
{
    CoopPose* pose = &out->pose;
    BYTE mode = hero[OLPAWN_LOCOMOTION_OFF], camcorder = hero[HERO_CAMCORDER_OFF];
    pose->mode = mode < 64 ? mode : 0;
    /* water is worked out by the puppet itself, from where it stands */
    if (hero[HERO_FORCED_STYLE_OFF])                                     pose->style = hero[HERO_FORCED_STYLE_OFF] & 7;
    else if (*(const DWORD*)(hero + HERO_FLAGS2_OFF) & HERO_LIMPING)     pose->style = 2;
    else if (*(const DWORD*)(hero + HERO_FLAGS2_OFF) & HERO_HOBBLING)    pose->style = 3;
    else if (*(const DWORD*)(hero + HERO_FLAGS3_OFF) & HERO_YOUNG)       pose->style = 4;
    if (mode == 16 || mode == 17) {
        pose->crawl = ActiveChild(hero, HERO_NODES_OFF + NODES_CRAWL_MODE, 4);
        pose->turn  = ActiveChild(hero, HERO_NODES_OFF + NODES_CRAWL_TURN, 3);
    }
    float lean = *(const float*)(hero + HERO_LEAN_OFF), hobble = *(const float*)(hero + HERO_HOBBLE_OFF);
    if (lean >= -1.0f && lean <= 1.0f)    pose->lean = (int)(lean * 15.0f);
    if (hobble >= 0.0f && hobble <= 1.0f) pose->hobble = (unsigned)(hobble * 15.0f);
    const BYTE* seq = SlotSequence(SlotNode(hero, OLPAWN_BODY_SLOT_OFF));
    if (seq) {
        const uintptr_t* names = (const uintptr_t*)(hero + HERO_ANIM_NAMES_OFF);
        uintptr_t name = *(const uintptr_t*)(seq + NODE_SEQ_NAME_OFF);
        for (int i = 0; name && i < HERO_ANIM_NAMES; i++)
            if (names[i] == name) { pose->anim = i + 1; break; }
        pose->loop = *(const DWORD*)(seq + SEQ_FLAGS_OFF) >> 1 & 1;
    }
    if (camcorder == 1 || camcorder == 4) out->flags |= COOP_FLAG_CAMCORDER;
    if (mode) memcpy(out->vel, hero + OLPAWN_REAL_VELOCITY_OFF, sizeof(out->vel));
}

// Modes whose animation nodes would read the puppet's missing controller, door or wardrobe.
// `loop` is played over the whole body instead.
static int SafeMode(int mode, const char** loop)
{
    *loop = NULL;
    switch (mode) {
    case 4:  *loop = "player_ledge_idle";       return 0;    /* hanging from a ledge */
    case 20: *loop = "player_barrel_peek_idle"; return 0;    /* in a barrel */
    case 25: *loop = "Player_raft_Idle";        return 0;    /* on the raft */
    case 29: *loop = "player_inventory_idle";   return 0;    /* looking through the inventory */
    case 22: return 21;                                      /* peeking out of a wardrobe: standing in it */
    case 7: case 9: case 26: return 0;                       /* door ajar, cutscene, walking with someone */
    default: return mode >= 0 && mode <= 32 ? mode : 0;
    }
}

// The FName of a sequence the tree already uses, 0 if there is none with that name.
static uintptr_t TreeAnimName(const BYTE* hero, const char* wanted)
{
    const BYTE* mesh = *(const BYTE* const*)(hero + HERO_MESH_OFF);
    CoopTArray nodes;
    char name[64];
    if (!Readable(mesh, MESH_TICK_ARRAY_OFF + 16) || !ReadArray(mesh + MESH_TICK_ARRAY_OFF, 4096, &nodes)) return 0;
    for (int i = 0; i < nodes.Num; i++) {
        const BYTE* n = (const BYTE*)nodes.Data[i];
        if (!Readable(n, SEQ_SIZE) || !ObjName(*(void* const*)(n + UOBJECT_CLASS_OFF), name, sizeof(name)) || !StrEq(name, "AnimNodeSequence")) continue;
        if (NameByIndex(*(const int*)(n + NODE_SEQ_NAME_OFF), name, sizeof(name)) && StrEq(name, wanted))
            return *(const uintptr_t*)(n + NODE_SEQ_NAME_OFF);
    }
    return 0;
}

static void PlayOnPuppet(BYTE* puppet, uintptr_t name, int loop)
{
    static const int kSlots[2] = { OLPAWN_BODY_SLOT_OFF, HERO_SHADOW_SLOT_OFF };
    for (int i = 0; i < 2; i++) {
        BYTE* slot = SlotNode(puppet, kSlots[i]);
        if (!slot) continue;
        if (!name) { ((fn_StopCustomAnim)(g_moduleBase + STOP_CUSTOM_ANIM_RVA))(slot, 0.2f); continue; }
        ((fn_PlayCustomAnim)(g_moduleBase + PLAY_CUSTOM_ANIM_RVA))(slot, name, 1.0f, 0.2f, 0.2f, loop, 1, 0.0f, 0.0f);
        BYTE* seq = SlotSequence(slot);
        /* the sender's position already includes the move, so the body must not travel as well */
        if (seq) for (int k = 0; k < 6; k++) seq[SEQ_ROOT_OPTIONS_OFF + k] = 1;
    }
}

// The swimming nodes take their direction from Acceleration, which the game clears on a hero
// without a controller. Without this flag they use Velocity, like the walking ones.
static void SwimByVelocity(BYTE* puppet)
{
    static const int kMeshes[2] = { HERO_MESH_OFF, HERO_SHADOW_MESH_OFF };
    CoopTArray nodes;
    char cls[64];
    for (int m = 0; m < 2; m++) {
        const BYTE* mesh = *(const BYTE* const*)(puppet + kMeshes[m]);
        if (!Readable(mesh, MESH_TICK_ARRAY_OFF + 16) || !ReadArray(mesh + MESH_TICK_ARRAY_OFF, 4096, &nodes)) continue;
        for (int i = 0; i < nodes.Num; i++) {
            BYTE* n = (BYTE*)nodes.Data[i];
            if (Readable(n, DIRECTION_FLAGS_OFF + 4) && ObjName(*(void**)(n + UOBJECT_CLASS_OFF), cls, sizeof(cls)) &&
                StrEq(cls, "OLAnimBlendDirectional")) *(DWORD*)(n + DIRECTION_FLAGS_OFF) &= ~DIRECTION_BY_ACCEL;
        }
    }
}

static void SelectChild(BYTE* puppet, int offset, int child)
{
    static const int kTrees[2] = { HERO_NODES_OFF, HERO_SHADOW_NODES_OFF };
    for (int i = 0; i < 2; i++) {
        BYTE* node = AnimNode(puppet, kTrees[i] + offset, "AnimNodeBlendList", 0x160);
        if (node && *(int*)(node + LIST_ACTIVE_OFF) != child && child < *(int*)(node + NODE_CHILDREN_OFF + 8))
            (*(fn_SetActiveChild*)(*(BYTE**)node + SET_ACTIVE_CHILD_VTBL))(node, child, 0.2f);
    }
}

static void ShowCamcorder(BYTE* puppet, int raised)
{
    BYTE* mesh = *(BYTE**)(puppet + HERO_CAMERA_MESH_OFF);
    BYTE* light = *(BYTE**)(puppet + HERO_SCREEN_LIGHT_OFF);
    puppet[HERO_CAMCORDER_OFF] = (BYTE)raised;
    if (Readable(mesh, COMP_FLAGS_OFF + 4) && !(*(DWORD*)(mesh + COMP_FLAGS_OFF) & 4) != raised)
        (*(fn_SetHidden*)(*(BYTE**)mesh + SET_HIDDEN_VTBL))(mesh, !raised);
    if (Readable(light, LIGHT_FLAGS_OFF + 4) && (*(DWORD*)(light + LIGHT_FLAGS_OFF) >> 4 & 1) != (DWORD)raised) {
        *(DWORD*)(light + LIGHT_FLAGS_OFF) ^= 0x10;
        ((fn_Reattach)(g_moduleBase + REATTACH_RVA))(light);
    }
}

// The head is a separate mesh hanging on the head bone, so looking up and down turns only that.
static void TiltHead(BYTE* puppet, int pitch)
{
    const BYTE* body = *(const BYTE* const*)(puppet + HERO_MESH_OFF);
    const BYTE* head = *(const BYTE* const*)(puppet + HERO_HEADMESH_OFF);
    if (!Readable(body, MESH_ATTACHMENTS_OFF + 16)) return;
    CoopTArray list = *(const CoopTArray*)(body + MESH_ATTACHMENTS_OFF);
    if (list.Num <= 0 || list.Num > 64 || !Readable(list.Data, (uintptr_t)list.Num * 0x34)) return;
    for (int i = 0; i < list.Num; i++) {
        BYTE* a = (BYTE*)list.Data + i * 0x34;
        if (*(const BYTE**)a == head) ((FRot*)(a + 0x1C))->yaw = pitch;   /* the head bone nods around its z axis */
    }
}

// The hero's own footsteps need a controller, so a step is played for each stride covered.
// shortcut: always the default ground sound; set the material switch if that stands out.
static int FootstepSound(BYTE* puppet, int run)
{
    BYTE* engine = *(BYTE**)(g_moduleBase + GENGINE_RVA);
    void* event = *(void**)(puppet + (run ? OLPAWN_STEP_RUN_OFF : OLPAWN_STEP_WALK_OFF));
    if (!Readable(engine, GENGINE_CLIENT_OFF + 8) || !Readable(event, UOBJECT_CLASS_OFF + 8)) return 0;
    BYTE* client = *(BYTE**)(engine + GENGINE_CLIENT_OFF);
    if (!Readable(client, 8)) return 0;
    BYTE* device = (*(fn_AudioDevice*)(*(BYTE**)client + AUDIO_DEVICE_VTBL))(client);
    if (!device) return 0;                                   /* -nosound */
    return (int)((fn_PostEvent)(g_moduleBase + POST_EVENT_RVA))(device, event, puppet, NULL, 0, NULL, NULL, 0, 1);
}

// What each puppet was last told to show.
static struct { BYTE* puppet; int shown, swims; float walked; FVec at; } g_shown[COOP_MAX_PLAYERS + 1];

// Call for every new puppet: it may sit at the address of one that is gone.
static void ForgetPose(const BYTE* puppet)
{
    for (int k = 0; k <= COOP_MAX_PLAYERS; k++) if (g_shown[k].puppet == puppet) g_shown[k].puppet = NULL;
}

// A place in g_shown that no present player uses. There is always one: it has more places than players.
static int FreeShown(void)
{
    for (int k = 0, i; ; k++) {
        for (i = 0; i < COOP_MAX_PLAYERS && (!g_shown[k].puppet || g_game.puppets[i] != g_shown[k].puppet); i++) {}
        if (i == COOP_MAX_PLAYERS) return k;
    }
}

// Call after AnimatePuppet, which has set the walking part. `s` may come from the network;
// the caller has checked its floats.
static void ApplyPose(BYTE* puppet, const CoopPlayerState* s)
{
    const char* loopName;
    int k = 0, anim = s->pose.anim <= HERO_ANIM_NAMES ? s->pose.anim : 0;
    int mode = SafeMode(s->pose.mode, &loopName);
    FVec vel = *(const FVec*)s->vel;

    while (k <= COOP_MAX_PLAYERS && g_shown[k].puppet != puppet) k++;   /* one more than players: the test's puppet */
    if (k > COOP_MAX_PLAYERS) {
        k = FreeShown();
        g_shown[k].puppet = puppet; g_shown[k].shown = 0; g_shown[k].swims = 0; g_shown[k].walked = 0.0f;
        g_shown[k].at = *(const FVec*)s->pos;
    }

    if (mode == 28 && !g_shown[k].swims) { g_shown[k].swims = 1; SwimByVelocity(puppet); }
    puppet[OLPAWN_LOCOMOTION_OFF] = (BYTE)mode;
    puppet[HERO_FORCED_STYLE_OFF] = s->pose.style <= 4 ? s->pose.style : 0;
    *(float*)(puppet + HERO_LEAN_OFF) = s->pose.lean < -15 ? -1.0f : (float)s->pose.lean / 15.0f;
    *(float*)(puppet + HERO_HOBBLE_OFF) = (float)s->pose.hobble / 15.0f;

    if (!mode) vel.z = 0.0f;                                 /* walk and run blend by the full length */
    float speed = Length(&vel);
    FVec dir = { 0.0f, 0.0f, 0.0f };
    if (speed > 1.0f) { dir.x = vel.x / speed; dir.y = vel.y / speed; dir.z = vel.z / speed; }
    *(FVec*)(puppet + ACTOR_VELOCITY_OFF) = vel;
    *(FVec*)(puppet + HERO_MOVE_DIRECTION_OFF) = dir;
    *(float*)(puppet + PAWN_GROUND_SPEED_OFF) = speed;       /* the crawl's step rate */
    *(float*)(puppet + PAWN_SPEED_MODIFIER_OFF) = 1.0f;
    __declspec(align(16)) float axes[16];
    static const FVec zero = { 0.0f, 0.0f, 0.0f };
    ((fn_RotationMatrix)(g_moduleBase + ROTATION_MATRIX_RVA))(axes, (const FRot*)(puppet + ACTOR_ROTATION_OFF), &zero);
    memcpy(puppet + OLPAWN_FORWARD_OFF, axes, sizeof(FVec));
    memcpy(puppet + OLPAWN_RIGHT_OFF, axes + 4, sizeof(FVec));

    if (mode == 16 || mode == 17) {
        SelectChild(puppet, NODES_CRAWL_MODE, s->pose.crawl ? s->pose.crawl : mode - 16);
        SelectChild(puppet, NODES_CRAWL_TURN, s->pose.turn < 3 ? s->pose.turn : 0);
    }
    int show = anim ? anim | (int)s->pose.loop << 16 : loopName ? -(int)s->pose.mode : 0;
    if (show != g_shown[k].shown) {
        g_shown[k].shown = show;
        uintptr_t name = anim ? ((const uintptr_t*)(puppet + HERO_ANIM_NAMES_OFF))[anim - 1] : loopName ? TreeAnimName(puppet, loopName) : 0;
        PlayOnPuppet(puppet, name, anim ? s->pose.loop : 1);
    }
    ShowCamcorder(puppet, (s->flags & COOP_FLAG_CAMCORDER) != 0);
    /* half the angle: the neck does not bend along, and a gap opens at 45 degrees down */
    float pitch = (s->pitch > 180.0f ? s->pitch - 360.0f : s->pitch) * 0.5f;
    TiltHead(puppet, (int)((pitch > 30.0f ? 30.0f : pitch < -30.0f ? -30.0f : pitch) * (65536.0f / 360.0f)));

    FVec step = { s->pos[0] - g_shown[k].at.x, s->pos[1] - g_shown[k].at.y, 0.0f };
    g_shown[k].at = *(const FVec*)s->pos;
    float moved = Length(&step);
    if (mode || anim || moved > 100.0f) g_shown[k].walked = 0.0f;   /* 100 in one frame: moved by the game */
    else if ((g_shown[k].walked += moved) > 25.0f + 0.275f * speed) {   /* 80 units walking, 150 running */
        g_shown[k].walked = 0.0f;
        FootstepSound(puppet, speed > 325.0f);
    }
}

// ================= Test "anims" ==========================================================
// One copy: the puppet in front of the hero goes through every state, 1.3 s each.
#define ANIM_ID(offset) (((offset) - HERO_ANIM_NAMES_OFF) / 8 + 1)
static const struct { const char* name; BYTE mode; WORD anim; BYTE flags, style, crawl; signed char lean; short vy, vz, pitch; BYTE shot; } kAnimSteps[] = {
    { "look up",        0, 0, 0, 0, 0, 0,    0,   0,  45, 1 },
    { "look down",      0, 0, 0, 0, 0, 0,    0,   0, -45, 1 },
    { "camcorder",      0, 0, COOP_FLAG_CAMCORDER, 0, 0, 0, 0, 0, 0, 1 },
    { "camcorder walk", 0, 0, COOP_FLAG_CAMCORDER, 0, 0, 0, 200, 0, 0, 0 },
    { "limp",           0, 0, 0, 2, 0, 0,   87,   0,   0, 1 },
    { "hobble",         0, 0, 0, 3, 0, 0,  140,   0,   0, 1 },
    { "lean left",      0, 0, 0, 0, 0, -15,  0,   0,   0, 1 },
    { "crawl",         16, 0, 0, 0, 0, 0,   80,   0,   0, 1 },
    { "crawl still",   16, 0, 0, 0, 0, 0,    0,   0,   0, 0 },
    { "crawl still 2", 16, 0, 0, 0, 0, 0,    0,   0,   0, 1 },
    { "tunnel crawl",  17, 0, 0, 0, 1, 0,   50,   0,   0, 0 },
    { "fall",           1, 0, 0, 0, 0, 0,  100,-400,   0, 1 },
    { "fall crouched",  1, 0, COOP_FLAG_CROUCH, 0, 0, 0, 100, -400, 0, 0 },
    { "slope",         19, 0, 0, 0, 0, 0,  400,-100,   0, 1 },
    { "swim",          28, 0, 0, 0, 0, 0,  150,   0,   0, 1 },
    { "swim fast",     28, 0, 0, 0, 0, 0,  300,   0,   0, 1 },
    { "ladder",         3, 0, 0, 0, 0, 0,    0, 100,   0, 1 },
    { "squeeze",        6, 0, 0, 0, 0, 0,   50,   0,   0, 0 },
    { "ledge walk",     5, 0, 0, 0, 0, 0,   50,   0,   0, 0 },
    { "ledge hang",     4, 0, 0, 0, 0, 0,    0,   0,   0, 1 },
    { "vault",          2, ANIM_ID(0x9FD4), 0, 0, 0, 0, 300, 0, 0, 1 },
    { "climb",          2, ANIM_ID(0x9FFC), 0, 0, 0, 0, 0, 100, 0, 1 },
    { "jump",           2, ANIM_ID(0x9FC4), 0, 0, 0, 0, 300, 0, 0, 1 },
    { "slide under",    2, ANIM_ID(0xAC24), 0, 0, 0, 0, 300, 0, 0, 1 },
    { "barrel",        20, 0, 0, 0, 0, 0,    0,   0,   0, 0 },
    { "raft",          25, 0, 0, 0, 0, 0,    0,   0,   0, 0 },
    { "locker",         8, 0, 0, 0, 0, 0,    0,   0,   0, 0 },
    { "bed",           10, 0, 0, 0, 0, 0,    0,   0,   0, 0 },
    { "underwater",    24, 0, 0, 0, 0, 0,    0,   0,   0, 0 },
    { "stand again",    0, 0, 0, 0, 0, 0,    0,   0,   0, 1 },
};
#define ANIM_STEP_MS 1300

// Logs the pose as it would be sent, and which sequence the whole-body slot plays.
static void LogPose(const char* tag, const BYTE* pawn, const char* step, char* last)
{
    CoopPlayerState s;
    char name[64];
    Line l;
    l.n = 0;
    memset(&s, 0, sizeof(s));
    ReadPose(pawn, &s);
    put(&l, tag);              put(&l, step);
    put(&l, " mode=");         put_int(&l, s.pose.mode);
    put(&l, " style=");        put_int(&l, s.pose.style);
    put(&l, " crawl=");        put_int(&l, s.pose.crawl);
    put(&l, " turn=");         put_int(&l, s.pose.turn);
    put(&l, " lean=");         put_int(&l, s.pose.lean);
    put(&l, " hobble=");       put_int(&l, s.pose.hobble);
    put(&l, " camcorder=");    put_int(&l, s.flags >> 7);
    put(&l, " anim=");         put_int(&l, s.pose.anim);
    const BYTE* seq = SlotSequence(SlotNode(pawn, OLPAWN_BODY_SLOT_OFF));
    if (seq && NameByIndex(*(const int*)(seq + NODE_SEQ_NAME_OFF), name, sizeof(name))) { put(&l, " slot="); put(&l, name); }
    log_changed(&l, last);
}

static int AnimPair(void) { char role[8]; return GetEnvironmentVariableA("COOP_ROLE", role, sizeof(role)) != 0; }

// Two copies. The client's own hero is dropped, made to crouch, limp, raise the camcorder and
// crawl; the game reacts as it would in play, and the host logs what its puppet shows.
static void AnimPairTest(BYTE* hero, const FVec* at, DWORD ms)
{
    static char lastPose[LINE_MAX], lastAnim[LINE_MAX];
    static int phase = -1, shots = 0;
    const BYTE* shown = (const BYTE*)g_game.puppets[1];
    if (g_game.relay.is_host) {
        if (!ActorListed(World(), shown)) return;
        LogPose("[TEST] puppet shows", shown, "", lastPose);
        if (ms / 250 % 2 == 0) LogAnimations(shown, lastAnim);
        if (shots < 12 && ms > 2000u * (unsigned)shots) { shots++; TakeScreenshot(hero); }
        return;
    }
    int now = (int)(ms / 3000);
    if (now != phase) {
        phase = now;
        if (phase == 0) { FRot rot = { 0, 16384, 0 }; FVec up = *at; up.z += 250.0f; MovePuppet(hero, &up, &rot); hero[ACTOR_PHYSICS_OFF] = PHYS_FALLING; }
        if (phase == 1) *(DWORD*)(hero + HERO_FLAGS_OFF) |= HERO_FORCED_CROUCH;
        if (phase == 2) *(DWORD*)(hero + HERO_FLAGS_OFF) &= ~HERO_FORCED_CROUCH;
        if (phase == 3) *(DWORD*)(hero + HERO_FLAGS2_OFF) |= HERO_LIMPING;
        if (phase == 4) *(DWORD*)(hero + HERO_FLAGS2_OFF) &= ~HERO_LIMPING;
        if (phase == 5) hero[HERO_CAMCORDER_OFF] = 0;
        if (phase == 7) log_write("[TEST] anims: all steps shown");
    }
    if (phase == 4) hero[HERO_CAMCORDER_OFF] = 1;
    if (phase == 5) hero[OLPAWN_LOCOMOTION_OFF] = 16;
    LogPose("[TEST] hero", hero, "", lastPose);
}

static void AnimTest(BYTE* hero, BYTE* puppet, const FVec* at, DWORD elapsed)
{
    static char lastAnim[LINE_MAX], lastPose[LINE_MAX];
    static int begun = -1, logged = -1;
    int i = (int)(elapsed / ANIM_STEP_MS);
    if (i >= (int)(sizeof(kAnimSteps) / sizeof(kAnimSteps[0]))) {
        if (begun != 1000) { begun = 1000; log_write("[TEST] anims: all steps shown"); }
        return;
    }
    CoopPlayerState s;
    memset(&s, 0, sizeof(s));
    memcpy(s.pos, at, sizeof(s.pos));
    s.vel[1] = kAnimSteps[i].vy; s.vel[2] = kAnimSteps[i].vz;
    s.yaw = 90.0f; s.pitch = kAnimSteps[i].pitch;
    s.flags = kAnimSteps[i].flags;
    s.pose.mode = kAnimSteps[i].mode;   s.pose.anim = kAnimSteps[i].anim;
    s.pose.style = kAnimSteps[i].style; s.pose.crawl = kAnimSteps[i].crawl;
    s.pose.lean = kAnimSteps[i].lean;   s.pose.hobble = kAnimSteps[i].style == 3 ? 15 : 0;
    if (begun != i) {
        begun = i;
        Line l;
        l.n = 0;
        put(&l, "[TEST] anims: "); put(&l, kAnimSteps[i].name);
        if (!i) { put(&l, ", step sound id="); put_int(&l, FootstepSound(puppet, 0)); }
        log_line(&l);
    }
    GameMovePuppet(NULL, puppet, &s);
    if (elapsed % ANIM_STEP_MS < (s.pose.anim ? 350u : 900u) || logged == i) return;
    logged = i;
    LogAnimations(puppet, lastAnim);
    LogPose("[TEST] read back: ", puppet, kAnimSteps[i].name, lastPose);
    if (kAnimSteps[i].shot) TakeScreenshot(hero);
}
