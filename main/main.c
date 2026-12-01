#include "vex.h"
#include "semicolon.h"
#include "re/primitive/vex-string.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: SemicolonMain
 * ============================================================================
 * Thin plugboard entry point for Semicolon. Parses CLI arguments (--root,
 * --file, --dump WxH), wires SemicolonApp, runs either interactive TUI mode
 * or headless frame dump mode, and tears down in strict reverse order.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * MODULE: SemicolonMain (main/main.c)
 * ============================================================================
 * --FUNCTIONS----------------------------
 * private  SemicolonMain_parseDims  parses WxH string for --dump mode
 * public   main                     plugboard entry point
 * ============================================================================
 */

static bool SemicolonMain_parseDims(string spec, bytes *outW, bytes *outH)
{
    if (!spec || !outW || !outH)
        return false;

    u32 w = 0u;
    u32 h = 0u;
    if (sscanf(spec, "%ux%u", &w, &h) != 2)
        return false;

    if (w < 20u || h < 8u || w > 400u || h > 200u)
        return false;

    *outW = (bytes) w;
    *outH = (bytes) h;
    return true;
}

/**
 * Thin plugboard entry point for Semicolon.
 * @param argc argument count
 * @param argv argument vector
 * @return exit status (0 on clean exit)
 */
i32 main(i32 argc, utf8 **argv)
{
    string rootPath = ".";
    string initialFile = nullptr;
    bool dumpMode = false;
    bool guiMode = false;
    bool tuiMode = false;
    bytes width = 100u;
    bytes height = 30u;

    if (argc > 0 && argv && argv[0] && strstr(argv[0], ".app/Contents/MacOS/") != nullptr)
        guiMode = true;

    for (i32 i = 1; i < argc; i++) {
        if (string_equals(argv[i], "--root") && i + 1 < argc) {
            rootPath = argv[++i];
        } else if (string_equals(argv[i], "--file") && i + 1 < argc) {
            initialFile = argv[++i];
        } else if (string_equals(argv[i], "--dump") && i + 1 < argc) {
            dumpMode = SemicolonMain_parseDims(argv[++i], &width, &height);
            guiMode = false;
        } else if (string_equals(argv[i], "--gui")) {
            guiMode = true;
        } else if (string_equals(argv[i], "--tui")) {
            tuiMode = true;
            guiMode = false;
        } else if (string_equals(argv[i], "--help") || string_equals(argv[i], "-h")) {
            print("usage: semicolon [--gui|--tui] [--root <dir>] [--file <path>] [--dump WxH]");
            return 0;
        }
    }
    (discard) tuiMode;

    if (guiMode) {
        SemicolonGuiApp *gui = SemicolonGuiApp(rootPath, initialFile);
        if (!gui) {
            fprint(stderr, "semicolon: failed to initialize Darling GUI");
            Semicolon_arenaShutdown();
            return 1;
        }
        i32 guiCode = SemicolonGuiApp_run(gui);
        SemicolonGuiApp_destroy(gui);
        Semicolon_arenaShutdown();
        return guiCode;
    }

    SemicolonApp *app = SemicolonApp(rootPath, initialFile, width, height, dumpMode);
    if (!app) {
        fprint(stderr, "semicolon: failed to initialize workspace");
        Semicolon_arenaShutdown();
        return 1;
    }

    i32 code = 0;
    if (dumpMode)
        code = SemicolonApp_dump(app, stdout) ? 0 : 1;
    else
        code = SemicolonApp_run(app);

    SemicolonApp_destroy(app);
    Semicolon_arenaShutdown();
    return code;
}
