#include "vex.h"
#include "pages/pages.h"
#include "format/terminal_color.h"
#include "format/terminal_style.h"

#include <stdio.h>
#include <string.h>

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: BuildPage
 * ============================================================================
 * Semicolon's transparent build and packaging page. Displays targets emitted
 * by most-vexing-parse into `.smc/.b/graph.json`, enforces a Tier-1 pre-flight
 * gate, and triggers `b graph build`, `b graph run`, `b box`, or graph sync.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * MODULE: BuildPage (pages/build_page.c)
 * ============================================================================
 * --FUNCTIONS----------------------------
 * public   BuildPage_paint         paints transparent .smc/.b target list
 * public   BuildPage_handleEvent   handles target selection and build/run/box
 * ============================================================================
 */

fn BuildPage_paint(ProjectSession *session, TerminalCanvas *canvas)
{
    if (!session || !canvas)
        return;

    bytes width = TerminalCanvas_getWidth(canvas);
    bytes height = TerminalCanvas_getHeight(canvas);
    if (width < 12u || height < 6u)
        return;

    TerminalPen clearPen = TerminalPen(TERMINAL_STYLE_NONE, TERMINAL_COLOR_DEFAULT, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_fill(canvas, (u32) ' ', clearPen);

    TerminalPen titlePen = TerminalPen(TERMINAL_STYLE_BOLD, 0xA88AF2FFu, TERMINAL_COLOR_DEFAULT);
    TerminalPen metaPen = TerminalPen(TERMINAL_STYLE_DIM, 0x7F848EFFu, TERMINAL_COLOR_DEFAULT);
    TerminalPen keyPen = TerminalPen(TERMINAL_STYLE_BOLD, 0x79B86AFFu, TERMINAL_COLOR_DEFAULT);

    TerminalCanvas_glyph(canvas, 2u, 1u, 0xF04Bu, keyPen);
    string header = "Build & Pack (.smc/.b/graph.json via most-vexing-parse + b)";
    TerminalCanvas_text(canvas, 4u, 1u, header, strlen(header), titlePen);

    utf8 infoLine[SEMICOLON_LINE_CAP];
    snprintf(infoLine, sizeof(infoLine), "graph  %s", ProjectSession_graphPath(session));
    TerminalCanvas_text(canvas, 2u, 2u, infoLine, strlen(infoLine), metaPen);

    snprintf(infoLine, sizeof(infoLine), "tool   %s", BuildRunner_bPath(ProjectSession_runner(session)));
    TerminalCanvas_text(canvas, 2u, 3u, infoLine, strlen(infoLine), metaPen);

    string actions = "[b] Build   [r] Run   [p] Box/Pack   [g] Re-sync .smc/.b";
    TerminalCanvas_text(canvas, 2u, 5u, actions, strlen(actions), keyPen);

    u32 count = ProjectSession_targetCount(session);
    u32 selected = ProjectSession_selectedTarget(session);
    if (count == 0u) {
        string none = "No compiled targets discovered yet -- press [g] to scan and emit .smc/.b/graph.json";
        TerminalCanvas_text(canvas, 2u, 7u, none, strlen(none), metaPen);
        return;
    }

    bytes row = 7u;
    for (u32 i = 0u; i < count && row < height - 1u; i++) {
        const BuildTargetInfo *ti = ProjectSession_targetAt(session, i);
        if (!ti)
            continue;

        bool isSel = (i == selected);
        u16 st = isSel ? (u16) (TERMINAL_STYLE_BOLD | TERMINAL_STYLE_REVERSE) : TERMINAL_STYLE_NONE;
        u32 fg = isSel ? 0xA88AF2FFu : TERMINAL_COLOR_DEFAULT;
        TerminalPen rowPen = TerminalPen(st, fg, TERMINAL_COLOR_DEFAULT);

        utf8 line[SEMICOLON_LINE_CAP];
        snprintf(line, sizeof(line), " %s %-20s  [%-4s]  %-6s  %s ",
                 isSel ? ">" : " ", (*ti).name, (*ti).kind, (*ti).adapter, (*ti).output);
        TerminalCanvas_text(canvas, 2u, row, line, strlen(line), rowPen);
        row = row + 1u;
    }
}

bool BuildPage_handleEvent(ProjectSession *session, const SemicolonEvent *ev,
                           SemicolonPageId *outNextPage)
{
    if (!session || !ev)
        return false;

    u32 kind = (*ev).kind;
    u32 sel = ProjectSession_selectedTarget(session);
    u32 count = ProjectSession_targetCount(session);

    if (kind == SEMICOLON_KEY_UP && sel > 0u) {
        ProjectSession_setSelectedTarget(session, sel - 1u);
        return true;
    }
    if (kind == SEMICOLON_KEY_DOWN && sel + 1u < count) {
        ProjectSession_setSelectedTarget(session, sel + 1u);
        return true;
    }
    if (kind != SEMICOLON_KEY_CHAR)
        return false;

    u32 ch = (*ev).codepoint;
    if (ch == (u32) 'g') {
        (discard) ProjectSession_indexAndSync(session);
        return true;
    }

    const BuildTargetInfo *ti = ProjectSession_targetAt(session, sel);
    string targetName = ti ? (*ti).name : nullptr;
    BuildRunner *runner = ProjectSession_runner(session);
    ParseBridge *bridge = ProjectSession_parse(session);

    if (ch == (u32) 'b' || ch == (u32) 'r' || ch == (u32) 'p') {
        if (ParseBridge_hardCompileCount(bridge) > 0u) {
            ProjectSession_setStatus(session, "blocked: fix Tier 1 compile error first");
            return true;
        }
        (discard) ProjectSession_indexAndSync(session);
        ti = ProjectSession_targetAt(session, ProjectSession_selectedTarget(session));
        targetName = ti ? (*ti).name : nullptr;
        bool started = false;
        if (ch == (u32) 'b') {
            started = BuildRunner_startGraphBuild(runner, ProjectSession_rootPath(session),
                                                  ProjectSession_graphPath(session), targetName);
        } else if (ch == (u32) 'r' && targetName) {
            started = BuildRunner_startGraphRun(runner, ProjectSession_rootPath(session),
                                                ProjectSession_graphPath(session), targetName);
        } else if (ch == (u32) 'p' && targetName) {
            started = BuildRunner_startBox(runner, ProjectSession_rootPath(session), targetName);
        }
        if (started && outNextPage)
            *outNextPage = SEMICOLON_PAGE_CONSOLE;

        return true;
    }
    return false;
}
