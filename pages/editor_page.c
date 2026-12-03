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
 * numbers, 4-tier grammar diagnostic gutter markers (E/W/S/G), live syntax
 * highlighting via O(N+M) span cursor, entry-point-gated floating top-right
 * [run] and clickable [E!! W! S?] pills, and an optional bottom diagnostics
 * drawer for jumping straight to any error or warning line.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * MODULE: EditorPage (pages/editor_page.c)
 * ============================================================================
 * --FUNCTIONS----------------------------
 * public   EditorPage_paint          paints transparent code canvas and pills
 * public   EditorPage_paintEx        paints code canvas with optional diag drawer
 * public   EditorPage_handleEvent    handles caret motion, typing, and save
 * private  EditorPage_gutterForLine  returns diagnostic marker and color for line
 * private  EditorPage_penAtOffset    O(N+M) span cursor for syntax color
 * private  EditorPage_paintActionPills paints conditional [run] and [E!! W! S?]
 * private  EditorPage_paintDiagDrawer paints collapsible bottom diagnostics list
 * ============================================================================
 */

static utf8 EditorPage_gutterForLine(GrammarReport gram, u32 lineOneBased,
                                     u32 *outColor, string *outMessage)
{
    *outColor = 0x5C6370FFu;
    *outMessage = nullptr;
    if (!gram.pointer)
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
            *outMessage = (*d).message;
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

static TerminalPen EditorPage_penForHighlight(const ParseBridge *bridge, ParseHighlightKind kind)
{
    ParseTheme fallback = ParseTheme_default();
    const ParseTheme *theme = bridge ? ParseBridge_theme(bridge) : &fallback;
    ParseTokenColor slot = ParseTheme_slot(theme, kind);

    u16 st = TERMINAL_STYLE_NONE;
    if ((slot.style & PARSE_STYLE_DIM) != 0u)
        st = (u16) (st | TERMINAL_STYLE_DIM);

    if ((slot.style & PARSE_STYLE_BOLD) != 0u)
        st = (u16) (st | TERMINAL_STYLE_BOLD);

    if ((slot.style & PARSE_STYLE_UNDERLINE) != 0u)
        st = (u16) (st | TERMINAL_STYLE_UNDERLINE);

    if ((slot.style & PARSE_STYLE_ITALIC) != 0u)
        st = (u16) (st | TERMINAL_STYLE_ITALIC);

    u32 fg = (slot.fg == PARSE_COLOR_TRANSPARENT) ? TERMINAL_COLOR_DEFAULT : slot.fg;
    u32 bg = (slot.bg == PARSE_COLOR_TRANSPARENT) ? TERMINAL_COLOR_DEFAULT : slot.bg;
    return TerminalPen(st, fg, bg);
}

static TerminalPen EditorPage_penAtOffset(const ParseBridge *bridge, HighlightStream hl,
                                          bytes byteOff, u32 *ioSpanIdx)
{
    if (!hl.pointer || !ioSpanIdx)
        return EditorPage_penForHighlight(bridge, HL_KIND_NONE);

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
            return EditorPage_penForHighlight(bridge, sc.kind);

        return EditorPage_penForHighlight(bridge, HL_KIND_NONE);
    }
    *ioSpanIdx = idx;
    return EditorPage_penForHighlight(bridge, HL_KIND_NONE);
}

