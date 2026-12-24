#ifndef COOP_AUTH_H
#define COOP_AUTH_H

// The session password, using Windows' own cryptography (bcrypt.dll).
//
// The host answers a JOIN with a challenge that is different for every address and every
// session; the client answers with HMAC-SHA256(key, challenge + its nonce), where key is
// PBKDF2(password). The password itself is never sent.
//
// Protects against: strangers joining, reading the password off the network, and using a
// recorded JOIN from another address or in a later session.
// Does NOT protect against: someone who can read the traffic guessing a short password offline
// (each guess is only slowed down), or someone who can also forge packets from a player's
// address, because nothing after the JOIN is encrypted or signed. It does not prove to the
// client who the host is. A VPN covers all three.

#define COOP_PASSWORD_MAX 63
#define COOP_KEY_SIZE     32
#define COOP_PROOF_SIZE   16

// All return 0 on success, -1 when Windows refuses.
int coop_auth_random(void* out, int len);
int coop_auth_key(const char* password, unsigned char key[COOP_KEY_SIZE]); // slow on purpose; "" = all zero
// A password that is easy to read aloud and type: `len` (1 to COOP_PASSWORD_MAX) lower-case letters
// and digits without 0 o 1 l i, then the final 0. On failure out is "".
int coop_auth_make_password(char* out, int len);
int coop_auth_mac(const unsigned char key[COOP_KEY_SIZE], const void* data, int len,
                  unsigned char out[COOP_PROOF_SIZE]);

#endif // COOP_AUTH_H
