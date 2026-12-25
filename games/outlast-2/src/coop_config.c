#include "win_min.h"
#include "coop_config.h"

#define MAX_FILE  1024
#define MAX_VALUE 64
#define KEYS      4
#define NEEDED    3 // the first ones; only the role when it is off
static const char* const kKeys[KEYS] = { "role", "address", "port", "password" };
static const char* const kVars[KEYS] = { "COOP_ROLE", "COOP_ADDRESS", "COOP_PORT", "COOP_PASSWORD" };

__declspec(dllimport) BOOL WINAPI DeleteFileA(LPCSTR name);
__declspec(dllimport) BOOL WINAPI MoveFileExA(LPCSTR from, LPCSTR to, DWORD flags);
#define MOVE_REPLACE_EXISTING 1
#define MOVE_WRITE_THROUGH    8

static int is_blank(char c) { return c == ' ' || c == '\t'; }

// Is [s, end) exactly this key?
static int is_key(const char* s, const char* end, const char* key)
{
    while (s < end && *key && *s == *key) { s++; key++; }
    return s == end && !*key;
}

static int length(const char* s)
{
    int n = 0;
    while (s[n]) n++;
    return n;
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
    int off = is_key(values[0], values[0] + length(values[0]), "off");
    for (int k = 0; k < (off ? 1 : NEEDED); k++)
        if (!values[k][0]) return "[COOP ERROR] outlast2_coop.ini needs role, address and port";
    for (int k = off ? 1 : 0; k < KEYS; k++) SetEnvironmentVariableA(kVars[k], values[k][0] ? values[k] : NULL);
    return NULL;
}

// Can the file and COOP_PASSWORD hold this? "" can: it is left out.
static int is_storable(const char* s)
{
    if (length(s) >= MAX_VALUE) return 0;
    for (; *s; s++)
        if (*s < 0x21 || *s > 0x7E) return 0;
    return 1;
}

// Adds s to the n characters in out. Returns the new length, or -1 when it does not fit (or n is -1).
static int add(char* out, int cap, int n, const char* s)
{
    if (n < 0 || length(s) >= cap - n) return -1;
    while (*s) out[n++] = *s++;
    out[n] = '\0';
    return n;
}

int coop_config_save(const char* path, const char* address, const char* port, const char* password)
{
    const char* const values[KEYS] = { "off", address, port, password };
    char text[MAX_FILE], temp[264];
    DWORD written = 0;
    int n = add(text, sizeof(text), 0, "# Outlast 2 co-op. Written by the game's CO-OP menu.\r\n");
    for (int k = 0; k < KEYS; k++) {
        if (!is_storable(values[k])) return -1;
        if (!values[k][0]) continue;
        n = add(text, sizeof(text), n, kKeys[k]);
        n = add(text, sizeof(text), n, "=");
        n = add(text, sizeof(text), n, values[k]);
        n = add(text, sizeof(text), n, "\r\n");
    }
    if (n < 0 || add(temp, sizeof(temp), add(temp, sizeof(temp), 0, path), ".new") < 0) return -1;

    // Written beside the old file and then put in its place, so a full disk cannot cost the old one.
    HANDLE f = CreateFileA(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return -1;
    BOOL ok = WriteFile(f, text, (DWORD)n, &written, NULL) && written == (DWORD)n;
    if (!CloseHandle(f)) ok = 0;
    if (ok && MoveFileExA(temp, path, MOVE_REPLACE_EXISTING | MOVE_WRITE_THROUGH)) return 0;
    DeleteFileA(temp);
    return -1;
}

// ================= invites =================

// Reads decimal digits, moving *s past them. -1 if there are none or the value is above max.
static int read_number(const char** s, int max)
{
    int v = 0;
    if (**s < '0' || **s > '9') return -1;
    for (; **s >= '0' && **s <= '9'; (*s)++) {
        v = v * 10 + (**s - '0');
        if (v > max) return -1;
    }
    return v;
}

// An IPv4 address a friend can join: not 0.0.0.0.
static int is_address(const char* s)
{
    int any = 0;
    if (length(s) > 15) return 0;
    for (int i = 0; i < 4; i++) {
        int part = read_number(&s, 255);
        if (part < 0 || *s != (i < 3 ? '.' : '\0')) return 0;
        any |= part;
        s++;
    }
    return any != 0;
}

static int is_port(const char* s)
{
    return length(s) <= 5 && read_number(&s, 65535) > 0 && !*s;
}

int coop_invite_write(char* out, int cap, const char* address, const char* port, const char* password)
{
    int n = 0;
    if (cap < 1) return 0;
    out[0] = '\0';
    if (!port[0]) port = COOP_DEFAULT_PORT;
    if (!is_address(address) || !is_port(port) || !is_storable(password)) return 0;
    n = add(out, cap, n, address);
    if (!is_key(port, port + length(port), COOP_DEFAULT_PORT)) {
        n = add(out, cap, n, ":");
        n = add(out, cap, n, port);
    }
    if (password[0]) {
        n = add(out, cap, n, " ");
        n = add(out, cap, n, password);
    }
    if (n < 0) out[0] = '\0'; // half an invite looks like a whole one
    return n > 0;
}

static int is_space(char c) { return is_blank(c) || c == '\r' || c == '\n'; }

static void trim(const char** s, const char** end)
{
    while (*s < *end && is_space(**s)) (*s)++;
    while (*end > *s && is_space((*end)[-1])) (*end)--;
}

// Copies up to the next space (or `stop`), moving *s there. 0 = does not fit.
static int read_word(const char** s, const char* end, char stop, char* out, int cap)
{
    int n = 0;
    for (; *s < end && !is_space(**s) && **s != stop; (*s)++) {
        if (n + 1 >= cap) return 0;
        out[n++] = **s;
    }
    out[n] = '\0';
    return 1;
}

int coop_invite_read(const char* text, char address[16], char port[6], char password[64])
{
    char a[16], p[6] = COOP_DEFAULT_PORT, w[64];
    const char* s = text;
    const char* end = text + length(text);
    trim(&s, &end);
    // An address never starts with a quote, so a password that ends with one is safe.
    if (end - s >= 2 && (*s == '"' || *s == '\'' || *s == '`') && end[-1] == *s) {
        s++;
        end--;
        trim(&s, &end);
    }
    if (!read_word(&s, end, ':', a, sizeof(a))) return 0;
    if (s < end && *s == ':') {
        s++;
        if (!read_word(&s, end, '\0', p, sizeof(p))) return 0;
    }
    while (s < end && is_space(*s)) s++;
    if (!read_word(&s, end, '\0', w, sizeof(w)) || s != end) return 0; // a third word
    if (!is_address(a) || !is_port(p) || !is_storable(w)) return 0;
    memcpy(address, a, length(a) + 1);
    memcpy(port, p, length(p) + 1);
    memcpy(password, w, length(w) + 1);
    return 1;
}