static fn EditorPage_paintActionPills(ProjectSession *session, TerminalCanvas *canvas, bool diagOpen)
{
    bytes width = TerminalCanvas_getWidth(canvas);
    ParseBridge *pb = ProjectSession_parse(session);
    u32 e1 = ParseBridge_hardCompileCount(pb);
    u32 e2 = ParseBridge_hardBehaviorCount(pb);
    u32 s3 = ParseBridge_suggestiveCount(pb);
    bool hasMain = ParseBridge_activeHasMain(pb);

    utf8 pill[64];
    snprintf(pill, sizeof(pill), "[%u!! %u! %u?]", e1, e2, s3);
    bytes pillLen = strlen(pill);
    string runText = "[run]";
    bytes runLen = strlen(runText);
    bytes totalW = hasMain ? (runLen + 3u + pillLen + 1u) : (pillLen + 1u);
    if (width <= totalW + 12u)
        return;

    bytes x = width - totalW;
    TerminalPen clearPill = TerminalPen(TERMINAL_STYLE_NONE, TERMINAL_COLOR_DEFAULT, TERMINAL_COLOR_DEFAULT);
    for (bytes cx = x > 1u ? (x - 1u) : 0u; cx < width; cx++)
        TerminalCanvas_glyph(canvas, cx, 0u, (u32) ' ', clearPill);

    bytes diagX = x;
    if (hasMain) {
        TerminalPen runPen = TerminalPen(TERMINAL_STYLE_BOLD, 0x79B86AFFu, TERMINAL_COLOR_DEFAULT);
        TerminalCanvas_glyph(canvas, x, 0u, 0xF04Bu, runPen);
        TerminalCanvas_text(canvas, x + 2u, 0u, runText, runLen, runPen);
        diagX = x + 2u + runLen + 1u;
    }

    u32 diagColor = e1 > 0u ? 0xFA6675FFu : (e2 > 0u ? 0xF2C55CFFu : 0x9AA2B2FFu);
    u16 diagStyle = diagOpen ? (TERMINAL_STYLE_BOLD | TERMINAL_STYLE_UNDERLINE) : TERMINAL_STYLE_NONE;
    TerminalPen diagPen = TerminalPen(diagStyle, diagColor, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_text(canvas, diagX, 0u, pill, pillLen, diagPen);
}

static fn EditorPage_paintDiagDrawer(GrammarReport gram, TerminalCanvas *canvas,
                                     bytes drawerY, bytes drawerH,
                                     u32 diagSelected, u32 diagScroll)
{
    bytes width = TerminalCanvas_getWidth(canvas);
    u32 total = gram.pointer ? GrammarReport_count(gram) : 0u;

    TerminalPen sepPen = TerminalPen(TERMINAL_STYLE_NONE, 0x5C677DFFu, TERMINAL_COLOR_DEFAULT);
    for (bytes c = 0u; c < width; c++)
        TerminalCanvas_glyph(canvas, c, drawerY, 0x2500u, sepPen);

    utf8 hdr[96];
    snprintf(hdr, sizeof(hdr), " Diagnostics (%u) [click row to jump, Esc/F4 close] ", total);
    bytes hLen = strlen(hdr);
    if (hLen + 4u < width) {
        TerminalPen hdrPen = TerminalPen(TERMINAL_STYLE_BOLD, 0xA88AF2FFu, TERMINAL_COLOR_DEFAULT);
        TerminalCanvas_text(canvas, 2u, drawerY, hdr, hLen, hdrPen);
    }

    bytes listH = drawerH > 1u ? (drawerH - 1u) : 0u;
    if (total == 0u) {
        if (listH > 0u) {
            TerminalPen okPen = TerminalPen(TERMINAL_STYLE_ITALIC, 0x79B86AFFu, TERMINAL_COLOR_DEFAULT);
            string okMsg = "No diagnostics in active file";
            TerminalCanvas_text(canvas, 2u, drawerY + 1u, okMsg, strlen(okMsg), okPen);
        }
        return;
    }

    for (bytes r = 0u; r < listH; r++) {
        u32 idx = diagScroll + (u32) r;
        if (idx >= total)
            break;

        const GrammarDiagnostic *d = GrammarReport_at(gram, idx);
        if (!d)
            continue;

        GrammarDiagnostic dc = *d;
        bool isSel = (idx == diagSelected);
        u32 rowBg = isSel ? 0x355884FFu : TERMINAL_COLOR_DEFAULT;
        if (isSel) {
            TerminalPen fillP = TerminalPen(TERMINAL_STYLE_NONE, 0xFFFFFFFFu, rowBg);
            for (bytes c = 0u; c < width; c++)
                TerminalCanvas_glyph(canvas, c, drawerY + 1u + r, (u32) ' ', fillP);
        }

        string badge = "!!";
        u32 fg = 0xFA6675FFu;
        if (dc.tier == GRAMMAR_TIER_HARD_BEHAVIOR) {
            badge = " !";
            fg = 0xF2C55CFFu;
        } else if (dc.tier == GRAMMAR_TIER_SUGGESTIVE) {
            badge = " ?";
            fg = 0x61AFEFFFu;
        } else if (dc.tier == GRAMMAR_TIER_PROSE_GRAMMAR) {
            badge = " G";
            fg = 0x56B6C2FFu;
        }

        utf8 loc[24];
        snprintf(loc, sizeof(loc), "L%-4u %s ", dc.loc.line, badge);
        TerminalPen badgePen = TerminalPen(TERMINAL_STYLE_BOLD, fg, rowBg);
        bytes locLen = strlen(loc);
        TerminalCanvas_text(canvas, 2u, drawerY + 1u + r, loc, locLen, badgePen);

        bytes msgX = 2u + locLen;
        if (msgX < width && (*d).message[0] != 0) {
            bytes avail = width - msgX;
            bytes mLen = strlen((*d).message);
            if (mLen > avail)
                mLen = avail;

            TerminalPen msgPen = TerminalPen(isSel ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_NONE,
                                             isSel ? 0xFFFFFFFFu : 0xD8DEE9FFu, rowBg);
            TerminalCanvas_text(canvas, msgX, drawerY + 1u + r, (*d).message, mLen, msgPen);
        }
    }
}

fn EditorPage_paintEx(ProjectSession *session, TerminalCanvas *canvas, bool focused,
                      bool diagOpen, u32 diagSelected, u32 diagScroll)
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
        string msg = "Select a file from the left tree or press Ctrl+P to search everywhere";
        TerminalCanvas_text(canvas, 3u, height / 2u, msg, strlen(msg), emptyPen);
        return;
    }

    ParseBridge *bridge = ProjectSession_parse(session);
    ParseFileResult res = ParseBridge_activeResult(bridge);
    HighlightStream hl = res.pointer ? ParseFileResult_highlights(res) : HighlightStream_zero();
    GrammarReport gram = res.pointer ? ParseFileResult_grammar(res) : GrammarReport_zero();

    bytes drawerH = (diagOpen && height >= 10u) ? 6u : 0u;
    bytes codeRows = height > (drawerH + 1u) ? (height - drawerH - 1u) : 1u;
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
        u32 lnFg = theme ? (*theme).lineNumberFg : 0x727885FFu;
        u32 curLnFg = theme ? (*theme).caretLineNumberFg : 0xC6CAD3FFu;
        utf8 gutter[16];
        snprintf(gutter, sizeof(gutter), "%4u. %c ", lineIdx + 1u, marker);
        bool isCur = (lineIdx == (*buf).cursorLine);
        u16 gStyle = isCur ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_NONE;
        u32 gFg = (marker != ' ') ? markerColor : (isCur ? curLnFg : lnFg);
        TerminalPen gutterPen = TerminalPen(gStyle, gFg, TERMINAL_COLOR_DEFAULT);
        TerminalCanvas_text(canvas, 0u, row, gutter, strlen(gutter), gutterPen);

        bytes start = 0u;
        bytes len = 0u;
        if (!FileBuffer_lineSlice(buf, lineIdx, &start, &len))
            continue;

        string data = (*buf).data ? (*buf).data : "";
        bytes colLimit = width > gutterW ? (width - gutterW) : 0u;
        bytes vcol = 0u;
        for (bytes b = 0u; b < len && vcol < colLimit; b++) {
            bool isCaret = focused && isCur && b == (bytes) (*buf).cursorCol;
            u8 ch = (u8) data[start + b];
            TerminalPen pen = EditorPage_penAtOffset(bridge, hl, start + b, &spanIdx);
            pen.bg = TERMINAL_COLOR_DEFAULT;
            if (ch == (u8) '\t') {
                bytes tabSpaces = 4u - (vcol % 4u);
                for (bytes s = 0u; s < tabSpaces && vcol < colLimit; s++) {
                    TerminalPen tpen = pen;
                    if (isCaret && s == 0u)
                        tpen.style = (u16) (tpen.style | TERMINAL_STYLE_REVERSE);

                    TerminalCanvas_glyph(canvas, gutterW + vcol, row, (u32) ' ', tpen);
                    vcol = vcol + 1u;
                }
            } else {
                if (isCaret)
                    pen.style = (u16) (pen.style | TERMINAL_STYLE_REVERSE);

                TerminalCanvas_glyph(canvas, gutterW + vcol, row, (u32) ch, pen);
                vcol = vcol + 1u;
            }
        }
        if (focused && isCur && (bytes) (*buf).cursorCol >= len && vcol < colLimit) {
            TerminalPen caretPen = TerminalPen(TERMINAL_STYLE_REVERSE, 0xA88AF2FFu, TERMINAL_COLOR_DEFAULT);
            TerminalCanvas_glyph(canvas, gutterW + vcol, row, (u32) ' ', caretPen);
        }
    }

    EditorPage_paintActionPills(session, canvas, diagOpen);

    if (drawerH > 0u) {
        EditorPage_paintDiagDrawer(gram, canvas, height - drawerH, drawerH, diagSelected, diagScroll);
    } else if (activeHint) {
        TerminalPen hintPen = TerminalPen(TERMINAL_STYLE_ITALIC, activeHintColor, TERMINAL_COLOR_DEFAULT);
        TerminalCanvas_text(canvas, 2u, height - 1u, activeHint, strlen(activeHint), hintPen);
    }
}

fn EditorPage_paint(ProjectSession *session, TerminalCanvas *canvas, bool focused)
{
    EditorPage_paintEx(session, canvas, focused, false, 0u, 0u);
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
