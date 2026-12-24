#include "win_min.h"
#include "coop_config.h"

#define MAX_FILE  1024
#define MAX_VALUE 64
#define KEYS      4
#define NEEDED    3 // the first ones
static const char* const kKeys[KEYS] = { "role", "address", "port", "password" };
static const char* const kVars[KEYS] = { "COOP_ROLE", "COOP_ADDRESS", "COOP_PORT", "COOP_PASSWORD" };

static int is_blank(char c) { return c == ' ' || c == '\t'; }

// Is [s, end) exactly this key?
static int is_key(const char* s, const char* end, const char* key)
{
    while (s < end && *key && *s == *key) { s++; key++; }
    return s == end && !*key;
}

// One line, without its line end. Returns 0 if it is not a comment, blank or a new, known key=value.
static int parse_line(const char* s, const char* end, char values[KEYS][MAX_VALUE])
{
    const char* key_end;
    while (s < end && is_blank(*s)) s++;
    while (end > s && is_blank(end[-1])) end--;
    if (s == end || *s == '#' || *s == ';') return 1;

    for (key_end = s; key_end < end && *key_end != '='; key_end++) {}
    if (key_end == end) return 0;
    const char* value = key_end + 1;
    while (key_end > s && is_blank(key_end[-1])) key_end--;
    while (value < end && is_blank(*value)) value++;
    if (value == end || end - value >= MAX_VALUE) return 0;

    for (int k = 0; k < KEYS; k++) {
        if (!is_key(s, key_end, kKeys[k])) continue;
        if (values[k][0]) return 0; // given twice
        for (int i = 0; value + i < end; i++) {
            if (value[i] < 0x21 || value[i] > 0x7E) return 0;
            values[k][i] = value[i];
        }
        return 1;
    }
    return 0;
}

const char* coop_config_load(const char* path)
{
    char text[MAX_FILE], values[KEYS][MAX_VALUE];
    char unused[2];
    DWORD size = 0;
    if (GetEnvironmentVariableA("COOP_ROLE", unused, sizeof(unused))) return NULL;

    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_FILE_NOT_FOUND ? NULL : "[COOP ERROR] cannot open outlast2_coop.ini";
    BOOL ok = ReadFile(f, text, sizeof(text), &size, NULL);
    CloseHandle(f);
    if (!ok || size == sizeof(text)) return "[COOP ERROR] outlast2_coop.ini cannot be read or is too long";

    memset(values, 0, sizeof(values));
    const char* s = text;
    const char* end = text + size;
    if (size >= 3 && s[0] == '\xEF' && s[1] == '\xBB' && s[2] == '\xBF') s += 3; // Notepad's UTF-8 mark
    while (s < end) {
        const char* line = s;
        while (s < end && *s != '\r' && *s != '\n') s++;
        if (!parse_line(line, s, values)) return "[COOP ERROR] outlast2_coop.ini has a line that is not understood";
        if (s < end) s++;
    }
    for (int k = 0; k < NEEDED; k++)
        if (!values[k][0]) return "[COOP ERROR] outlast2_coop.ini needs role, address and port";
    for (int k = 0; k < KEYS; k++) SetEnvironmentVariableA(kVars[k], values[k][0] ? values[k] : NULL);
    return NULL;
}
