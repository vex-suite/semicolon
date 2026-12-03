#include "vex.h"
#include "pages/pages.h"
#include "nio/semicolon_memory.h"
#include "format/terminal_color.h"
#include "format/terminal_style.h"

#include <stdio.h>
#include <string.h>

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: SemicolonApp
 * ============================================================================
 * Transparent, borderless terminal shell implementing Semicolon's visual
 * layout: minimal [;] header and white open file tabs with middle-click close,
 * collapsible Nerd-Font hierarchical file tree with 3-cell vertical divider
 * handle, active page dispatch (EditorPage with diagnostics drawer, BuildPage,
 * ConsolePage), floating Search Everywhere palette (Ctrl+P / Ctrl+K / Ctrl+F),
 * and bottom breadcrumb status bar.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * CLASS: SemicolonApp (pages/shell_app.c)
 * ============================================================================
 * --CONSTRUCTORS-------------------------
 * public   SemicolonApp_5          wires host, session, search, initial file
 *
 * --FUNCTIONS----------------------------
 * public   SemicolonApp_destroy    releases host, session, and search engine
 * public   SemicolonApp_render     paints chrome, tree, divider, page, overlay
 * public   SemicolonApp_handleEvent handles mouse, search, drawer, rail, pages
 * public   SemicolonApp_run        opens TTY and runs dirty-driven event loop
 * public   SemicolonApp_dump       renders once and dumps plain rows to FILE
 * private  SemicolonApp_paintChrome paints [;] toggle and open file tabs
 * private  SemicolonApp_paintRail   paints collapsible Nerd-Font folder tree
 * private  SemicolonApp_paintStatus paints breadcrumb path and language info
 * private  SemicolonApp_handleMouse handles clicks, divider drag, wheel, drawer
 * private  SemicolonApp_activateHit opens file/line or runs action from Search
 * ============================================================================
 */

;;GETTER
SemicolonPageId SemicolonApp_page(const SemicolonApp *self)
{
    if (!self)
        return SEMICOLON_PAGE_EDITOR;

    return (*self).page;
}

;;GETTER
ProjectSession *SemicolonApp_session(SemicolonApp *self)
{
    if (!self)
        return nullptr;

    return (*self).session;
}

;;GETTER
TtyHost *SemicolonApp_host(SemicolonApp *self)
{
    if (!self)
        return nullptr;

    return (*self).host;
}

;;GETTER
SearchEverywhere *SemicolonApp_search(SemicolonApp *self)
{
    if (!self)
        return nullptr;

    return (*self).search;
}

;;GETTER
bool SemicolonApp_diagDrawerOpen(const SemicolonApp *self)
{
    if (!self)
        return false;

    return (*self).diagDrawerOpen;
}

;;SETTER
fn SemicolonApp_setPage(SemicolonApp *self, SemicolonPageId page)
{
    if (!self)
        return;

    (*self).page = page;
}

;;CONSTRUCTOR
SemicolonApp *SemicolonApp_5(string rootPath, string initialFile,
                             bytes width, bytes height, bool headless)
{
    SemicolonApp *self = (SemicolonApp*) Memory_alloc(0u, Semicolon_arena(), sizeof(SemicolonApp));
    if (!self)
        return nullptr;

    memset(self, 0, sizeof(SemicolonApp));
    (*self).host = TtyHost(width, height, headless);
    (*self).session = ProjectSession(rootPath);
    (*self).search = SearchEverywhere();
    (*self).page = SEMICOLON_PAGE_EDITOR;
    (*self).railVisible = true;
    (*self).railWidth = 30u;
    (*self).railFocused = false;
    (*self).dividerHovered = false;
    (*self).dividerDragging = false;
    (*self).diagDrawerOpen = false;
    (*self).diagSelected = 0u;
    (*self).diagScroll = 0u;
    (*self).running = false;

    if (!(*self).host || !(*self).session || !(*self).search) {
        SemicolonApp_destroy(self);
        return nullptr;
    }

    (discard) ProjectSession_scan((*self).session);
    if (initialFile && initialFile[0] != 0) {
        (discard) ProjectSession_openFile((*self).session, initialFile);
    } else {
        u32 count = ProjectSession_fileCount((*self).session);
        for (u32 i = 0u; i < count; i++) {
            const WorkspaceFile *wf = ProjectSession_fileAt((*self).session, i);
            if (wf && !(*wf).isDir) {
                (discard) ProjectSession_openFileIndex((*self).session, i);
                break;
            }
        }
    }

    return self;
}

;;DECONSTRUCT
fn SemicolonApp_destroy(SemicolonApp *self)
{
    if (!self)
        return;

    if ((*self).search)
        SearchEverywhere_destroy((*self).search);

    if ((*self).host)
        TtyHost_destroy((*self).host);

    if ((*self).session)
        ProjectSession_destroy((*self).session);

    MemoryArena_free(Semicolon_arena(), self);
}

static bytes SemicolonApp_effectiveRailWidth(const SemicolonApp *self, bytes totalW)
{
    if (!self || !(*self).railVisible || totalW <= 36u)
        return 0u;

    bytes rw = (*self).railWidth;
    if (rw < 18u)
        rw = 18u;

    if (rw > totalW - 20u)
        rw = totalW - 20u;

    return rw;
}

static fn SemicolonApp_jumpToLine(SemicolonApp *self, u32 oneBasedLine)
{
    FileBuffer *buf = ProjectSession_buffer((*self).session);
    if (!buf || !(*buf).loaded)
        return;

    u32 target = oneBasedLine > 0u ? (oneBasedLine - 1u) : 0u;
    FileBuffer_moveCursor(buf, (i32) target - (i32) (*buf).cursorLine,
                          -(i32) (*buf).cursorCol);
    (*self).railFocused = false;
    (*self).page = SEMICOLON_PAGE_EDITOR;
}

