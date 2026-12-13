#pragma once
#include <stddef.h>
#include <string.h>

#include "session_env.h"

/* swofty\native\arm.json beside F1Manager24.exe: what the launcher's build writes when an addon on asks for native
   capabilities (packages/core/src/games/f1_manager_24/native.rs), and the gate the loader checks before it loads the
   core. Plain C that also compiles as C++, with no Windows calls, so the unit test runs on the host. It reads JSON
   with the primitives of F1 25's session environment file (session_env.h).

   {"schema": 1, "exe_sha256": "<64 hex digits>", "capabilities": ["career.live", ...], "addons": {...}}

   The loader loads the core only when the file names the SHA-256 of the exe it runs in and lists at least one
   capability. The core reads the rest (swofty_std.dll, core/arm.cpp). */

#define SWOFTY_F1M_ARM_SCHEMA 1
#define SWOFTY_F1M_ARM_MAX_CAPS 32
#define SWOFTY_F1M_ARM_MAX_BYTES 65536

typedef struct {
    long long schema;
    const char *exe_sha256;
    int count;
    const char *capabilities[SWOFTY_F1M_ARM_MAX_CAPS];
} SwoftyF1mArm;

enum {
    SWOFTY_F1M_ARM_OK,
    SWOFTY_F1M_ARM_UNREADABLE,
    SWOFTY_F1M_ARM_OTHER_SCHEMA,
    SWOFTY_F1M_ARM_NO_EXE,
    SWOFTY_F1M_ARM_OTHER_EXE,
    SWOFTY_F1M_ARM_NO_CAPABILITIES,
};

static inline const char *swofty_f1m_arm_why(int code)
{
    switch (code) {
    case SWOFTY_F1M_ARM_OK:
        return "armed";
    case SWOFTY_F1M_ARM_UNREADABLE:
        return "it is not JSON in the layout the launcher writes";
    case SWOFTY_F1M_ARM_OTHER_SCHEMA:
        return "it has a schema this loader does not read";
    case SWOFTY_F1M_ARM_NO_EXE:
        return "it names no exe SHA-256";
    case SWOFTY_F1M_ARM_OTHER_EXE:
        return "it names another exe's SHA-256 (the game changed since the launcher armed it)";
    case SWOFTY_F1M_ARM_NO_CAPABILITIES:
        return "it lists no capability";
    }
    return "unknown";
}

static inline int swofty_f1m_arm_hex64(const char *s)
{
    if (!s || strlen(s) != 64)
        return 0;
    for (int i = 0; i < 64; i++) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
            return 0;
    }
    return 1;
}

static inline int swofty_f1m_arm_same_sha(const char *a, const char *b)
{
    if (!swofty_f1m_arm_hex64(a) || !swofty_f1m_arm_hex64(b))
        return 0;
    for (int i = 0; i < 64; i++) {
        char x = a[i] >= 'A' && a[i] <= 'F' ? (char)(a[i] - 'A' + 'a') : a[i];
        char y = b[i] >= 'A' && b[i] <= 'F' ? (char)(b[i] - 'A' + 'a') : b[i];
        if (x != y)
            return 0;
    }
    return 1;
}

static inline int swofty_f1m_arm_list(char **p, SwoftyF1mArm *a)
{
    char *s = *p;
    if (*s++ != '[')
        return 0;
    swofty_session_env_ws(&s);
    if (*s == ']') {
        *p = s + 1;
        return 1;
    }
    for (;;) {
        swofty_session_env_ws(&s);
        char *name = swofty_session_env_string(&s);
        if (!name || a->count >= SWOFTY_F1M_ARM_MAX_CAPS)
            return 0;
        if (*name)
            a->capabilities[a->count++] = name;
        swofty_session_env_ws(&s);
        if (*s == ',') {
            s++;
            continue;
        }
        if (*s++ != ']')
            return 0;
        *p = s;
        return 1;
    }
}

/* Reads the file's text, which it decodes in place: the strings in *a point into it. 0 when it is not a JSON object
   whose schema, exe_sha256 and capabilities have the types above. */
static inline int swofty_f1m_arm_parse(char *text, SwoftyF1mArm *a)
{
    memset(a, 0, sizeof *a);
    a->schema = -1;
    char *p = text;
    if ((unsigned char)p[0] == 0xef && (unsigned char)p[1] == 0xbb && (unsigned char)p[2] == 0xbf)
        p += 3;
    swofty_session_env_ws(&p);
    if (*p++ != '{')
        return 0;
    swofty_session_env_ws(&p);
    if (*p == '}') {
        p++;
    } else {
        int seen_caps = 0;
        for (;;) {
            swofty_session_env_ws(&p);
            char *key = swofty_session_env_string(&p);
            if (!key)
                return 0;
            swofty_session_env_ws(&p);
            if (*p++ != ':')
                return 0;
            swofty_session_env_ws(&p);
            int ok;
            if (!strcmp(key, "schema"))
                ok = swofty_session_env_int(&p, &a->schema);
            else if (!strcmp(key, "exe_sha256"))
                ok = (a->exe_sha256 = swofty_session_env_string(&p)) != NULL;
            else if (!strcmp(key, "capabilities"))
                ok = !seen_caps++ && swofty_f1m_arm_list(&p, a);
            else
                ok = swofty_session_env_skip(&p, 0);
            if (!ok)
                return 0;
            swofty_session_env_ws(&p);
            if (*p == ',') {
                p++;
                continue;
            }
            if (*p++ != '}')
                return 0;
            break;
        }
    }
    swofty_session_env_ws(&p);
    return *p == 0;
}

/* Reads the file's text (decoded in place into *a) and checks all but the exe: the loader checks that much before it
   hashes the exe. */
static inline int swofty_f1m_arm_read(char *text, SwoftyF1mArm *a)
{
    if (!swofty_f1m_arm_parse(text, a))
        return SWOFTY_F1M_ARM_UNREADABLE;
    if (a->schema != SWOFTY_F1M_ARM_SCHEMA)
        return SWOFTY_F1M_ARM_OTHER_SCHEMA;
    if (!swofty_f1m_arm_hex64(a->exe_sha256))
        return SWOFTY_F1M_ARM_NO_EXE;
    if (!a->count)
        return SWOFTY_F1M_ARM_NO_CAPABILITIES;
    return SWOFTY_F1M_ARM_OK;
}

/* Whether a file swofty_f1m_arm_read passed arms the exe whose SHA-256 is exe_sha256. */
static inline int swofty_f1m_arm_for_exe(const SwoftyF1mArm *a, const char *exe_sha256)
{
    return swofty_f1m_arm_same_sha(a->exe_sha256, exe_sha256) ? SWOFTY_F1M_ARM_OK : SWOFTY_F1M_ARM_OTHER_EXE;
}

/* The loader's whole gate on the file's text for the exe whose SHA-256 is exe_sha256. */
static inline int swofty_f1m_arm_check(char *text, const char *exe_sha256, SwoftyF1mArm *a)
{
    int code = swofty_f1m_arm_read(text, a);
    return code != SWOFTY_F1M_ARM_OK ? code : swofty_f1m_arm_for_exe(a, exe_sha256);
}
