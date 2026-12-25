// A proxy between one client and the host that drops, repeats, delays and reorders packets.
// Needs test_util.h and coop_game.h first.

#define LOOPBACK_IP 0x0100007Fu

static unsigned int g_clock, g_rng;

static unsigned int rnd(unsigned int n)
{
    g_rng = g_rng * 1664525u + 1013904223u;
    return (g_rng >> 8) % n;
}

typedef struct Held { int used, len, to_host; unsigned int due; unsigned char data[COOP_PACKET_MAX]; } Held;
typedef struct Proxy {
    unsigned long long near_sock, far_sock; // near = the client talks to it
    CoopNetAddress client;
    int waiting; // at most this many are used: spares most of the search
    Held held[1024];
} Proxy;

static CoopNetAddress g_host_addr;
static unsigned int g_drop, g_dup, g_delay; // percent, percent, up to ms
static unsigned int g_dropped, g_doubled, g_overflow;

static void hold(Proxy* p, const void* data, int len, int to_host)
{
    if (rnd(100) < g_drop) { g_dropped++; return; }
    int copies = rnd(100) < g_dup ? 2 : 1;
    g_doubled += copies - 1;
    for (int i = 0; i < 1024 && copies; i++) {
        Held* h = &p->held[i];
        if (h->used) continue;
        h->used = 1;
        p->waiting++;
        h->len = len;
        h->to_host = to_host;
        h->due = g_clock + (g_delay ? rnd(g_delay) : 0);
        memcpy(h->data, data, (size_t)len);
        copies--;
    }
    g_overflow += copies;
}

// Call every frame. cut = nothing gets through, what is on its way included.
static void run_proxy(Proxy* p, int cut)
{
    unsigned char buf[COOP_PACKET_MAX];
    CoopNetAddress from;
    int n;
    while ((n = coop_net_recv(p->near_sock, buf, sizeof(buf), &from)) != COOP_NET_EMPTY)
        if (n > 0) { p->client = from; hold(p, buf, n, 1); }
    while ((n = coop_net_recv(p->far_sock, buf, sizeof(buf), &from)) != COOP_NET_EMPTY)
        if (n > 0) hold(p, buf, n, 0);
    for (int i = 0, left = p->waiting; i < 1024 && left; i++) {
        Held* h = &p->held[i];
        if (!h->used) continue;
        left--;
        if ((int)(g_clock - h->due) < 0) continue;
        if (cut) ;
        else if (h->to_host) coop_net_send(p->far_sock, h->data, h->len, &g_host_addr);
        else coop_net_send(p->near_sock, h->data, h->len, &p->client);
        h->used = 0;
        p->waiting--;
    }
}

static void open_proxy(Proxy* p)
{
    memset(p, 0, sizeof(*p));
    p->near_sock = coop_net_open(LOOPBACK_IP, 0);
    p->far_sock = coop_net_open(LOOPBACK_IP, 0);
}

static void close_proxy(Proxy* p)
{
    coop_net_close(p->near_sock);
    coop_net_close(p->far_sock);
}
