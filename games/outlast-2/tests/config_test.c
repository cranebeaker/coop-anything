// The player's settings file: what it accepts, and that a bad one leaves co-op off.
#include "test_util.h"
#include "coop_config.h"

#define PATH "config_test.ini"
#define GOOD "role=host\naddress=100.64.0.1\nport=27777\n"

static int same(const char* a, const char* b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int var_is(const char* name, const char* want)
{
    char got[64];
    DWORD n = GetEnvironmentVariableA(name, got, sizeof(got));
    return want ? n > 0 && n < sizeof(got) && same(got, want) : n == 0;
}

static void clear_vars(void)
{
    SetEnvironmentVariableA("COOP_ROLE", NULL);
    SetEnvironmentVariableA("COOP_ADDRESS", NULL);
    SetEnvironmentVariableA("COOP_PORT", NULL);
    SetEnvironmentVariableA("COOP_PASSWORD", NULL);
}

static void write_file(const char* s, DWORD n)
{
    DWORD written = 0;
    HANDLE f = CreateFileA(PATH, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    CHECK(f != INVALID_HANDLE_VALUE);
    CHECK(WriteFile(f, s, n, &written, NULL) && written == n);
    CloseHandle(f);
}

static const char* load(const char* s)
{
    DWORD n = 0;
    while (s[n]) n++;
    write_file(s, n);
    clear_vars();
    return coop_config_load(PATH);
}

static void test_good(void)
{
    static const char* const good[] = {
        GOOD,
        "role=host\r\naddress=100.64.0.1\r\nport=27777",                       // Windows line ends, no last one
        "\xEF\xBB\xBF# made by setup\n\n; note\n  port = 27777 \n\taddress=100.64.0.1\nrole =host\t\n",
    };
    for (int i = 0; i < (int)(sizeof(good) / sizeof(good[0])); i++) {
        CHECK(load(good[i]) == NULL);
        CHECK(var_is("COOP_ROLE", "host") && var_is("COOP_ADDRESS", "100.64.0.1") && var_is("COOP_PORT", "27777"));
        CHECK(var_is("COOP_PASSWORD", NULL));
    }
    CHECK(load(GOOD "password=#a=b;\n") == NULL && var_is("COOP_PASSWORD", "#a=b;") && var_is("COOP_ROLE", "host"));
}

static void test_bad(void)
{
    static const char* const bad[] = {
        "", "role=host\naddress=100.64.0.1\n", "address=100.64.0.1\nport=27777\n",  // something missing
        GOOD "role=client\n", GOOD "port=27777\n", GOOD "password=a\npassword=b\n", GOOD "password=\n",                                 // given twice
        GOOD "colour=red\n", GOOD "nonsense\n", GOOD "=x\n", GOOD "rol=host\n",     // unknown
        "roles=host\naddress=100.64.0.1\nport=27777\n",
        "role=\naddress=100.64.0.1\nport=27777\n", "Role=host\naddress=100.64.0.1\nport=27777\n",
        "role=host now\naddress=100.64.0.1\nport=27777\n",                          // space inside
        "role=h\xF6st\naddress=100.64.0.1\nport=27777\n",
        "role=0123456789012345678901234567890123456789012345678901234567890123\naddress=1.1.1.1\nport=1\n", // 64 letters
    };
    char big[1024];
    for (int i = 0; i < (int)(sizeof(bad) / sizeof(bad[0])); i++) {
        const char* error = load(bad[i]);
        CHECK(error && error[0] == '[');
        CHECK(var_is("COOP_ROLE", NULL) && var_is("COOP_ADDRESS", NULL) && var_is("COOP_PORT", NULL)); // all or nothing
    }
    memset(big, '\n', sizeof(big));
    memcpy(big, GOOD, sizeof(GOOD) - 1);
    clear_vars();
    write_file(big, sizeof(big));
    CHECK(coop_config_load(PATH) != NULL && var_is("COOP_ROLE", NULL));
    write_file(big, sizeof(big) - 1);
    CHECK(coop_config_load(PATH) == NULL && var_is("COOP_ROLE", "host"));
}

static void test_environment_and_no_file(void)
{
    load("");
    SetEnvironmentVariableA("COOP_ROLE", "client");
    CHECK(coop_config_load(PATH) == NULL);        // not even read
    CHECK(var_is("COOP_ROLE", "client") && var_is("COOP_PORT", NULL));
    clear_vars();
    CHECK(coop_config_load("no_such_file.ini") == NULL);
    CHECK(var_is("COOP_ROLE", NULL));
}

#define P63 "012345678901234567890123456789012345678901234567890123456789012"

static void test_role_off(void)
{
    CHECK(load("role=off\n") == NULL);
    CHECK(var_is("COOP_ROLE", NULL) && var_is("COOP_ADDRESS", NULL) && var_is("COOP_PORT", NULL) && var_is("COOP_PASSWORD", NULL));
    CHECK(load("role=off\npassword=pw\naddress=26.1.2.3\nport=5000\n") == NULL);
    CHECK(var_is("COOP_ROLE", NULL) && var_is("COOP_ADDRESS", "26.1.2.3") && var_is("COOP_PORT", "5000") && var_is("COOP_PASSWORD", "pw"));
    CHECK(load("role=off\nport=5000\n") == NULL && var_is("COOP_ADDRESS", NULL) && var_is("COOP_PORT", "5000"));
    CHECK(load("role=off\nport=5000\nnonsense\n") != NULL && var_is("COOP_PORT", NULL));
    CHECK(load("role=offf\n") != NULL && load("role=of\n") != NULL && load("port=5000\n") != NULL);
}

static int exists(const char* path)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    return f != INVALID_HANDLE_VALUE;
}

static void test_save(void)
{
    static const char* const good[][3] = {
        { "26.1.2.3", "27777", "pw" }, { "", "", "" }, { "", "5000", "" }, { "1.2.3.4", "", "#a=b;\"'~!" }, { P63, P63, P63 },
    };
    static const char* const bad[] = { "a b", "a\r\nrole=host", "a\n", "\t", "p\xE9", "\x7F", P63 "3" };
    for (int i = 0; i < (int)(sizeof(good) / sizeof(good[0])); i++) {
        const char* const* v = good[i];
        load(GOOD "password=old\n"); // replaced as a whole
        clear_vars();
        CHECK(coop_config_save(PATH, v[0], v[1], v[2]) == 0);
        CHECK(coop_config_load(PATH) == NULL && var_is("COOP_ROLE", NULL));
        CHECK(var_is("COOP_ADDRESS", v[0][0] ? v[0] : NULL));
        CHECK(var_is("COOP_PORT", v[1][0] ? v[1] : NULL));
        CHECK(var_is("COOP_PASSWORD", v[2][0] ? v[2] : NULL));
    }
    CHECK(!exists(PATH ".new"));

    load(GOOD);
    for (int i = 0; i < (int)(sizeof(bad) / sizeof(bad[0])); i++) {
        CHECK(coop_config_save(PATH, bad[i], "1", "") != 0);
        CHECK(coop_config_save(PATH, "1.2.3.4", bad[i], "") != 0);
        CHECK(coop_config_save(PATH, "1.2.3.4", "1", bad[i]) != 0);
    }
    // Held open by someone else: cannot be replaced.
    HANDLE f = CreateFileA(PATH, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    CHECK(f != INVALID_HANDLE_VALUE);
    CHECK(coop_config_save(PATH, "1.2.3.4", "1", "") != 0);
    CloseHandle(f);
    CHECK(!exists(PATH ".new"));
    clear_vars();
    CHECK(coop_config_load(PATH) == NULL && var_is("COOP_ROLE", "host") && var_is("COOP_ADDRESS", "100.64.0.1")); // the old one

    CHECK(coop_config_save("no_such_folder\\x.ini", "1.2.3.4", "1", "") != 0);
    CHECK(coop_config_save(P63 P63 P63 P63 P63, "1.2.3.4", "1", "") != 0); // longer than Windows allows
}

static int reads_as(const char* text, const char* address, const char* port, const char* password)
{
    char a[16], p[6], w[64];
    return coop_invite_read(text, a, p, w) && same(a, address) && same(p, port) && same(w, password);
}

static void test_invite_round_trip(void)
{
    static const struct { const char* a; const char* p; const char* w; const char* text; } cases[] = {
        { "26.1.2.3", "27777", "password", "26.1.2.3 password" },
        { "26.1.2.3", "5000", "password", "26.1.2.3:5000 password" },
        { "26.1.2.3", "27777", "", "26.1.2.3" },
        { "26.1.2.3", "1", "", "26.1.2.3:1" },
        { "26.1.2.3", "27777", "\"q:'`\"", "26.1.2.3 \"q:'`\"" },
        { "255.255.255.255", "65535", P63, "255.255.255.255:65535 " P63 },
    };
    char out[COOP_INVITE_MAX], one[2] = "!";
    for (int i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
        CHECK(coop_invite_write(out, sizeof(out), cases[i].a, cases[i].p, cases[i].w) == 1 && same(out, cases[i].text));
        CHECK(reads_as(out, cases[i].a, cases[i].p, cases[i].w));
    }
    CHECK(coop_invite_write(out, sizeof(out), "26.1.2.3", "", "pw") == 1 && same(out, "26.1.2.3 pw"));

    // Every character a password may have, and none other.
    for (int c = 1; c < 256; c++) {
        char w[2] = { (char)c, '\0' };
        int ok = c >= 0x21 && c <= 0x7E;
        CHECK(coop_invite_write(out, sizeof(out), "26.1.2.3", "5000", w) == ok);
        CHECK(ok ? reads_as(out, "26.1.2.3", "5000", w) : !out[0]);
    }
    CHECK(!coop_invite_write(out, sizeof(out), "26.1.2.3", "27777", P63 "3"));
    CHECK(!coop_invite_write(out, sizeof(out), "0.0.0.0", "27777", "pw"));
    CHECK(!coop_invite_write(out, sizeof(out), "", "27777", "pw"));
    CHECK(!coop_invite_write(out, sizeof(out), "26.1.2.3", "0", "pw"));
    CHECK(coop_invite_write(out, 12, "26.1.2.3", "27777", "pw") == 1);        // fits exactly
    CHECK(!coop_invite_write(out, 11, "26.1.2.3", "27777", "pw") && !out[0]); // not cut short
    CHECK(!coop_invite_write(one, 1, "26.1.2.3", "27777", "") && !one[0]);
    CHECK(!coop_invite_write(one, 0, "26.1.2.3", "27777", ""));
}

static void test_invite_read(void)
{
    static const char* const good[] = {
        "26.1.2.3 pw", "  \t26.1.2.3 \t  pw  ", "26.1.2.3 pw\r\n", "\r\n26.1.2.3\r\npw\r\n\r\n", "26.1.2.3:27777 pw",
        "\"26.1.2.3 pw\"", "'26.1.2.3 pw'", " `26.1.2.3 pw`\n", "\" 26.1.2.3 pw \"",
    };
    static const char* const bad[] = {
        "", " ", "\r\n", "\"", "\"\"", "pw", "hello there", "pw 26.1.2.3", "26.1.2.3 pw more", "Join: 26.1.2.3 pw",
        "26.1.2 pw", "26.1.2.3.4 pw", "26.1.2.256 pw", "26.1..3 pw", "26.1.2.-3 pw", "26.1.2.3x pw", "26.1.2.99999999999 pw", "0.0.0.0 pw",
        "0000026.0001.2.3 pw", "a.b.c.d pw", "26,1,2,3 pw", ":5000 pw",
        "26.1.2.3: pw", "26.1.2.3:0 pw", "26.1.2.3:65536 pw", "26.1.2.3:-1 pw", "26.1.2.3:5000x pw", "26.1.2.3:5000:1 pw", "26.1.2.3:005000 pw", "26.1.2.3:99999999999 pw",
        "26.1.2.3 " P63 "3", "26.1.2.3 p\xE9", "26.1.2.3 p\x01", "26.1.2.3 \x7F",
        "\"26.1.2.3 pw", "\"26.1.2.3 pw'",
    };
    char a[16] = "a", p[6] = "p", w[64] = "w";
    for (int i = 0; i < (int)(sizeof(good) / sizeof(good[0])); i++)
        CHECK(reads_as(good[i], "26.1.2.3", "27777", "pw"));
    CHECK(reads_as("26.1.2.3 pw\"", "26.1.2.3", "27777", "pw\""));       // part of the password
    CHECK(reads_as("\"26.1.2.3 pw\"\"", "26.1.2.3", "27777", "pw\""));
    for (int i = 0; i < (int)(sizeof(bad) / sizeof(bad[0])); i++) {
        if (coop_invite_read(bad[i], a, p, w)) {
            out_str("accepted: ");
            out_str(bad[i]);
            out_str("\n");
            g_failures++;
        }
        CHECK(same(a, "a") && same(p, "p") && same(w, "w"));
    }
}

void test_entry(void)
{
    RUN(test_good);
    RUN(test_bad);
    RUN(test_environment_and_no_file);
    RUN(test_role_off);
    RUN(test_save);
    RUN(test_invite_round_trip);
    RUN(test_invite_read);
    finish("config_test");
}
