// Loopback test for the co-op UDP transport (no game needed).
// Proves packet flow over UDP loopback: self send/receive, two-socket
// client->host delivery with source address, non-blocking
// receive, and recovery from bad datagrams.
//
// Freestanding (no CRT): built with /NODEFAULTLIB like the proxy DLL.
// Build + run: games/outlast-2/tests/run.bat

#include "test_util.h"
#include "coop_protocol.h"
#include "coop_net.h"

int _fltused = 0;


static int bytes_equal(const void* a, const void* b, unsigned long long n)
{
    const unsigned char* pa = (const unsigned char*)a;
    const unsigned char* pb = (const unsigned char*)b;
    while (n--) {
        if (*pa++ != *pb++) return 0;
    }
    return 1;
}

#define LOOPBACK_IP 0x0100007Fu // 127.0.0.1, network order

static void fill_state(CoopPlayerState* s, unsigned int seq)
{
    s->hdr.magic = COOP_MAGIC;
    s->hdr.version = COOP_PROTO_VERSION;
    s->hdr.type = COOP_PKT_PLAYER_STATE;
    s->hdr.seq = seq;
    s->slot = 2;
    s->flags = COOP_FLAG_CROUCH;
    s->misc = COOP_MISC_MIC;
    s->stamina = 55;
    s->pos[0] = 3.5f;
    s->pos[1] = 4.25f;
    s->pos[2] = -7.0f;
    s->vel[0] = 0.0f;
    s->vel[1] = 0.0f;
    s->vel[2] = 1.75f;
    s->yaw = 180.0f;
    s->pitch = 5.0f;
}

static int recv_wait(unsigned long long sock, void* buf, int cap, CoopNetAddress* from)
{
    int n = COOP_NET_EMPTY;
    for (int i = 0; i < 200 && n == COOP_NET_EMPTY; i++) {
        n = coop_net_recv(sock, buf, cap, from);
        if (n == COOP_NET_EMPTY) Sleep(5);
    }
    return n;
}

static void test_self_roundtrip(void)
{
    unsigned long long sock = coop_net_open(LOOPBACK_IP, 0);
    CHECK(sock != COOP_NET_INVALID_SOCKET);
    if (sock == COOP_NET_INVALID_SOCKET) return;

    unsigned short port = 0;
    CHECK(coop_net_local_port(sock, &port) == 0);
    CHECK(port != 0);

    CoopNetAddress to;
    to.ip = LOOPBACK_IP;
    to.port = port;

    CoopPlayerState pkt;
    fill_state(&pkt, 1);

    int sent = coop_net_send(sock, &pkt, (int)sizeof(pkt), &to);
    CHECK(sent == (int)sizeof(pkt));

    unsigned char buf[128];
    CoopNetAddress from;
    int n = recv_wait(sock, buf, (int)sizeof(buf), &from);
    CHECK(n == (int)sizeof(pkt));
    CHECK(bytes_equal(buf, &pkt, sizeof(pkt)));
    CHECK(from.port == port);
    CHECK(from.ip == LOOPBACK_IP);

    coop_net_close(sock);
}

static void test_two_socket_delivery(void)
{
    unsigned long long rx = coop_net_open(LOOPBACK_IP, 0);
    unsigned long long tx = coop_net_open(LOOPBACK_IP, 0);
    CHECK(rx != COOP_NET_INVALID_SOCKET);
    CHECK(tx != COOP_NET_INVALID_SOCKET);
    if (rx == COOP_NET_INVALID_SOCKET || tx == COOP_NET_INVALID_SOCKET) {
        coop_net_close(rx);
        coop_net_close(tx);
        return;
    }

    unsigned short rx_port = 0, tx_port = 0;
    CHECK(coop_net_local_port(rx, &rx_port) == 0);
    CHECK(coop_net_local_port(tx, &tx_port) == 0);
    CHECK(rx_port != 0 && tx_port != 0);
    CHECK(rx_port != tx_port);

    CoopNetAddress to;
    to.ip = LOOPBACK_IP;
    to.port = rx_port;

    CoopPlayerState pkt;
    fill_state(&pkt, 4242);
    int sent = coop_net_send(tx, &pkt, (int)sizeof(pkt), &to);
    CHECK(sent == (int)sizeof(pkt));

    unsigned char buf[128];
    CoopNetAddress from;
    int n = recv_wait(rx, buf, (int)sizeof(buf), &from);
    CHECK(n == (int)sizeof(pkt));
    CHECK(bytes_equal(buf, &pkt, sizeof(pkt)));
    CHECK(from.port == tx_port); // source is the sender's bound port
    CHECK(from.ip == LOOPBACK_IP);

    coop_net_close(rx);
    coop_net_close(tx);
}

static void test_empty_returns_at_once(void)
{
    unsigned long long sock = coop_net_open(LOOPBACK_IP, 0);
    CHECK(sock != COOP_NET_INVALID_SOCKET);
    unsigned char buf[64];
    DWORD start = GetTickCount();
    for (int i = 0; i < 500; i++)
        CHECK(coop_net_recv(sock, buf, (int)sizeof(buf), NULL) == COOP_NET_EMPTY);
    CHECK(GetTickCount() - start < 250); // a 1 ms wait per call would take 500 ms or more
    coop_net_close(sock);
}

// One bad datagram must not hide the good one behind it.
static void test_bad_datagrams_are_skipped(void)
{
    unsigned long long rx = coop_net_open(LOOPBACK_IP, 0), tx = coop_net_open(LOOPBACK_IP, 0), dead = coop_net_open(LOOPBACK_IP, 0);
    CoopNetAddress to = { LOOPBACK_IP, 0 }, gone = { LOOPBACK_IP, 0 };
    CHECK(coop_net_local_port(rx, &to.port) == 0);
    CHECK(coop_net_local_port(dead, &gone.port) == 0);
    coop_net_close(dead);

    unsigned char big[200], buf[128];
    memset(big, 0, sizeof(big));
    coop_net_send(rx, "x", 1, &gone);  // earns rx a "port closed" notice
    Sleep(20);
    CHECK(coop_net_send(tx, big, (int)sizeof(big), &to) == (int)sizeof(big));
    CHECK(coop_net_send(tx, "ok", 2, &to) == 2);
    Sleep(20);
    CHECK(coop_net_recv(rx, buf, (int)sizeof(buf), NULL) == COOP_NET_SKIPPED);
    CHECK(coop_net_recv(rx, buf, (int)sizeof(buf), NULL) == COOP_NET_SKIPPED);
    CHECK(coop_net_recv(rx, buf, (int)sizeof(buf), NULL) == 2);
    coop_net_close(rx);
    coop_net_close(tx);
}

void test_entry(void)
{
    CHECK(coop_net_init() == 0);
    RUN(test_self_roundtrip);
    RUN(test_two_socket_delivery);
    RUN(test_empty_returns_at_once);
    RUN(test_bad_datagrams_are_skipped);
    coop_net_shutdown();
    finish("outlast-2 coop UDP loopback tests");
}
