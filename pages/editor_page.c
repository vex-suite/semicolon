#include "vex.h"
#include "pages/pages.h"
#include "format/terminal_color.h"
#include "format/terminal_style.h"

#include <stdio.h>
#include <string.h>

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: EditorPage
 * ============================================================================
 * Semicolon's transparent, borderless code editor page. Renders dotted line
 * numbers, 4-tier grammar diagnostic gutter markers (E/W/S/G), live 13-language
 * syntax highlighting via O(N+M) span cursor, floating top-right [run] and
 * diagnostic pills, and a transparent bottom diagnostic hint when applicable.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * MODULE: EditorPage (pages/editor_page.c)
 * ============================================================================
 * --FUNCTIONS----------------------------
 * public   EditorPage_paint          paints transparent code canvas and pills
 * public   EditorPage_handleEvent    handles caret motion, typing, and save
 * private  EditorPage_gutterForLine  returns diagnostic marker and color for line
 * private  EditorPage_penAtOffset    O(N+M) span cursor for syntax color
 * ============================================================================
 */

static utf8 EditorPage_gutterForLine(const GrammarReport *gram, u32 lineOneBased,
                                     u32 *outColor, string *outMessage)
{
    *outColor = 0x5C6370FFu;
    *outMessage = nullptr;
    if (!gram)
        return ' ';

    u32 count = GrammarReport_count(gram);
    u32 bestTier = 99u;
    utf8 marker = ' ';
    for (u32 i = 0u; i < count; i++) {
        const GrammarDiagnostic *d = GrammarReport_at(gram, i);
        if (!d)
            continue;

        GrammarDiagnostic dc = *d;
        if (dc.loc.line != lineOneBased)
            continue;

        if ((u32) dc.tier < bestTier) {
            bestTier = (u32) dc.tier;
            *outMessage = dc.message;
            if (dc.tier == GRAMMAR_TIER_HARD_COMPILE) {
                marker = 'E';
                *outColor = 0xE06C75FFu;
            } else if (dc.tier == GRAMMAR_TIER_HARD_BEHAVIOR) {
                marker = 'W';
                *outColor = 0xE5C07BFFu;
            } else if (dc.tier == GRAMMAR_TIER_SUGGESTIVE) {
                marker = 'S';
                *outColor = 0x61AFEFFFu;
            } else {
                marker = 'G';
                *outColor = 0x56B6C2FFu;
            }
        }
    }
    return marker;
}

static TerminalPen EditorPage_penAtOffset(const ParseBridge *bridge, const HighlightStream *hl,
                                          bytes byteOff, u32 *ioSpanIdx)
{
    if (!hl || !ioSpanIdx)
        return ParseBridge_penForHighlight(bridge, HL_KIND_NONE);

    u32 count = HighlightStream_count(hl);
    u32 idx = *ioSpanIdx;
    while (idx < count) {
        const ParseHighlightSpan *sp = HighlightStream_at(hl, idx);
        if (!sp)
            break;

        ParseHighlightSpan sc = *sp;
        if ((bytes) sc.byteEnd <= byteOff) {
            idx = idx + 1u;
            continue;
        }
        *ioSpanIdx = idx;
        if (byteOff >= (bytes) sc.byteStart && byteOff < (bytes) sc.byteEnd)
            return ParseBridge_penForHighlight(bridge, sc.kind);

        return ParseBridge_penForHighlight(bridge, HL_KIND_NONE);
    }
    *ioSpanIdx = idx;
    return ParseBridge_penForHighlight(bridge, HL_KIND_NONE);
}

