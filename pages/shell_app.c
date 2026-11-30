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
 * layout from tui_example.txt: top mode pills and open file tabs, collapsible
 * Nerd-Font hierarchical file tree with draggable vertical divider (U+2502),
 * active page dispatch (EditorPage, BuildPage, ConsolePage), and bottom
 * breadcrumb status bar.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * CLASS: SemicolonApp (pages/shell_app.c)
 * ============================================================================
 * --CONSTRUCTORS-------------------------
 * public   SemicolonApp_5          wires host, session, and initial file
 *
 * --FUNCTIONS----------------------------
 * public   SemicolonApp_destroy    releases host and session
 * public   SemicolonApp_render     paints transparent chrome, tree, divider, page
 * public   SemicolonApp_handleEvent handles mouse, divider drag, rail, and pages
 * public   SemicolonApp_run        opens TTY and runs dirty-driven event loop
 * public   SemicolonApp_dump       renders once and dumps plain rows to FILE
 * private  SemicolonApp_paintChrome paints mode pills and open file tabs
 * private  SemicolonApp_paintRail   paints collapsible Nerd-Font folder tree
 * private  SemicolonApp_paintStatus paints breadcrumb path and language info
 * private  SemicolonApp_handleMouse handles clicks, divider drag, and wheel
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
    (*self).page = SEMICOLON_PAGE_EDITOR;
    (*self).railVisible = true;
    (*self).railWidth = 30u;
    (*self).railFocused = false;
    (*self).dividerHovered = false;
    (*self).dividerDragging = false;
    (*self).running = false;

    if (!(*self).host || !(*self).session) {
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

static fn SemicolonApp_paintChrome(SemicolonApp *self, TerminalCanvas *canvas, bytes railW)
{
    bytes w = TerminalCanvas_getWidth(canvas);
    TerminalPen clearPen = TerminalPen(TERMINAL_STYLE_NONE, TERMINAL_COLOR_DEFAULT, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_fill(canvas, (u32) ' ', clearPen);

    bytes x = 1u;
    TerminalPen brandPen = TerminalPen(TERMINAL_STYLE_BOLD, 0xA88AF2FFu, TERMINAL_COLOR_DEFAULT);
    TerminalCanvas_text(canvas, x, 0u, "[;]", 3u, brandPen);
    x = x + 4u;

    string modes[3];
    modes[0] = "code";
    modes[1] = "build";
    modes[2] = "console";
    for (u32 i = 0u; i < 3u; i++) {
        bool active = ((u32) (*self).page == i);
        TerminalPen mPen = active
            ? TerminalPen(TERMINAL_STYLE_BOLD, 0x5CA9FFFFu, TERMINAL_COLOR_DEFAULT)
            : TerminalPen(TERMINAL_STYLE_DIM, 0x7F848EFFu, TERMINAL_COLOR_DEFAULT);
        utf8 pill[24];
        snprintf(pill, sizeof(pill), "[%s]", modes[i]);
        bytes plen = strlen(pill);
        if (railW == 0u || x + plen < railW) {
            TerminalCanvas_text(canvas, x, 0u, pill, plen, mPen);
            x = x + plen + 1u;
        }
    }

    bytes tabStart = railW > 0u ? (railW + 1u) : (x + 1u);
    if (railW > 0u && railW < w) {
        u32 divFg = ((*self).dividerHovered || (*self).dividerDragging) ? 0xA88AF2FFu : 0x4A505CFFu;
        u16 divSt = ((*self).dividerHovered || (*self).dividerDragging) ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_DIM;
        TerminalPen divPen = TerminalPen(divSt, divFg, TERMINAL_COLOR_DEFAULT);
        TerminalCanvas_glyph(canvas, railW, 0u, 0x2502u, divPen);
    }

    ProjectSession *session = (*self).session;
    u32 tabCount = ProjectSession_tabCount(session);
    u32 activeTab = ProjectSession_activeTab(session);
    bytes tx = tabStart + 1u;
    for (u32 t = 0u; t < tabCount && tx + 6u < w; t++) {
        const OpenTab *tab = ProjectSession_tabAt(session, t);
        if (!tab)
            continue;

        bool isAct = (t == activeTab);
        TerminalPen iconPen = TerminalPen(isAct ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_DIM,
                                          (*tab).iconColor, TERMINAL_COLOR_DEFAULT);
        TerminalPen namePen = isAct
            ? TerminalPen(TERMINAL_STYLE_BOLD | TERMINAL_STYLE_UNDERLINE, 0xE5E9F0FFu, TERMINAL_COLOR_DEFAULT)
            : TerminalPen(TERMINAL_STYLE_DIM, 0x7F848EFFu, TERMINAL_COLOR_DEFAULT);
        TerminalPen closePen = TerminalPen(TERMINAL_STYLE_DIM, 0x7F848EFFu, TERMINAL_COLOR_DEFAULT);

        TerminalCanvas_glyph(canvas, tx, 0u, (*tab).iconGlyph, iconPen);
        tx = tx + 2u;

        bytes nlen = strlen((*tab).baseName);
        if (nlen > 18u)
            nlen = 18u;

        if (tx + nlen + 3u > w)
            break;

        TerminalCanvas_text(canvas, tx, 0u, (*tab).baseName, nlen, namePen);
        tx = tx + nlen + 1u;
        TerminalCanvas_glyph(canvas, tx, 0u, 0x00D7u, closePen);
        tx = tx + 3u;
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

    if (sel < scroll)
        scroll = sel;

    if (h > 0u && sel >= scroll + (u32) h)
        scroll = sel - (u32) h + 1u;

    ProjectSession_setRailScroll(session, scroll);

    for (bytes row = 0u; row < h; row++) {
        u32 idx = scroll + (u32) row;
        if (idx >= count)
            break;

        const WorkspaceFile *wf = ProjectSession_fileAt(session, idx);
        if (!wf)
            continue;

        bool isSel = (idx == sel);
        bytes indent = 1u + (bytes) ((*wf).depth * 2u);
        if (indent + 4u >= w)
            indent = w > 5u ? (w - 5u) : 0u;

        u16 baseStyle = isSel ? (u16) (TERMINAL_STYLE_BOLD | TERMINAL_STYLE_REVERSE) : TERMINAL_STYLE_NONE;
        if (isSel && !(*self).railFocused)
            baseStyle = TERMINAL_STYLE_BOLD;

        u32 chevFg = isSel ? 0xA88AF2FFu : 0x5C6370FFu;
        TerminalPen chevPen = TerminalPen(TERMINAL_STYLE_DIM, chevFg, TERMINAL_COLOR_DEFAULT);
        if ((*wf).isDir)
            TerminalCanvas_glyph(canvas, indent, row, (*wf).expanded ? 0x2304u : 0x203Au, chevPen);

        TerminalPen iconPen = TerminalPen(isSel ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_NONE,
                                          (*wf).iconColor, TERMINAL_COLOR_DEFAULT);
        TerminalCanvas_glyph(canvas, indent + 2u, row, (*wf).iconGlyph, iconPen);

        u32 nameFg = (*wf).isDir ? 0xD6C98AFFu : TERMINAL_COLOR_DEFAULT;
        if (isSel)
            nameFg = 0xA88AF2FFu;

        TerminalPen namePen = TerminalPen(baseStyle, nameFg, TERMINAL_COLOR_DEFAULT);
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
    TerminalPen dimPen = TerminalPen(TERMINAL_STYLE_DIM, 0x5C6370FFu, TERMINAL_COLOR_DEFAULT);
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

    utf8 right[128];
    snprintf(right, sizeof(right), "[%s] [%u:%u] [utf-8] ",
             ParseLangId_name(ParseBridge_activeLang(pb)),
             (*buf).cursorLine + 1u, (*buf).cursorCol + 1u);
    bytes rlen = strlen(right);
    if (w > rlen + 4u)
        TerminalCanvas_text(canvas, w - rlen, 0u, right, rlen, dimPen);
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

        u32 divFg = ((*self).dividerHovered || (*self).dividerDragging) ? 0xA88AF2FFu : 0x4A505CFFu;
        u16 divSt = ((*self).dividerHovered || (*self).dividerDragging) ? TERMINAL_STYLE_BOLD : TERMINAL_STYLE_DIM;
        TerminalPen divPen = TerminalPen(divSt, divFg, TERMINAL_COLOR_DEFAULT);
        for (bytes row = 1u; row < h - 1u; row++)
            TerminalCanvas_glyph(root, railW, row, 0x2502u, divPen);

        pageX = railW + 1u;
    } else {
        TerminalPen gripPen = TerminalPen(TERMINAL_STYLE_DIM, 0xA88AF2FFu, TERMINAL_COLOR_DEFAULT);
        for (bytes row = 1u; row < h - 1u; row++)
            TerminalCanvas_glyph(root, 0u, row, (row == h / 2u) ? 0x203Au : (u32) ' ', gripPen);

        pageX = 1u;
    }

    TerminalCanvas pageCanvas = TerminalCanvas_sub(root, pageX, 1u, w - pageX, bodyH);
    if ((*self).page == SEMICOLON_PAGE_EDITOR)
        EditorPage_paint((*self).session, &pageCanvas, !(*self).railFocused);
    else if ((*self).page == SEMICOLON_PAGE_BUILD)
        BuildPage_paint((*self).session, &pageCanvas);
    else
        ConsolePage_paint((*self).session, &pageCanvas);

    TerminalCanvas status = TerminalCanvas_sub(root, 0u, h - 1u, w, 1u);
    SemicolonApp_paintStatus(self, &status);
    return TtyHost_present((*self).host);
}

static bool SemicolonApp_handleMouse(SemicolonApp *self, TerminalPointerEvent m)
{
    bytes w = TtyHost_width((*self).host);
    bytes h = TtyHost_height((*self).host);
    bytes railW = SemicolonApp_effectiveRailWidth(self, w);

    if (m.kind == TERMINAL_POINTER_MOVE) {
        bool wasHover = (*self).dividerHovered;
        (*self).dividerHovered = (railW > 0u && m.x == railW);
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
            i32 next = (i32) scroll + delta;
            if (next < 0)
                next = 0;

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

    if (railW > 0u && m.x == railW) {
        (*self).dividerDragging = true;
        return true;
    }

    if (railW == 0u && m.x == 0u && m.y >= 1u && m.y < h - 1u) {
        (*self).railVisible = true;
        return true;
    }

    if (m.y == 0u) {
        if (m.x >= 5u && m.x < 11u) {
            (*self).page = SEMICOLON_PAGE_EDITOR;
            return true;
        }
        if (m.x >= 12u && m.x < 19u) {
            (*self).page = SEMICOLON_PAGE_BUILD;
            if (ProjectSession_targetCount((*self).session) == 0u)
                (discard) ProjectSession_indexAndSync((*self).session);

            return true;
        }
        if (m.x >= 20u && m.x < 29u) {
            (*self).page = SEMICOLON_PAGE_CONSOLE;
            return true;
        }
        bytes tabStart = railW > 0u ? (railW + 2u) : 30u;
        bytes tx = tabStart;
        u32 tabCount = ProjectSession_tabCount((*self).session);
        for (u32 t = 0u; t < tabCount; t++) {
            const OpenTab *tab = ProjectSession_tabAt((*self).session, t);
            if (!tab)
                continue;

            bytes nlen = strlen((*tab).baseName);
            if (nlen > 18u)
                nlen = 18u;

            bytes closeX = tx + 2u + nlen + 1u;
            bytes endX = closeX + 2u;
            if (m.x >= tx && m.x <= endX) {
                if (m.x >= closeX)
                    (discard) ProjectSession_closeTab((*self).session, t);
                else
                    (discard) ProjectSession_selectTab((*self).session, t);

                (*self).page = SEMICOLON_PAGE_EDITOR;
                return true;
            }
            tx = endX + 1u;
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
    if (m.y == 1u && (*self).page == SEMICOLON_PAGE_EDITOR && m.x + 22u >= w) {
        SemicolonEvent runEv;
        memset(&runEv, 0, sizeof(runEv));
        runEv.kind = SEMICOLON_KEY_CHAR;
        runEv.codepoint = (u32) 'r';
        SemicolonPageId next = (*self).page;
        (discard) BuildPage_handleEvent((*self).session, &runEv, &next);
        (*self).page = next;
        return true;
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
            ProjectSession_setSelectedFile((*self).session, sel - 1u);
            return true;
        }
        if (kind == SEMICOLON_KEY_DOWN && sel + 1u < count) {
            ProjectSession_setSelectedFile((*self).session, sel + 1u);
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
