#include "vex.h"
#include "pages/pages.h"
#include "format/terminal_color.h"
#include "format/terminal_style.h"

#include <stdio.h>
#include <string.h>

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: ConsolePage
 * ============================================================================
 * Semicolon's transparent build and run output page. Renders BuildRunner's
 * arena-backed log ring, status header, and quick clear/stop controls.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * MODULE: ConsolePage (pages/console_page.c)
 * ============================================================================
 * --FUNCTIONS----------------------------
 * public   ConsolePage_paint        paints transparent banner and streaming log
 * public   ConsolePage_handleEvent  handles clear and stop controls
 * ============================================================================
 */

fn ConsolePage_paint(ProjectSession *session, TerminalCanvas *canvas)
{
    if (!session || !canvas)
        return;

    bytes width = TerminalCanvas_getWidth(canvas);
    bytes height = TerminalCanvas_getHeight(canvas);
    if (width < 12u || height < 4u)
        return;

    TerminalPen clearPen = TerminalPen(TERMINAL_STYLE_NONE, TERMINAL_COLOR_DEFAULT, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_fill(canvas, (u32) ' ', clearPen);

    BuildRunner *runner = ProjectSession_runner(session);
    bool running = BuildRunner_isRunning(runner);
    bool hasRun = BuildRunner_hasRun(runner);
    i32 exitCode = BuildRunner_lastExitCode(runner);

    u32 bannerFg = running ? 0xE5B84BFFu : (hasRun && exitCode == 0 ? 0x79B86AFFu : 0xE06C75FFu);
    if (!hasRun && !running)
        bannerFg = 0x7F848EFFu;

    TerminalPen bannerPen = TerminalPen(TERMINAL_STYLE_BOLD, bannerFg, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_glyph(canvas, 2u, 0u, 0xF120u, bannerPen);

    utf8 banner[SEMICOLON_LINE_CAP];
    if (running)
        snprintf(banner, sizeof(banner), "RUNNING  [x] Stop  |  %s", BuildRunner_lastCommand(runner));
    else if (hasRun)
        snprintf(banner, sizeof(banner), "EXIT %d  [c] Clear  |  %s", exitCode, BuildRunner_lastCommand(runner));
    else
        snprintf(banner, sizeof(banner), "IDLE  (press F2 for Build/Run targets)");

    TerminalCanvas_text(canvas, 4u, 0u, banner, strlen(banner), bannerPen);

    u32 total = BuildRunner_lineCount(runner);
    bytes viewRows = height > 2u ? (height - 2u) : 1u;
    u32 startIdx = 0u;
    if (total > (u32) viewRows)
        startIdx = total - (u32) viewRows;

    TerminalPen linePen = TerminalPen(TERMINAL_STYLE_NONE, TERMINAL_COLOR_DEFAULT, TERMINAL_COLOR_DEFAULT);
    for (bytes r = 0u; r < viewRows; r++) {
        u32 idx = startIdx + (u32) r;
        if (idx >= total)
            break;

        string line = BuildRunner_lineAt(runner, idx);
        TerminalCanvas_text(canvas, 2u, 2u + r, line, strlen(line), linePen);
    }
}

bool ConsolePage_handleEvent(ProjectSession *session, const SemicolonEvent *ev)
{
    if (!session || !ev || (*ev).kind != SEMICOLON_KEY_CHAR)
        return false;

    BuildRunner *runner = ProjectSession_runner(session);
    if ((*ev).codepoint == (u32) 'c') {
        BuildRunner_clear(runner);
        return true;
    }
    if ((*ev).codepoint == (u32) 'x') {
        BuildRunner_stop(runner);
        return true;
    }
    return false;
}
