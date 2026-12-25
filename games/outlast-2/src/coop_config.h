#ifndef COOP_CONFIG_H
#define COOP_CONFIG_H

// Reads the player's settings file (outlast2_coop.ini beside the DLL, written by player\setup.ps1
// or coop_config_save):
//   role=host            or client; off = co-op does not start, only `role` is needed and the
//                        other values are what the CO-OP menu fills in
//   address=100.64.0.1   as COOP_ADDRESS in coop_game.h
//   port=27777
//   password=...         may be left out: no password
// Blank lines and lines starting with # or ; are skipped. Each key at most once.
//
// The values go into this process's COOP_* environment variables, where coop_game_start_from_env
// checks them. With role=off COOP_ROLE stays unset. When COOP_ROLE is already set, or there is no file, nothing happens.
// Returns NULL, or a line for the log when the file is unusable; co-op then stays off.
const char* coop_config_load(const char* path);

// Writes the file with role=off and these values; "" = left out. Returns 0 on success. Nonzero when
// a value would not load again or the file cannot be written; the old file is then still there.
int coop_config_save(const char* path, const char* address, const char* port, const char* password);

// An invite is one line a player sends to a friend: "26.1.2.3 password", or "26.1.2.3" without a
// password. A port other than COOP_DEFAULT_PORT is added: "26.1.2.3:5000 password".
#define COOP_DEFAULT_PORT "27777"
#define COOP_INVITE_MAX   86 // the longest one, with its final 0

// port "" = the default, password "" = none. Returns 1, or 0 with out empty when a value is not
// usable (a friend cannot join 0.0.0.0) or cap is too small.
int coop_invite_write(char* out, int cap, const char* address, const char* port, const char* password);

// Accepts extra spaces and line ends, and one pair of ' " or ` around it all. Returns 1, or 0 with
// nothing changed when anything else is wrong.
int coop_invite_read(const char* text, char address[16], char port[6], char password[64]);

#endif // COOP_CONFIG_H
