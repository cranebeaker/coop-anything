#ifndef COOP_NET_H
#define COOP_NET_H

// UDP transport for the Outlast 2 co-op relay layer (Phase 3 prep).
// Freestanding-friendly: implemented against ws2_32 imports declared in
// coop_net.c (no CRT headers needed).

typedef struct CoopNetAddress {
    unsigned int   ip;   // network byte order (127.0.0.1 = 0x0100007F)
    unsigned short port; // host byte order
} CoopNetAddress;

#define COOP_NET_INVALID_SOCKET (~(unsigned long long)0)

static __inline int coop_net_same_addr(const CoopNetAddress* a, const CoopNetAddress* b)
{
    return a->ip == b->ip && a->port == b->port;
}

// Returns 0 on success, negative on failure.
int coop_net_init(void);
void coop_net_shutdown(void);

// Opens a non-blocking UDP socket bound to bind_ip (0 = every adapter) and
// bind_port (0 = ephemeral).
// Returns socket handle or COOP_NET_INVALID_SOCKET.
unsigned long long coop_net_open(unsigned int bind_ip, unsigned short bind_port);
void coop_net_close(unsigned long long sock);

// Sends len bytes to address. Returns bytes sent or -1.
int coop_net_send(unsigned long long sock, const void* data, int len, const CoopNetAddress* to);

#define COOP_NET_EMPTY   (-1) // nothing queued (or the socket is unusable)
#define COOP_NET_SKIPPED (-2) // one bad datagram was discarded, more may be queued

// Receives one datagram of up to cap bytes without waiting. Fills from (if non-null).
// Returns bytes received, COOP_NET_EMPTY or COOP_NET_SKIPPED.
int coop_net_recv(unsigned long long sock, void* buf, int cap, CoopNetAddress* from);

// Reports the bound local port (host byte order). Returns 0 on success.
int coop_net_local_port(unsigned long long sock, unsigned short* out_port);

// This PC's IPv4 addresses as text, VPNs (26.*, 100.64.* to 100.127.*) first, without 127.* and
// 169.254.*. Returns the count, 0 on failure. Works before coop_net_init.
int coop_net_local_addresses(char out[][16], int cap);

// The choosing and sorting part of it. list: 4 bytes per address, NULL at the end.
int coop_net_pick_addresses(const unsigned char* const* list, char out[][16], int cap);

#endif // COOP_NET_H
