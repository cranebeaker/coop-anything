#include "win_min.h"
#include "coop_auth.h"

typedef long NTSTATUS;
typedef unsigned char UCHAR;
typedef unsigned long ULONG;
__declspec(dllimport) NTSTATUS WINAPI BCryptOpenAlgorithmProvider(void** alg, const WORD* id, const WORD* provider, ULONG flags);
__declspec(dllimport) NTSTATUS WINAPI BCryptDeriveKeyPBKDF2(void* alg, const UCHAR* password, ULONG passwordLen, const UCHAR* salt, ULONG saltLen, unsigned long long rounds, UCHAR* key, ULONG keyLen, ULONG flags);
__declspec(dllimport) NTSTATUS WINAPI BCryptCreateHash(void* alg, void** hash, UCHAR* object, ULONG objectLen, const UCHAR* secret, ULONG secretLen, ULONG flags);
__declspec(dllimport) NTSTATUS WINAPI BCryptHashData(void* hash, const UCHAR* data, ULONG len, ULONG flags);
__declspec(dllimport) NTSTATUS WINAPI BCryptFinishHash(void* hash, UCHAR* out, ULONG len, ULONG flags);
__declspec(dllimport) NTSTATUS WINAPI BCryptDestroyHash(void* hash);
__declspec(dllimport) NTSTATUS WINAPI BCryptGenRandom(void* alg, UCHAR* out, ULONG len, ULONG flags);

#define HMAC_FLAG            8 // BCRYPT_ALG_HANDLE_HMAC_FLAG
#define USE_SYSTEM_GENERATOR 2 // BCRYPT_USE_SYSTEM_PREFERRED_RNG
#define KEY_ROUNDS           100000

// Opened once and kept until the process ends.
static void* hmac_sha256(void)
{
    static void* alg = NULL;
    static const WORD id[] = { 'S', 'H', 'A', '2', '5', '6', 0 };
    if (!alg && BCryptOpenAlgorithmProvider(&alg, id, NULL, HMAC_FLAG) < 0) alg = NULL;
    return alg;
}

int coop_auth_random(void* out, int len)
{
    return BCryptGenRandom(NULL, (UCHAR*)out, (ULONG)len, USE_SYSTEM_GENERATOR) < 0 ? -1 : 0;
}

int coop_auth_make_password(char* out, int len)
{
    static const char letters[] = "abcdefghjkmnpqrstuvwxyz23456789";
    enum { COUNT = sizeof(letters) - 1 };
    int n = 0;
    out[0] = '\0';
    if (len < 1 || len > COOP_PASSWORD_MAX) return -1;
    while (n < len) {
        UCHAR r;
        if (coop_auth_random(&r, 1) != 0) {
            out[0] = '\0';
            return -1;
        }
        if (r < 256 / COUNT * COUNT) out[n++] = letters[r % COUNT]; // the rest would favour the first letters
    }
    out[n] = '\0';
    return 0;
}

int coop_auth_key(const char* password, unsigned char key[COOP_KEY_SIZE])
{
    static const UCHAR salt[] = "outlast2-coop session password";
    ULONG len = 0;
    while (password[len]) len++;
    memset(key, 0, COOP_KEY_SIZE);
    if (len == 0) return 0;
    void* alg = hmac_sha256();
    return alg && BCryptDeriveKeyPBKDF2(alg, (const UCHAR*)password, len, salt, sizeof(salt) - 1,
                                        KEY_ROUNDS, key, COOP_KEY_SIZE, 0) >= 0 ? 0 : -1;
}

int coop_auth_mac(const unsigned char key[COOP_KEY_SIZE], const void* data, int len,
                  unsigned char out[COOP_PROOF_SIZE])
{
    void* alg = hmac_sha256();
    void* hash = NULL;
    UCHAR full[32];
    if (!alg || BCryptCreateHash(alg, &hash, NULL, 0, key, COOP_KEY_SIZE, 0) < 0) return -1;
    int ok = BCryptHashData(hash, (const UCHAR*)data, (ULONG)len, 0) >= 0 &&
             BCryptFinishHash(hash, full, sizeof(full), 0) >= 0;
    BCryptDestroyHash(hash);
    if (!ok) return -1;
    memcpy(out, full, COOP_PROOF_SIZE);
    return 0;
}
