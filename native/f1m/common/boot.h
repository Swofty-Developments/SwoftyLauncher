#pragma once
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

/* What the F1 Manager 2024 loader (loader/version.c) hands the core (swofty_std.dll) once arm.json armed this exe:
   the core's SwoftyF1mCoreStart export takes it, then SwoftyF1mCoreLoadPlugin takes each plugin in name order. The
   loader and the core ship together, so this is not part of the plugin ABI (swofty_f1m_api.h). */

#define SWOFTY_F1M_BOOT_VERSION 1

typedef struct SwoftyF1mBoot {
    uint32_t size;
    uint32_t version;
    /* The game's own exe, ...\F1Manager24\Binaries\Win64\F1Manager24.exe. */
    const wchar_t *exe_path;
    /* swofty\native beside it: arm.json, session.json, swofty_std.dll and plugins\. */
    const wchar_t *native_dir;
    /* The exe's SHA-256 the loader checked arm.json against, 64 lowercase hex digits. */
    const char *exe_sha256;
    /* The loader's own log lines, one per line, for the top of the core's log. */
    const char *loader_log;
    /* How long hashing the exe took. */
    double hash_seconds;
} SwoftyF1mBoot;

typedef int (*SwoftyF1mCoreStartFn)(const SwoftyF1mBoot *boot);
typedef int (*SwoftyF1mCoreLoadPluginFn)(const wchar_t *path);
