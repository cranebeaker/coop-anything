#ifndef COOP_CONFIG_H
#define COOP_CONFIG_H

// Reads the player's settings file (outlast2_coop.ini beside the DLL, written by player\setup.ps1):
//   role=host            or client
//   address=100.64.0.1   as COOP_ADDRESS in coop_game.h
//   port=27777
//   password=...         may be left out: no password
// Blank lines and lines starting with # or ; are skipped. Each key at most once.
//
// The values go into this process's COOP_* environment variables, where coop_game_start_from_env
// checks them. When COOP_ROLE is already set, or there is no file, nothing happens.
// Returns NULL, or a line for the log when the file is unusable; co-op then stays off.
const char* coop_config_load(const char* path);

#endif // COOP_CONFIG_H