static fn SemicolonApp_activateSearchHit(SemicolonApp *self, const SearchHit *hit)
{
    if (!self || !hit)
        return;

    SearchHit copy = *hit;
    SearchEverywhere_close((*self).search);

    if (copy.kind == SEARCH_HIT_ACTION) {
        if (copy.actionId == SEARCH_ACTION_TOGGLE_DIAG) {
            (*self).diagDrawerOpen = !(*self).diagDrawerOpen;
            (*self).diagSelected = 0u;
            (*self).diagScroll = 0u;
        } else if (copy.actionId == SEARCH_ACTION_BUILD || copy.actionId == SEARCH_ACTION_RUN) {
            SemicolonEvent synthetic;
            memset(&synthetic, 0, sizeof(synthetic));
            synthetic.kind = SEMICOLON_KEY_CHAR;
            synthetic.codepoint = (copy.actionId == SEARCH_ACTION_BUILD) ? (u32) 'b' : (u32) 'r';
            SemicolonPageId next = (*self).page;
            (discard) BuildPage_handleEvent((*self).session, &synthetic, &next);
            (*self).page = next;
        } else if (copy.actionId == SEARCH_ACTION_TOGGLE_RAIL) {
            (*self).railVisible = !(*self).railVisible;
            if (!(*self).railVisible)
                (*self).railFocused = false;
        } else if (copy.actionId == SEARCH_ACTION_SAVE) {
            (discard) ProjectSession_saveActive((*self).session);
        } else if (copy.actionId == SEARCH_ACTION_PAGE_EDITOR) {
            (*self).page = SEMICOLON_PAGE_EDITOR;
        } else if (copy.actionId == SEARCH_ACTION_PAGE_BUILD) {
            (*self).page = SEMICOLON_PAGE_BUILD;
        } else if (copy.actionId == SEARCH_ACTION_PAGE_CONS) {
            (*self).page = SEMICOLON_PAGE_CONSOLE;
        } else if (copy.actionId == SEARCH_ACTION_REINDEX) {
            (discard) ProjectSession_indexAndSync((*self).session);
        } else if (copy.actionId == SEARCH_ACTION_REFRESH) {
            (discard) SearchEverywhere_refreshIndex((*self).search, (*self).session);
        } else if (copy.actionId == SEARCH_ACTION_QUIT) {
            (*self).running = false;
        }
        return;
    }

    if (copy.absPath[0] != 0) {
        if (ProjectSession_openFile((*self).session, copy.absPath)) {
            (*self).railFocused = false;
            (*self).page = SEMICOLON_PAGE_EDITOR;
            if (copy.line > 0u)
                SemicolonApp_jumpToLine(self, copy.line);
        }
    }
}

