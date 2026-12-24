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

void test_entry(void)
{
    RUN(test_good);
    RUN(test_bad);
    RUN(test_environment_and_no_file);
    finish("config_test");
}