static fn EditorPage_paintActionPills(ProjectSession *session, TerminalCanvas *canvas)
{
    bytes width = TerminalCanvas_getWidth(canvas);
    ParseBridge *pb = ProjectSession_parse(session);
    u32 e1 = ParseBridge_hardCompileCount(pb);
    u32 e2 = ParseBridge_hardBehaviorCount(pb);
    u32 s3 = ParseBridge_suggestiveCount(pb);

    utf8 pill[64];
    snprintf(pill, sizeof(pill), "[%u!! %u! %u?]", e1, e2, s3);
    bytes pillLen = strlen(pill);
    string runText = "[run]";
    bytes runLen = strlen(runText);
    bytes totalW = runLen + 3u + pillLen + 1u;
    if (width <= totalW + 12u)
        return;

    bytes x = width - totalW;
    TerminalPen runPen = TerminalPen(TERMINAL_STYLE_BOLD, 0x79B86AFFu, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_glyph(canvas, x, 0u, 0xF04Bu, runPen);
    TerminalCanvas_text(canvas, x + 2u, 0u, runText, runLen, runPen);

    u32 diagColor = e1 > 0u ? 0xE06C75FFu : (e2 > 0u ? 0xE5B84BFFu : 0x7F848EFFu);
    TerminalPen diagPen = TerminalPen(TERMINAL_STYLE_DIM, diagColor, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_text(canvas, x + 2u + runLen + 1u, 0u, pill, pillLen, diagPen);
}

fn EditorPage_paint(ProjectSession *session, TerminalCanvas *canvas, bool focused)
{
    if (!session || !canvas)
        return;

    bytes width = TerminalCanvas_getWidth(canvas);
    bytes height = TerminalCanvas_getHeight(canvas);
    if (width < 10u || height < 3u)
        return;

    TerminalPen clearPen = TerminalPen(TERMINAL_STYLE_NONE, TERMINAL_COLOR_DEFAULT, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_fill(canvas, (u32) ' ', clearPen);

    FileBuffer *buf = ProjectSession_buffer(session);
    if (!buf || !(*buf).loaded) {
        TerminalPen emptyPen = TerminalPen(TERMINAL_STYLE_DIM, 0x7F848EFFu, TERMINAL_COLOR_DEFAULT);
        string msg = "Select a file from the left tree or pass --file <path>";
        TerminalCanvas_text(canvas, 3u, height / 2u, msg, strlen(msg), emptyPen);
        return;
    }

    ParseBridge *bridge = ProjectSession_parse(session);
    const ParseFileResult *res = ParseBridge_activeResult(bridge);
    const HighlightStream *hl = res ? ParseFileResult_highlights(res) : nullptr;
    const GrammarReport *gram = res ? ParseFileResult_grammar(res) : nullptr;

    bytes codeRows = height > 1u ? height - 1u : 1u;
    if ((*buf).cursorLine < (*buf).scrollTop)
        (*buf).scrollTop = (*buf).cursorLine;

    if ((*buf).cursorLine >= (*buf).scrollTop + (u32) codeRows)
        (*buf).scrollTop = (*buf).cursorLine - (u32) codeRows + 1u;

    u32 totalLines = FileBuffer_lineCount(buf);
    bytes gutterW = 8u;
    string activeHint = nullptr;
    u32 activeHintColor = 0x7F848EFFu;
    u32 spanIdx = 0u;

    for (bytes row = 0u; row < codeRows; row++) {
        u32 lineIdx = (*buf).scrollTop + (u32) row;
        if (lineIdx >= totalLines)
            break;

        u32 markerColor = 0x5C6370FFu;
        string lineMsg = nullptr;
        utf8 marker = EditorPage_gutterForLine(gram, lineIdx + 1u, &markerColor, &lineMsg);
        if (lineIdx == (*buf).cursorLine && lineMsg) {
            activeHint = lineMsg;
            activeHintColor = markerColor;
        }

        const ParseTheme *theme = ParseBridge_theme(bridge);
        u32 lnFg = theme ? (*theme).lineNumberFg : 0x4B5059FFu;
        u32 curLnFg = theme ? (*theme).caretLineNumberFg : 0xA1A3ABFFu;
        utf8 gutter[16];
        snprintf(gutter, sizeof(gutter), "%4u. %c ", lineIdx + 1u, marker);
        bool isCur = (lineIdx == (*buf).cursorLine);
        u16 gStyle = isCur ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_DIM;
        u32 gFg = (marker != ' ') ? markerColor : (isCur ? curLnFg : lnFg);
        TerminalPen gutterPen = TerminalPen(gStyle, gFg, TERMINAL_COLOR_DEFAULT);
        TerminalCanvas_text(canvas, 0u, row, gutter, strlen(gutter), gutterPen);

        bytes start = 0u;
        bytes len = 0u;
        if (!FileBuffer_lineSlice(buf, lineIdx, &start, &len))
            continue;

        string data = (*buf).data ? (*buf).data : "";
        bytes colLimit = width > gutterW ? (width - gutterW) : 0u;
        for (bytes c = 0u; c < colLimit; c++) {
            bool isCaret = focused && isCur && c == (bytes) (*buf).cursorCol;
            if (c < len) {
                u8 ch = (u8) data[start + c];
                u32 cp = (ch == (u8) '\t') ? (u32) ' ' : (u32) ch;
                TerminalPen pen = EditorPage_penAtOffset(bridge, hl, start + c, &spanIdx);
                pen.bg = TERMINAL_COLOR_DEFAULT;
                if (isCaret)
                    pen.style = (u16) (pen.style | TERMINAL_STYLE_REVERSE);

                TerminalCanvas_glyph(canvas, gutterW + c, row, cp, pen);
            } else if (isCaret) {
                TerminalPen caretPen = TerminalPen(TERMINAL_STYLE_REVERSE, 0xA88AF2FFu, TERMINAL_COLOR_DEFAULT);
                TerminalCanvas_glyph(canvas, gutterW + c, row, (u32) ' ', caretPen);
            }
        }
    }

    EditorPage_paintActionPills(session, canvas);

    if (activeHint) {
        TerminalPen hintPen = TerminalPen(TERMINAL_STYLE_ITALIC, activeHintColor, TERMINAL_COLOR_DEFAULT);
        TerminalCanvas_text(canvas, 2u, height - 1u, activeHint, strlen(activeHint), hintPen);
    }
}

bool EditorPage_handleEvent(ProjectSession *session, const SemicolonEvent *ev,
                            SemicolonPageId *outNextPage)
{
    (discard) outNextPage;
    if (!session || !ev)
        return false;

    FileBuffer *buf = ProjectSession_buffer(session);
    if (!buf || !(*buf).loaded)
        return false;

    u32 kind = (*ev).kind;
    if (kind == SEMICOLON_KEY_UP) {
        FileBuffer_moveCursor(buf, -1, 0);
        return true;
    }
    if (kind == SEMICOLON_KEY_DOWN) {
        FileBuffer_moveCursor(buf, 1, 0);
        return true;
    }
    if (kind == SEMICOLON_KEY_LEFT) {
        FileBuffer_moveCursor(buf, 0, -1);
        return true;
    }
    if (kind == SEMICOLON_KEY_RIGHT) {
        FileBuffer_moveCursor(buf, 0, 1);
        return true;
    }
    if (kind == SEMICOLON_KEY_CHAR) {
        if (FileBuffer_insertChar(buf, (utf8) (*ev).codepoint)) {
            (discard) ParseBridge_reparseActive(ProjectSession_parse(session), buf);
            return true;
        }
    }
    if (kind == SEMICOLON_KEY_ENTER) {
        if (FileBuffer_newline(buf)) {
            (discard) ParseBridge_reparseActive(ProjectSession_parse(session), buf);
            return true;
        }
    }
    if (kind == SEMICOLON_KEY_BACKSPACE) {
        if (FileBuffer_backspace(buf)) {
            (discard) ParseBridge_reparseActive(ProjectSession_parse(session), buf);
            return true;
        }
    }
    if (kind == SEMICOLON_KEY_CTRL_S) {
        (discard) ProjectSession_saveActive(session);
        return true;
    }
    return false;
}