static fn SemicolonApp_paintChrome(SemicolonApp *self, TerminalCanvas *canvas, bytes railW)
{
    bytes w = TerminalCanvas_getWidth(canvas);
    TerminalPen clearPen = TerminalPen(TERMINAL_STYLE_NONE, TERMINAL_COLOR_DEFAULT, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_fill(canvas, (u32) ' ', clearPen);

    TerminalPen brandPen = TerminalPen(TERMINAL_STYLE_BOLD, 0xA88AF2FFu, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_text(canvas, 1u, 0u, "[;]", 3u, brandPen);

    ProjectSession *session = (*self).session;
    u32 tabCount = ProjectSession_tabCount(session);
    u32 activeTab = ProjectSession_activeTab(session);
    bytes tx = railW > 0u ? (railW + 2u) : 6u;
    for (u32 t = 0u; t < tabCount && tx + 8u < w; t++) {
        const OpenTab *tab = ProjectSession_tabAt(session, t);
        if (!tab)
            continue;

        bytes nlen = strlen((*tab).baseName);
        if (nlen > 18u)
            nlen = 18u;

        if (tx + nlen + 6u > w)
            break;

        bool isAct = (t == activeTab);
        TerminalPen bracketPen = TerminalPen(TERMINAL_STYLE_NONE,
                                             isAct ? 0x8E96A6FFu : 0x6D7585FFu,
                                             TERMINAL_COLOR_DEFAULT);
        TerminalPen iconPen = TerminalPen(isAct ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_NONE,
                                          (*tab).iconColor, TERMINAL_COLOR_DEFAULT);
        TerminalPen namePen = isAct
            ? TerminalPen(TERMINAL_STYLE_BOLD | TERMINAL_STYLE_UNDERLINE, 0xFFFFFFFFu, TERMINAL_COLOR_DEFAULT)
            : TerminalPen(TERMINAL_STYLE_NONE, 0xE5E9F0FFu, TERMINAL_COLOR_DEFAULT);
        TerminalPen closePen = TerminalPen(TERMINAL_STYLE_NONE, 0x9AA2B2FFu, TERMINAL_COLOR_DEFAULT);

        TerminalCanvas_glyph(canvas, tx, 0u, (u32) '[', bracketPen);
        TerminalCanvas_glyph(canvas, tx + 1u, 0u, (*tab).iconGlyph, iconPen);
        TerminalCanvas_text(canvas, tx + 3u, 0u, (*tab).baseName, nlen, namePen);
        TerminalCanvas_glyph(canvas, tx + 4u + nlen, 0u, 0x00D7u, closePen);
        TerminalCanvas_glyph(canvas, tx + 5u + nlen, 0u, (u32) ']', bracketPen);
        tx = tx + 7u + nlen;
    }
}

static fn SemicolonApp_paintRail(SemicolonApp *self, TerminalCanvas *canvas)
{
    bytes w = TerminalCanvas_getWidth(canvas);
    bytes h = TerminalCanvas_getHeight(canvas);
    TerminalPen clearPen = TerminalPen(TERMINAL_STYLE_NONE, TERMINAL_COLOR_DEFAULT, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_fill(canvas, (u32) ' ', clearPen);

    ProjectSession *session = (*self).session;
    u32 count = ProjectSession_fileCount(session);
    u32 sel = ProjectSession_selectedFile(session);
    u32 scroll = ProjectSession_railScroll(session);
    u32 maxScroll = (count > (u32) h) ? (count - (u32) h) : 0u;
    if (scroll > maxScroll) {
        scroll = maxScroll;
        ProjectSession_setRailScroll(session, scroll);
    }

    for (bytes row = 0u; row < h; row++) {
        u32 idx = scroll + (u32) row;
        if (idx >= count)
            break;

        const WorkspaceFile *wf = ProjectSession_fileAt(session, idx);
        if (!wf)
            continue;

        bool isSel = (idx == sel);
        u32 rowBg = TERMINAL_COLOR_DEFAULT;
        if (isSel) {
            rowBg = (*self).railFocused ? 0x355884FFu : 0x2B476BFFu;
            TerminalPen rowFillPen = TerminalPen(TERMINAL_STYLE_NONE, TERMINAL_COLOR_DEFAULT, rowBg);
            for (bytes cx = 0u; cx < w; cx++)
                TerminalCanvas_glyph(canvas, cx, row, (u32) ' ', rowFillPen);
        }

        bytes indent = 1u + (bytes) ((*wf).depth * 2u);
        if (indent + 4u >= w)
            indent = w > 5u ? (w - 5u) : 0u;

        u16 baseStyle = isSel ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_NONE;
        u32 chevFg = isSel ? 0x99C7FFFFu : 0x858E9EFFu;
        TerminalPen chevPen = TerminalPen(TERMINAL_STYLE_NONE, chevFg, rowBg);
        if ((*wf).isDir)
            TerminalCanvas_glyph(canvas, indent, row, (*wf).expanded ? 0x2304u : 0x203Au, chevPen);

        TerminalPen iconPen = TerminalPen(isSel ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_NONE,
                                          (*wf).iconColor, rowBg);
        TerminalCanvas_glyph(canvas, indent + 2u, row, (*wf).iconGlyph, iconPen);

        u32 nameFg = (*wf).isDir ? 0xD6C98AFFu : TERMINAL_COLOR_DEFAULT;
        if (isSel)
            nameFg = 0xFFFFFFFFu;

        TerminalPen namePen = TerminalPen(baseStyle, nameFg, rowBg);
        bytes textX = indent + 4u;
        if (textX < w) {
            bytes avail = w - textX;
            bytes nlen = strlen((*wf).baseName);
            if (nlen > avail && avail > 1u) {
                TerminalCanvas_text(canvas, textX, row, (*wf).baseName, avail - 1u, namePen);
                TerminalCanvas_glyph(canvas, textX + avail - 1u, row, 0x2026u, namePen);
            } else {
                TerminalCanvas_text(canvas, textX, row, (*wf).baseName, nlen, namePen);
            }
        }
    }
}

static fn SemicolonApp_paintStatus(SemicolonApp *self, TerminalCanvas *canvas)
{
    bytes w = TerminalCanvas_getWidth(canvas);
    TerminalPen clearPen = TerminalPen(TERMINAL_STYLE_NONE, TERMINAL_COLOR_DEFAULT, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_fill(canvas, (u32) ' ', clearPen);

    ProjectSession *session = (*self).session;
    FileBuffer *buf = ProjectSession_buffer(session);
    ParseBridge *pb = ProjectSession_parse(session);

    bytes x = 1u;
    TerminalPen dimPen = TerminalPen(TERMINAL_STYLE_NONE, 0x8C94A6FFu, TERMINAL_COLOR_DEFAULT);
    TerminalPen projPen = TerminalPen(TERMINAL_STYLE_BOLD, 0xA88AF2FFu, TERMINAL_COLOR_DEFAULT);
    TerminalPen segPen = TerminalPen(TERMINAL_STYLE_NONE, 0x5CA9FFFFu, TERMINAL_COLOR_DEFAULT);

    string proj = ProjectSession_projectName(session);
    TerminalCanvas_text(canvas, x, 0u, proj, strlen(proj), projPen);
    x = x + strlen(proj);

    if ((*buf).loaded && (*buf).relPath[0] != 0) {
        string p = (*buf).relPath;
        while (*p != 0 && x + 4u < w) {
            TerminalCanvas_text(canvas, x, 0u, " ", 1u, dimPen);
            TerminalCanvas_glyph(canvas, x + 1u, 0u, 0x203Au, dimPen);
            TerminalCanvas_text(canvas, x + 2u, 0u, " ", 1u, dimPen);
            x = x + 3u;

            string slash = strchr(p, '/');
            bytes slen = slash ? (bytes) (slash - p) : strlen(p);
            if (x + slen >= w)
                break;

            TerminalCanvas_text(canvas, x, 0u, p, slen, segPen);
            x = x + slen;
            if (!slash)
                break;

            p = slash + 1;
        }
        if ((*buf).dirty && x + 2u < w) {
            TerminalPen dirtyPen = TerminalPen(TERMINAL_STYLE_BOLD, 0xE5B84BFFu, TERMINAL_COLOR_DEFAULT);
            TerminalCanvas_text(canvas, x, 0u, "*", 1u, dirtyPen);
        }
    }

    ParseLangVersion activeVer = ParseBridge_activeVersion(pb);
    string langBadge = (activeVer != PARSE_VER_AUTO)
        ? ParseLangVersion_name(activeVer)
        : ParseLangId_name(ParseBridge_activeLang(pb));
    utf8 right[128];
    snprintf(right, sizeof(right), "[%s] [%u:%u] [utf-8] ",
             langBadge,
             (*buf).cursorLine + 1u, (*buf).cursorCol + 1u);
    bytes rlen = strlen(right);
    if (w > rlen + 4u)
        TerminalCanvas_text(canvas, w - rlen, 0u, right, rlen, dimPen);
}

static fn SemicolonApp_paintSearch(const SearchEverywhere *se, TerminalCanvas *canvas)
{
    if (!se || !canvas || !SearchEverywhere_isOpen(se))
        return;

    bytes totalW = TerminalCanvas_getWidth(canvas);
    bytes totalH = TerminalCanvas_getHeight(canvas);
    if (totalW < 36u || totalH < 12u)
        return;

    bytes boxW = (totalW * 3u) / 4u;
    if (boxW > 88u)
        boxW = 88u;

    if (boxW < 42u && totalW >= 44u)
        boxW = 42u;

    bytes boxH = 16u;
    if (boxH + 2u > totalH)
        boxH = totalH - 2u;

    bytes ox = (totalW - boxW) / 2u;
    bytes oy = (totalH - boxH) / 3u;
    if (oy < 1u)
        oy = 1u;

    u32 bg = 0x1E222AFFu;
    u32 borderFg = 0x5C677DFFu;
    u32 selBg = 0x355884FFu;
    TerminalPen bgPen = TerminalPen(TERMINAL_STYLE_NONE, 0xE5E9F0FFu, bg);
    TerminalPen borderPen = TerminalPen(TERMINAL_STYLE_NONE, borderFg, bg);

    for (bytes r = 0u; r < boxH; r++) {
        for (bytes c = 0u; c < boxW; c++) {
            u32 g = (u32) ' ';
            TerminalPen p = bgPen;
            if (r == 0u && c == 0u) {
                g = 0x256Du;
                p = borderPen;
            } else if (r == 0u && c == boxW - 1u) {
                g = 0x256Eu;
                p = borderPen;
            } else if (r == boxH - 1u && c == 0u) {
                g = 0x2570u;
                p = borderPen;
            } else if (r == boxH - 1u && c == boxW - 1u) {
                g = 0x256Fu;
                p = borderPen;
            } else if (r == 0u || r == boxH - 1u) {
                g = 0x2500u;
                p = borderPen;
            } else if (c == 0u || c == boxW - 1u) {
                g = 0x2502u;
                p = borderPen;
            }
            TerminalCanvas_glyph(canvas, ox + c, oy + r, g, p);
        }
    }

    static const string TABS[] = { "All", "Files", "Symbols", "Text", "Actions" };
    bytes tx = ox + 2u;
    u32 curScope = (u32) SearchEverywhere_scope(se);
    for (u32 t = 0u; t < 5u; t++) {
        bool act = (curScope == t);
        TerminalPen tPen = act
            ? TerminalPen(TERMINAL_STYLE_BOLD | TERMINAL_STYLE_UNDERLINE, 0xFFFFFFFFu, selBg)
            : TerminalPen(TERMINAL_STYLE_NONE, 0x9AA2B2FFu, bg);
        utf8 label[24];
        snprintf(label, sizeof(label), " %s ", TABS[t]);
        bytes llen = strlen(label);
        if (tx + llen + 1u < ox + boxW - 2u) {
            TerminalCanvas_text(canvas, tx, oy + 1u, label, llen, tPen);
            tx = tx + llen + 1u;
        }
    }

    string q = SearchEverywhere_query(se);
    bytes qLen = strlen(q);
    TerminalPen promptPen = TerminalPen(TERMINAL_STYLE_BOLD, 0xA88AF2FFu, bg);
    TerminalCanvas_text(canvas, ox + 2u, oy + 2u, "> ", 2u, promptPen);
    TerminalPen qPen = TerminalPen(TERMINAL_STYLE_BOLD, 0xFFFFFFFFu, bg);
    bytes maxQ = boxW > 24u ? (boxW - 24u) : 10u;
    bytes showQ = qLen < maxQ ? qLen : maxQ;
    if (showQ > 0u)
        TerminalCanvas_text(canvas, ox + 4u, oy + 2u, q, showQ, qPen);

    TerminalPen caretPen = TerminalPen(TERMINAL_STYLE_REVERSE, 0xA88AF2FFu, bg);
    TerminalCanvas_glyph(canvas, ox + 4u + showQ, oy + 2u, (u32) ' ', caretPen);

    u32 hitCount = SearchEverywhere_hitCount(se);
    utf8 stats[48];
    snprintf(stats, sizeof(stats), "%u hits (%u files)", hitCount, SearchEverywhere_fileCount(se));
    bytes sLen = strlen(stats);
    if (boxW > sLen + 4u) {
        TerminalPen sPen = TerminalPen(TERMINAL_STYLE_NONE, 0x8C94A6FFu, bg);
        TerminalCanvas_text(canvas, ox + boxW - sLen - 2u, oy + 2u, stats, sLen, sPen);
    }

    for (bytes c = 1u; c < boxW - 1u; c++)
        TerminalCanvas_glyph(canvas, ox + c, oy + 3u, 0x2500u, borderPen);

    bytes listRows = boxH > 5u ? (boxH - 5u) : 1u;
    if (hitCount == 0u) {
        TerminalPen emptyPen = TerminalPen(TERMINAL_STYLE_ITALIC, 0x8C94A6FFu, bg);
        string none = "No matches";
        TerminalCanvas_text(canvas, ox + 3u, oy + 4u, none, strlen(none), emptyPen);
    } else {
        u32 scroll = SearchEverywhere_scrollTop(se);
        u32 sel = SearchEverywhere_selected(se);
        for (bytes r = 0u; r < listRows; r++) {
            u32 idx = scroll + (u32) r;
            if (idx >= hitCount)
                break;

            const SearchHit *h = SearchEverywhere_hitAt(se, idx);
            if (!h)
                continue;

            bool isSel = (idx == sel);
            u32 rowBg = isSel ? selBg : bg;
            if (isSel) {
                TerminalPen fillP = TerminalPen(TERMINAL_STYLE_NONE, 0xFFFFFFFFu, rowBg);
                for (bytes cx = ox + 1u; cx < ox + boxW - 1u; cx++)
                    TerminalCanvas_glyph(canvas, cx, oy + 4u + r, (u32) ' ', fillP);
            }

            TerminalPen icoPen = TerminalPen(isSel ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_NONE,
                                             (*h).iconColor, rowBg);
            TerminalCanvas_glyph(canvas, ox + 2u, oy + 4u + r, (*h).iconGlyph, icoPen);

            TerminalPen titlePen = TerminalPen(isSel ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_NONE,
                                               isSel ? 0xFFFFFFFFu : 0xE5E9F0FFu, rowBg);
            bytes tLen = strlen((*h).title);
            bytes maxTitle = boxW > 18u ? ((boxW - 10u) / 2u) : 12u;
            if (tLen > maxTitle)
                tLen = maxTitle;

            TerminalCanvas_text(canvas, ox + 4u, oy + 4u + r, (*h).title, tLen, titlePen);

            bytes detX = ox + 5u + tLen;
            if (detX + 4u < ox + boxW - 2u && (*h).detail[0] != 0) {
                bytes avail = (ox + boxW - 2u) - detX;
                bytes dLen = strlen((*h).detail);
                if (dLen > avail)
                    dLen = avail;

                TerminalPen detPen = TerminalPen(TERMINAL_STYLE_NONE,
                                                 isSel ? 0xCFE2FFFFu : 0x8C94A6FFu, rowBg);
                TerminalCanvas_text(canvas, ox + boxW - 2u - dLen, oy + 4u + r,
                                    (*h).detail, dLen, detPen);
            }
        }
    }

    string hint = "Tab: scope  Up/Down: move  Enter: open  Esc: close  /regex";
    bytes hLen = strlen(hint);
    if (hLen > boxW - 4u)
        hLen = boxW - 4u;

    TerminalPen hintPen = TerminalPen(TERMINAL_STYLE_NONE, 0x8C94A6FFu, bg);
    TerminalCanvas_text(canvas, ox + 2u, oy + boxH - 1u, hint, hLen, hintPen);
}

bool SemicolonApp_render(SemicolonApp *self)
{
    if (!self || !(*self).host)
        return false;

    TerminalCanvas *root = TtyHost_canvas((*self).host);
    bytes w = TerminalCanvas_getWidth(root);
    bytes h = TerminalCanvas_getHeight(root);
    if (w < 20u || h < 6u)
        return false;

    bytes railW = SemicolonApp_effectiveRailWidth(self, w);
    TerminalCanvas chrome = TerminalCanvas_sub(root, 0u, 0u, w, 1u);
    SemicolonApp_paintChrome(self, &chrome, railW);

    bytes bodyH = h - 2u;
    bytes pageX = 0u;
    if (railW > 0u) {
        TerminalCanvas rail = TerminalCanvas_sub(root, 0u, 1u, railW, bodyH);
        SemicolonApp_paintRail(self, &rail);

        bool divLit = (*self).dividerHovered || (*self).dividerDragging;
        u32 divFg = divLit ? 0x8BC0FFFFu : 0x7D8699FFu;
        u16 divSt = divLit ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_NONE;
        TerminalPen divPen = TerminalPen(divSt, divFg, TERMINAL_COLOR_DEFAULT);
        TerminalPen clearDivPen = TerminalPen(TERMINAL_STYLE_NONE, TERMINAL_COLOR_DEFAULT, TERMINAL_COLOR_DEFAULT);
        bytes mid = 1u + (bodyH / 2u);
        for (bytes row = 1u; row < h - 1u; row++) {
            bool inHandle = (row + 1u >= mid) && (row <= mid + 1u);
            if (inHandle)
                TerminalCanvas_glyph(root, railW, row, 0x2502u, divPen);
            else
                TerminalCanvas_glyph(root, railW, row, (u32) ' ', clearDivPen);
        }

        pageX = railW + 1u;
    } else {
        TerminalPen gripPen = TerminalPen(TERMINAL_STYLE_DIM, 0xA88AF2FFu, TERMINAL_COLOR_DEFAULT);
        for (bytes row = 1u; row < h - 1u; row++)
            TerminalCanvas_glyph(root, 0u, row, (row == h / 2u) ? 0x203Au : (u32) ' ', gripPen);

        pageX = 1u;
    }

    TerminalCanvas pageCanvas = TerminalCanvas_sub(root, pageX, 1u, w - pageX, bodyH);
    if ((*self).page == SEMICOLON_PAGE_EDITOR) {
        EditorPage_paintEx((*self).session, &pageCanvas, !(*self).railFocused,
                           (*self).diagDrawerOpen, (*self).diagSelected, (*self).diagScroll);
    } else if ((*self).page == SEMICOLON_PAGE_BUILD) {
        BuildPage_paint((*self).session, &pageCanvas);
    } else {
        ConsolePage_paint((*self).session, &pageCanvas);
    }

    TerminalCanvas status = TerminalCanvas_sub(root, 0u, h - 1u, w, 1u);
    SemicolonApp_paintStatus(self, &status);

    if (SearchEverywhere_isOpen((*self).search))
        SemicolonApp_paintSearch((*self).search, root);

    return TtyHost_present((*self).host);
}

static bool SemicolonApp_handleSearchMouse(SemicolonApp *self, TerminalPointerEvent m)
{
    bytes totalW = TtyHost_width((*self).host);
    bytes totalH = TtyHost_height((*self).host);
    if (m.kind == TERMINAL_POINTER_WHEEL_UP) {
        SearchEverywhere_moveSelection((*self).search, -1);
        return true;
    }
    if (m.kind == TERMINAL_POINTER_WHEEL_DOWN) {
        SearchEverywhere_moveSelection((*self).search, 1);
        return true;
    }
    if (m.kind != TERMINAL_POINTER_PRESS)
        return false;

    bytes boxW = (totalW * 3u) / 4u;
    if (boxW > 88u)
        boxW = 88u;

    if (boxW < 42u && totalW >= 44u)
        boxW = 42u;

    bytes boxH = 16u;
    if (boxH + 2u > totalH)
        boxH = totalH - 2u;

    bytes ox = (totalW - boxW) / 2u;
    bytes oy = (totalH - boxH) / 3u;
    if (oy < 1u)
        oy = 1u;

    if (m.x < ox || m.x >= ox + boxW || m.y < oy || m.y >= oy + boxH) {
        SearchEverywhere_close((*self).search);
        return true;
    }

    if (m.y == oy + 1u) {
        static const bytes TAB_W[] = { 5u, 7u, 9u, 6u, 9u };
        bytes tx = ox + 2u;
        for (u32 t = 0u; t < 5u; t++) {
            if (m.x >= tx && m.x < tx + TAB_W[t]) {
                SearchEverywhere_setScope((*self).search, (*self).session, (SearchScope) t);
                return true;
            }
            tx = tx + TAB_W[t] + 1u;
        }
        return true;
    }

    if (m.y >= oy + 4u && m.y < oy + boxH - 1u) {
        u32 idx = SearchEverywhere_scrollTop((*self).search) + (u32) (m.y - (oy + 4u));
        if (idx < SearchEverywhere_hitCount((*self).search)) {
            SearchEverywhere_setSelected((*self).search, idx);
            SemicolonApp_activateSearchHit(self, SearchEverywhere_hitAt((*self).search, idx));
            return true;
        }
    }
    return true;
}

static bool SemicolonApp_handleMouse(SemicolonApp *self, TerminalPointerEvent m)
{
    if (SearchEverywhere_isOpen((*self).search))
        return SemicolonApp_handleSearchMouse(self, m);

    bytes w = TtyHost_width((*self).host);
    bytes h = TtyHost_height((*self).host);
    bytes railW = SemicolonApp_effectiveRailWidth(self, w);

    if (m.kind == TERMINAL_POINTER_MOVE) {
        bool wasHover = (*self).dividerHovered;
        (*self).dividerHovered = (railW > 0u && m.x == railW && m.y >= 1u && m.y < h - 1u);
        return wasHover != (*self).dividerHovered;
    }

    if (m.kind == TERMINAL_POINTER_DRAG && (*self).dividerDragging) {
        if (m.x >= 16u && m.x + 20u < w)
            (*self).railWidth = m.x;

        return true;
    }

    if (m.kind == TERMINAL_POINTER_RELEASE) {
        bool wasDrag = (*self).dividerDragging;
        (*self).dividerDragging = false;
        return wasDrag;
    }

    if (m.kind == TERMINAL_POINTER_WHEEL_UP || m.kind == TERMINAL_POINTER_WHEEL_DOWN) {
        i32 delta = (m.kind == TERMINAL_POINTER_WHEEL_UP) ? -3 : 3;
        if (railW > 0u && m.x < railW) {
            u32 scroll = ProjectSession_railScroll((*self).session);
            u32 total = ProjectSession_fileCount((*self).session);
            u32 vis = (h > 2u) ? (u32) (h - 2u) : 1u;
            u32 maxScroll = (total > vis) ? (total - vis) : 0u;
            i32 next = (i32) scroll + delta;
            if (next < 0)
                next = 0;

            if ((u32) next > maxScroll)
                next = (i32) maxScroll;

            ProjectSession_setRailScroll((*self).session, (u32) next);
            return true;
        }
        FileBuffer *buf = ProjectSession_buffer((*self).session);
        if (buf && (*buf).loaded && (*self).page == SEMICOLON_PAGE_EDITOR) {
            FileBuffer_moveCursor(buf, delta, 0);
            return true;
        }
        return false;
    }

    if (m.kind != TERMINAL_POINTER_PRESS)
        return false;

    if (railW > 0u && m.x == railW && m.y >= 1u && m.y < h - 1u) {
        (*self).dividerDragging = true;
        return true;
    }

    if (railW == 0u && m.x == 0u && m.y >= 1u && m.y < h - 1u) {
        (*self).railVisible = true;
        return true;
    }

    if (m.y == 0u) {
        if (m.x >= 1u && m.x <= 3u) {
            (*self).railVisible = !(*self).railVisible;
            if (!(*self).railVisible)
                (*self).railFocused = false;

            return true;
        }
        bytes tx = railW > 0u ? (railW + 2u) : 6u;
        u32 tabCount = ProjectSession_tabCount((*self).session);
        for (u32 t = 0u; t < tabCount; t++) {
            const OpenTab *tab = ProjectSession_tabAt((*self).session, t);
            if (!tab)
                continue;

            bytes nlen = strlen((*tab).baseName);
            if (nlen > 18u)
                nlen = 18u;

            bytes closeX = tx + 4u + nlen;
            bytes endX = tx + 5u + nlen;
            if (m.x >= tx && m.x <= endX) {
                if (m.button == TERMINAL_BUTTON_MIDDLE || m.x == closeX)
                    (discard) ProjectSession_closeTab((*self).session, t);
                else
                    (discard) ProjectSession_selectTab((*self).session, t);

                (*self).page = SEMICOLON_PAGE_EDITOR;
                return true;
            }
            tx = endX + 2u;
        }
        return false;
    }

    if (railW > 0u && m.x < railW && m.y >= 1u && m.y < h - 1u) {
        u32 rowIdx = ProjectSession_railScroll((*self).session) + (u32) (m.y - 1u);
        if (rowIdx < ProjectSession_fileCount((*self).session)) {
            (*self).railFocused = true;
            (discard) ProjectSession_openFileIndex((*self).session, rowIdx);
            const WorkspaceFile *wf = ProjectSession_fileAt((*self).session, rowIdx);
            if (wf && !(*wf).isDir) {
                (*self).railFocused = false;
                (*self).page = SEMICOLON_PAGE_EDITOR;
            }
            return true;
        }
        return false;
    }

    bytes pageX = railW > 0u ? (railW + 1u) : 1u;
    bytes bodyH = h - 2u;
    if (m.y == 1u && (*self).page == SEMICOLON_PAGE_EDITOR) {
        ParseBridge *pb = ProjectSession_parse((*self).session);
        u32 e1 = ParseBridge_hardCompileCount(pb);
        u32 e2 = ParseBridge_hardBehaviorCount(pb);
        u32 s3 = ParseBridge_suggestiveCount(pb);
        bool hasMain = ParseBridge_activeHasMain(pb);

        utf8 pill[64];
        snprintf(pill, sizeof(pill), "[%u!! %u! %u?]", e1, e2, s3);
        bytes pillLen = strlen(pill);
        bytes diagStart = w > (pillLen + 1u) ? (w - pillLen - 1u) : pageX;
        bytes diagEnd = w > 1u ? (w - 1u) : w;
        if (m.x >= diagStart && m.x <= diagEnd) {
            (*self).diagDrawerOpen = !(*self).diagDrawerOpen;
            (*self).diagSelected = 0u;
            (*self).diagScroll = 0u;
            return true;
        }
        if (hasMain && diagStart > 8u && m.x >= diagStart - 8u && m.x < diagStart) {
            SemicolonEvent runEv;
            memset(&runEv, 0, sizeof(runEv));
            runEv.kind = SEMICOLON_KEY_CHAR;
            runEv.codepoint = (u32) 'r';
            SemicolonPageId next = (*self).page;
            (discard) BuildPage_handleEvent((*self).session, &runEv, &next);
            (*self).page = next;
            return true;
        }
    }

    if ((*self).page == SEMICOLON_PAGE_EDITOR && (*self).diagDrawerOpen && bodyH >= 10u) {
        bytes drawerTop = 1u + (bodyH - 6u);
        if (m.x >= pageX && m.y > drawerTop && m.y < h - 1u) {
            ParseFileResult res = ParseBridge_activeResult(ProjectSession_parse((*self).session));
            GrammarReport gram = res.pointer ? ParseFileResult_grammar(res) : GrammarReport_zero();
            u32 idx = (*self).diagScroll + (u32) (m.y - (drawerTop + 1u));
            if (gram.pointer && idx < GrammarReport_count(gram)) {
                (*self).diagSelected = idx;
                const GrammarDiagnostic *d = GrammarReport_at(gram, idx);
                if (d && (*d).loc.line > 0u)
                    SemicolonApp_jumpToLine(self, (*d).loc.line);

                return true;
            }
        }
    }

    if ((*self).page == SEMICOLON_PAGE_EDITOR && m.x >= pageX + 8u && m.y >= 1u && m.y < h - 1u) {
        FileBuffer *buf = ProjectSession_buffer((*self).session);
        if (buf && (*buf).loaded) {
            (*self).railFocused = false;
            u32 targetLine = (*buf).scrollTop + (u32) (m.y - 1u);
            u32 targetCol = (u32) (m.x - (pageX + 8u));
            FileBuffer_moveCursor(buf, (i32) targetLine - (i32) (*buf).cursorLine,
                                  (i32) targetCol - (i32) (*buf).cursorCol);
            return true;
        }
    }
    return false;
}

bool SemicolonApp_handleEvent(SemicolonApp *self, const SemicolonEvent *ev)
{
    if (!self || !ev)
        return false;

    u32 kind = (*ev).kind;
    if (kind == SEMICOLON_KEY_MOUSE)
        return SemicolonApp_handleMouse(self, (*ev).mouse);

    if (kind == SEMICOLON_KEY_CTRL_Q) {
        (*self).running = false;
        return true;
    }

    if (SearchEverywhere_isOpen((*self).search)) {
        if (kind == SEMICOLON_KEY_ESC || kind == SEMICOLON_KEY_CTRL_P || kind == SEMICOLON_KEY_CTRL_K) {
            SearchEverywhere_close((*self).search);
            return true;
        }
        if (kind == SEMICOLON_KEY_TAB) {
            SearchEverywhere_cycleScope((*self).search, (*self).session);
            return true;
        }
        if (kind == SEMICOLON_KEY_UP) {
            SearchEverywhere_moveSelection((*self).search, -1);
            return true;
        }
        if (kind == SEMICOLON_KEY_DOWN) {
            SearchEverywhere_moveSelection((*self).search, 1);
            return true;
        }
        if (kind == SEMICOLON_KEY_BACKSPACE) {
            (discard) SearchEverywhere_backspace((*self).search, (*self).session);
            return true;
        }
        if (kind == SEMICOLON_KEY_ENTER) {
            SemicolonApp_activateSearchHit(self, SearchEverywhere_selectedHit((*self).search));
            return true;
        }
        if (kind == SEMICOLON_KEY_CHAR) {
            (discard) SearchEverywhere_insertChar((*self).search, (*self).session, (utf8) (*ev).codepoint);
            return true;
        }
        return true;
    }

    if (kind == SEMICOLON_KEY_CTRL_P || kind == SEMICOLON_KEY_CTRL_K) {
        SearchEverywhere_open((*self).search, (*self).session, SEARCH_SCOPE_ALL);
        return true;
    }
    if (kind == SEMICOLON_KEY_CTRL_F) {
        SearchEverywhere_open((*self).search, (*self).session, SEARCH_SCOPE_TEXT);
        return true;
    }
    if (kind == SEMICOLON_KEY_CTRL_D || kind == SEMICOLON_KEY_F4) {
        (*self).diagDrawerOpen = !(*self).diagDrawerOpen;
        (*self).diagSelected = 0u;
        (*self).diagScroll = 0u;
        return true;
    }
    if (kind == SEMICOLON_KEY_ESC && (*self).diagDrawerOpen) {
        (*self).diagDrawerOpen = false;
        return true;
    }
    if (kind == SEMICOLON_KEY_F1) {
        (*self).page = SEMICOLON_PAGE_EDITOR;
        (*self).railFocused = false;
        return true;
    }
    if (kind == SEMICOLON_KEY_F2) {
        (*self).page = SEMICOLON_PAGE_BUILD;
        (*self).railFocused = false;
        if (ProjectSession_targetCount((*self).session) == 0u)
            (discard) ProjectSession_indexAndSync((*self).session);

        return true;
    }
    if (kind == SEMICOLON_KEY_F3) {
        (*self).page = SEMICOLON_PAGE_CONSOLE;
        (*self).railFocused = false;
        return true;
    }
    if (kind == SEMICOLON_KEY_CTRL_L) {
        (*self).railVisible = !(*self).railVisible;
        if (!(*self).railVisible)
            (*self).railFocused = false;

        return true;
    }
    if (kind == SEMICOLON_KEY_TAB && (*self).railVisible && (*self).page == SEMICOLON_PAGE_EDITOR) {
        (*self).railFocused = !(*self).railFocused;
        return true;
    }
    if (kind == SEMICOLON_KEY_CTRL_B || kind == SEMICOLON_KEY_CTRL_R) {
        SemicolonEvent synthetic;
        memset(&synthetic, 0, sizeof(synthetic));
        synthetic.kind = SEMICOLON_KEY_CHAR;
        synthetic.codepoint = (kind == SEMICOLON_KEY_CTRL_B) ? (u32) 'b' : (u32) 'r';
        SemicolonPageId next = (*self).page;
        (discard) BuildPage_handleEvent((*self).session, &synthetic, &next);
        (*self).page = next;
        return true;
    }

    if ((*self).railFocused) {
        u32 sel = ProjectSession_selectedFile((*self).session);
        u32 count = ProjectSession_fileCount((*self).session);
        if (kind == SEMICOLON_KEY_UP && sel > 0u) {
            u32 nextSel = sel - 1u;
            ProjectSession_setSelectedFile((*self).session, nextSel);
            u32 sc = ProjectSession_railScroll((*self).session);
            if (nextSel < sc)
                ProjectSession_setRailScroll((*self).session, nextSel);

            return true;
        }
        if (kind == SEMICOLON_KEY_DOWN && sel + 1u < count) {
            u32 nextSel = sel + 1u;
            ProjectSession_setSelectedFile((*self).session, nextSel);
            bytes th = TtyHost_height((*self).host);
            u32 vis = (th > 2u) ? (u32) (th - 2u) : 1u;
            u32 sc = ProjectSession_railScroll((*self).session);
            if (nextSel >= sc + vis)
                ProjectSession_setRailScroll((*self).session, nextSel - vis + 1u);

            return true;
        }
        if (kind == SEMICOLON_KEY_ENTER || kind == SEMICOLON_KEY_LEFT || kind == SEMICOLON_KEY_RIGHT) {
            const WorkspaceFile *wf = ProjectSession_fileAt((*self).session, sel);
            if (wf && (*wf).isDir) {
                (discard) ProjectSession_toggleDir((*self).session, sel);
                return true;
            }
            if (kind == SEMICOLON_KEY_ENTER) {
                (discard) ProjectSession_openFileIndex((*self).session, sel);
                (*self).railFocused = false;
                (*self).page = SEMICOLON_PAGE_EDITOR;
                return true;
            }
        }
        return false;
    }

    SemicolonPageId nextPage = (*self).page;
    bool handled = false;
    if ((*self).page == SEMICOLON_PAGE_EDITOR)
        handled = EditorPage_handleEvent((*self).session, ev, &nextPage);
    else if ((*self).page == SEMICOLON_PAGE_BUILD)
        handled = BuildPage_handleEvent((*self).session, ev, &nextPage);
    else
        handled = ConsolePage_handleEvent((*self).session, ev);

    (*self).page = nextPage;
    return handled;
}

i32 SemicolonApp_run(SemicolonApp *self)
{
    if (!self || !(*self).host)
        return 1;

    if (!TtyHost_open((*self).host))
        return 1;

    (*self).running = true;
    (discard) SemicolonApp_render(self);

    while ((*self).running) {
        bool dirty = BuildRunner_poll(ProjectSession_runner((*self).session));
        SemicolonEvent ev;
        if (TtyHost_pollEvent((*self).host, 50, &ev)) {
            if (SemicolonApp_handleEvent(self, &ev))
                dirty = true;
        }
        if (dirty)
            (discard) SemicolonApp_render(self);
    }

    TtyHost_close((*self).host);
    return 0;
}

bool SemicolonApp_dump(SemicolonApp *self, FILE *out)
{
    if (!self || !out)
        return false;

    if (!SemicolonApp_render(self))
        return false;

    return TtyHost_dumpPlain((*self).host, out);
}
