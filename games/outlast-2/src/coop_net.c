#include "win_min.h"
#include "coop_net.h"

// ================= Minimal winsock declarations (no CRT/SDK headers) =================

typedef unsigned long long COOP_SOCKET;

#define COOP_AF_INET      2
#define COOP_SOCK_DGRAM   2
#define COOP_IPPROTO_UDP  17
#define COOP_FIONBIO      ((long)0x8004667E)
#define COOP_WSAEMSGSIZE  10040 // datagram larger than the buffer
#define COOP_WSAECONNRESET 10054 // an earlier send hit a closed port
#define COOP_WSA_VERSION  0x0202 // MAKEWORD(2, 2)

struct coop_sockaddr_in {
    short          sin_family;
    unsigned short sin_port;   // network order
    unsigned int   sin_addr;   // network order
    char           sin_zero[8];
};

__declspec(dllimport) int WSAStartup(unsigned short wVersionRequested, void* lpWSAData);
__declspec(dllimport) int WSACleanup(void);
__declspec(dllimport) COOP_SOCKET socket(int af, int type, int protocol);
__declspec(dllimport) int bind(COOP_SOCKET s, const void* name, int namelen);
__declspec(dllimport) int getsockname(COOP_SOCKET s, void* name, int* namelen);
__declspec(dllimport) int sendto(COOP_SOCKET s, const char* buf, int len, int flags, const void* to, int tolen);
__declspec(dllimport) int recvfrom(COOP_SOCKET s, char* buf, int len, int flags, void* from, int* fromlen);
__declspec(dllimport) int closesocket(COOP_SOCKET s);
__declspec(dllimport) int ioctlsocket(COOP_SOCKET s, long cmd, unsigned long* argp);
__declspec(dllimport) int WSAGetLastError(void);
__declspec(dllimport) unsigned short htons(unsigned short hostshort);
__declspec(dllimport) unsigned short ntohs(unsigned short netshort);

__declspec(dllimport) int gethostname(char* name, int namelen);
__declspec(dllimport) struct coop_hostent* gethostbyname(const char* name);

struct coop_hostent {
    char*  h_name;
    char** h_aliases;
    short  h_addrtype;
    short  h_length;
    const unsigned char* const* h_addr_list; // network order, NULL at the end
};

// WSADATA is ~400 bytes; a 512-byte scratch buffer is safe.
static unsigned char g_wsaData[512];

static struct coop_sockaddr_in make_addr(const CoopNetAddress* a)
{
    struct coop_sockaddr_in sa;
    sa.sin_family = COOP_AF_INET;
    sa.sin_port = htons(a->port);
    sa.sin_addr = a->ip;
    for (int i = 0; i < 8; i++) sa.sin_zero[i] = 0;
    return sa;
}

int coop_net_init(void)
{
    return WSAStartup(COOP_WSA_VERSION, g_wsaData) == 0 ? 0 : -1;
}

void coop_net_shutdown(void)
{
    WSACleanup();
}

unsigned long long coop_net_open(unsigned int bind_ip, unsigned short bind_port)
{
    COOP_SOCKET s = socket(COOP_AF_INET, COOP_SOCK_DGRAM, COOP_IPPROTO_UDP);
    if (s == COOP_NET_INVALID_SOCKET)
        return COOP_NET_INVALID_SOCKET;

    CoopNetAddress local = { bind_ip, bind_port };
    struct coop_sockaddr_in sa = make_addr(&local);
    unsigned long nonblocking = 1; // a blocking receive would stall the game thread
    if (ioctlsocket(s, COOP_FIONBIO, &nonblocking) != 0 || bind(s, &sa, (int)sizeof(sa)) != 0) {
        closesocket(s);
        return COOP_NET_INVALID_SOCKET;
    }
    return (unsigned long long)s;
}

void coop_net_close(unsigned long long sock)
{
    if (sock != COOP_NET_INVALID_SOCKET)
        closesocket((COOP_SOCKET)sock);
}

int coop_net_send(unsigned long long sock, const void* data, int len, const CoopNetAddress* to)
{
    if (!data || len <= 0 || !to)
        return -1;
    struct coop_sockaddr_in sa = make_addr(to);
    return sendto((COOP_SOCKET)sock, (const char*)data, len, 0, &sa, (int)sizeof(sa));
}

int coop_net_recv(unsigned long long sock, void* buf, int cap, CoopNetAddress* from)
{
    if (!buf || cap <= 0)
        return COOP_NET_EMPTY;

    struct coop_sockaddr_in sa;
    int sa_len = (int)sizeof(sa);
    int n = recvfrom((COOP_SOCKET)sock, (char*)buf, cap, 0, &sa, &sa_len);
    if (n < 0) {
        int err = WSAGetLastError();
        return err == COOP_WSAEMSGSIZE || err == COOP_WSAECONNRESET ? COOP_NET_SKIPPED : COOP_NET_EMPTY;
    }

    if (from) {
        from->ip = sa.sin_addr;
        from->port = ntohs(sa.sin_port);
    }
    return n;
}

int coop_net_local_port(unsigned long long sock, unsigned short* out_port)
{
    if (!out_port)
        return -1;
    struct coop_sockaddr_in sa;
    int sa_len = (int)sizeof(sa);
    if (getsockname((COOP_SOCKET)sock, &sa, &sa_len) != 0)
        return -1;
    *out_port = ntohs(sa.sin_port);
    return 0;
}

static void write_address(char* out, const unsigned char* ip)
{
    for (int i = 0; i < 4; i++) {
        if (ip[i] >= 100) *out++ = (char)('0' + ip[i] / 100);
        if (ip[i] >= 10) *out++ = (char)('0' + ip[i] / 10 % 10);
        *out++ = (char)('0' + ip[i] % 10);
        *out++ = i < 3 ? '.' : '\0';
    }
}

int coop_net_pick_addresses(const unsigned char* const* list, char out[][16], int cap)
{
    int count = 0;
    for (int want_vpn = 1; want_vpn >= 0; want_vpn--) {
        for (int i = 0; list[i] && count < cap; i++) {
            const unsigned char* ip = list[i];
            int vpn = ip[0] == 26 || (ip[0] == 100 && ip[1] >= 64 && ip[1] <= 127);
            if (vpn != want_vpn || ip[0] == 127 || (ip[0] == 169 && ip[1] == 254)) continue;
            write_address(out[count++], ip);
        }
    }
    return count;
}

int coop_net_local_addresses(char out[][16], int cap)
{
    char name[256];
    int count = 0;
    if (coop_net_init() != 0) return 0; // counted by Windows: does not disturb a running session
    if (gethostname(name, sizeof(name)) == 0) {
        const struct coop_hostent* host = gethostbyname(name);
        if (host && host->h_addrtype == COOP_AF_INET) count = coop_net_pick_addresses(host->h_addr_list, out, cap);
    }
    coop_net_shutdown();
    return count;
}
