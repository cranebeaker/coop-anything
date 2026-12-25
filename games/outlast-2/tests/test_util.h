// Shared by the freestanding tests (no CRT). Include once per test program.
#ifndef TEST_UTIL_H
#define TEST_UTIL_H

#include "win_min.h"

// /O2 turns copy loops and struct assignments into calls to these.
#pragma function(memcpy, memset)
void* memcpy(void* dest, const void* src, size_t count)
{
    char* d = (char*)dest;
    const char* s = (const char*)src;
    while (count--) *d++ = *s++;
    return dest;
}

void* memset(void* dest, int c, size_t count)
{
    char* d = (char*)dest;
    while (count--) *d++ = (char)c;
    return dest;
}

static int g_failures = 0;

static void out_str(const char* s)
{
    DWORD n = 0, written = 0;
    while (s[n]) n++;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s, n, &written, NULL);
}

static void out_uint(unsigned long v)
{
    char buf[12];
    int i = sizeof(buf) - 1;
    buf[i] = '\0';
    do { buf[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    out_str(buf + i);
}

static void check_fail(int line)
{
    out_str("FAIL line ");
    out_uint((unsigned long)line);
    out_str("\n");
    g_failures++;
}

#define CHECK(cond) do { if (!(cond)) check_fail(__LINE__); } while (0)

#define RUN(test) do { out_str("running: " #test "\n"); test(); g_groups++; } while (0)
static int g_groups = 0;

static void finish(const char* suite)
{
    out_str(g_failures ? "FAILED: " : "PASS: ");
    out_str(suite);
    out_str(" (");
    out_uint((unsigned long)g_groups);
    out_str(" groups, ");
    out_uint((unsigned long)g_failures);
    out_str(" failed checks)\n");
    ExitProcess(g_failures ? 1 : 0);
}

#endif // TEST_UTIL_H
