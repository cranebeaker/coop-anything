#ifndef COOP_EVENTS_H
#define COOP_EVENTS_H

// World-event sync helpers for the Outlast 2 co-op layer (items, checkpoints, story triggers).
//
// New module, written 2026-12-19 (second chat). Compiles freestanding into the proxy DLL.
// It does NOT copy the GObjects / GNames / guarded-read helpers. It uses them with extern
// declarations from dinput8proxy.c (see EVENTS_CHAT2_NOTES.md for the exact symbols that
// must lose their `static`).
//
// Scope:
//   - registry: find the same object in another process by class + object name or by
//     index among live instances of that kind (same GObjects order on both processes).
//   - host detection stubs: poll a state field (offset must be verified on the game) and
//     latch ProcessEvent calls on checkpoint / story objects.
//   - client apply: write the verified state field, or queue an existing UFunction call
//     through the proxy's ProcessEvent replay path. No guessed function addresses.
//
// Event kinds match dinput8proxy.c g_syncEv[] and pc_ev (ev=):
//   0 door (existing), 1 item, 2 checkpoint, 3 story trigger.
//
// CoopWorldEvent fields used by this module:
//   kind     COOP_EV_*
//   actorId  index (0..255) among the live objects of this kind, in GObjects order
//   arg0     new state value (items: 1 = picked up / hidden), or 0 from ProcessEvent latch
//   arg1     reserved (0)
//   extra    reserved (0)

#include "coop_protocol.h"

#define COOP_EV_DOOR        0
#define COOP_EV_ITEM        1
#define COOP_EV_CHECKPOINT  2
#define COOP_EV_TRIGGER     3
#define COOP_EV_CUTSCENE    4 // comp327: cutscene control (host -> client start, ACK kind 4)

#define COOP_EVENTS_MAX_IDS 256

// ---- Registry ----

// Finds the object with index `index` among live objects of `kind` (class table below,
// GObjects order, Default__* skipped). Returns 0 when not found.
uintptr_t coop_reg_resolve(unsigned char kind, unsigned int index);

// Host side: returns the index of `obj` among live objects of `kind`, or -1.
int coop_reg_id_of(unsigned char kind, uintptr_t obj);

// Number of live objects of `kind` found in GObjects.
int coop_reg_count(unsigned char kind);

// ---- Role / setup ----

// role: 0 none, 1 host, 2 client (same values as g_coopRole).
void coop_events_set_role(int role);

// State field offset used to detect (host) and apply (client) events of `kind`.
// off = 0 (default) means "not verified on the game yet" -> that kind stays off.
void coop_events_set_offset(unsigned char kind, unsigned int off);

// 1 = allow the apply path to queue a ProcessEvent call (UFunction found by name in
// GObjects). Default 0: state field writes only.
void coop_events_set_call(int on);

// Host detection: call every ~300 ms after the engine tables are ready.
// Fills *ev (kind/actorId/arg0/arg1/extra/name) and returns 1 on one event, else 0.
// The caller sends it with coop_relay_send_event().
// comp326: now_ms = GetTickCount() (retry timing + map-load burst window).
// Kind 2/3 events carry the object name and are keyed kind+name (not the positional id).
int coop_events_host_poll(CoopWorldEvent* ev, unsigned long now_ms);

// comp326: host receives a client confirm (COOP_PKT_EVENT_ACK).
void coop_events_host_acked(const CoopEventAck* ack);

// comp326: client runtime thread: returns 1 and fills *out when a confirm is ready to send.
int coop_events_ack_step(CoopEventAck* out);

// comp327: cutscene playback (host sends start, client plays its own Kismet cutscene, acks).
unsigned long coop_events_cutscene_dur(const char* name);
void coop_events_cutscene_host_sent(const char* name, unsigned char serial, unsigned long now_ms, unsigned long dur_ms);
void coop_events_cutscene_recv(const CoopCutscene* cs);
void coop_events_cutscene_poll(unsigned long now_ms);
int coop_events_cutscene_active(void);

// comp81: host -> ask coop_events_host_poll to replay the taken-item list (late join).
void coop_events_request_resend(void);

// comp325: called from the proxy after a queued ProcessEvent replay completes (log-only [EVR] sum).
void coop_events_replay_done(void);

// Feed from Hook_ProcessEvent (host only does real work). Latches a fired checkpoint
// or story event object until the next host_poll. Returns the latched kind (1..3) or 0
// when the call is not a watched event. The caller uses the return value for the story gate
// (kind 3: block the host call while a connected player is far away).
int coop_events_on_process_event(void* pObject, void* pFunction);

// Client apply: called from coop_sink for COOP_PKT_WORLD_EVENT kinds 1..3.
// Returns 1 when a state write or a queued call was applied, 0 when skipped/failed.
int coop_events_apply(const CoopWorldEvent* ev);

// Probe console: paste one call `coop_events_console(buf);` into probe_console().
// Commands (same `name=value` style as mv= / ev=):
//   escan=<class substring | @kind[,<id>[,<n>]]>   list live objects of a class / kind with ids
//   estate=0xOBJ                      dump flags +0xF0.. and bytes +0x80..0x17F of one object
//   ediff=<label>                     snapshot watched objects; same label again logs diffs
//   ecall=0xOBJ,<fnname>              queue ProcessEvent(OBJ, UFunction named fnname)
//   eapply=<kind>,<id>,<arg0>,<arg1>,<extra*100>   run the client apply locally
//   eoff=<kind>,0xOFF                 set the state field offset for a kind (0 = off)
//   ecallon=<0|1>                     allow queued ProcessEvent calls in apply
void coop_events_console(const char* buf);

#endif // COOP_EVENTS_H
