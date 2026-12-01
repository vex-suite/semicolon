#include "vex.h"
#include "host/host.h"
#include "nio/semicolon_memory.h"
#include "format/terminal_color.h"
#include "format/terminal_style.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: TtyHost
 * ============================================================================
 * Terminal host layer for Semicolon. Owns the back/front 4-plane cell grids
 * (allocated from Semicolon_arena()), drives Determinant's TerminalSurface
 * diff presenter, encodes changed runs into batched ANSI synchronized frames,
 * and decodes keyboard and SGR mouse events. Supports a headless mode for
 * --dump WxH and automated testing without touching a live TTY.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * CLASS: TtyHost (host/tty_host.c)
 * ============================================================================
 * --CONSTANTS----------------------------
 * private  TTY_OUT_INIT_CAP         initial ANSI output buffer capacity
 *
 * --FIELDS-------------------------------
 * private  bytes width              current grid columns
 * private  bytes height             current grid rows
 * private  bytes capacity           allocated cell count
 * private  u32 *backCells           owns glyph plane, 1:N
 * private  u16 *backStyles          owns style plane, 1:N
 * private  u32 *backFg              owns foreground plane, 1:N
 * private  u32 *backBg              owns background plane, 1:N
 * private  u32 *frontCells          owns mirror glyph plane, 1:N
 * private  u16 *frontStyles         owns mirror style plane, 1:N
 * private  u32 *frontFg             owns mirror foreground plane, 1:N
 * private  u32 *frontBg             owns mirror background plane, 1:N
 * private  TerminalCanvas back      back canvas view
 * private  TerminalCanvas front     front canvas view
 * private  TerminalSurface surface  Determinant diff presenter
 * private  TerminalInput mouseIn    Determinant mouse byte decoder
 * private  utf8 *outBuf             owns ANSI frame batch buffer
 * private  bytes outUsed            active queued bytes
 * private  bytes outCap             buffer capacity
 * private  bool headless            true when TTY calls are disabled
 * private  bool rawActive           true when raw termios is active
 * private  i32 ttyFd                open TTY descriptor
 *
 * --CONSTRUCTORS-------------------------
 * public   TtyHost_0                default 100x30 headless host
 * public   TtyHost_3                sized interactive or headless host
 *
 * --FUNCTIONS----------------------------
 * public   TtyHost_destroy          releases TTY and arena buffers
 * public   TtyHost_open             enters raw alt-screen mode
 * public   TtyHost_close            restores cooked mode and cursor
 * public   TtyHost_resize           reallocates planes and rebinds surface
 * public   TtyHost_present          diffs and flushes changed runs
 * public   TtyHost_pollEvent        polls keys and SGR mouse bytes
 * public   TtyHost_dumpPlain        dumps plain UTF-8 rows to FILE
 * private  TtyHost_appendBytes      appends bytes to ANSI batch buffer
 * private  TtyHost_frameHook        synchronized output begin/end hook
 * private  TtyHost_runSink          ANSI encoder for one TerminalRun
 * private  TtyHost_freePlanes       frees back/front cell planes
 *
 * --GETTERS------------------------------
 * public   TtyHost_canvas           mutable back TerminalCanvas
 * public   TtyHost_width            current columns
 * public   TtyHost_height           current rows
 * public   TtyHost_headless         headless mode flag
 * ============================================================================
 */

#define TTY_OUT_INIT_CAP 65536u

static struct termios s_savedTermios;
static bool s_hasSavedTermios = false;

;;GETTER
bytes TtyHost_width(const TtyHost *self)
{
    if (!self)
        return 0u;

    return (*self).width;
}

;;GETTER
bytes TtyHost_height(const TtyHost *self)
{
    if (!self)
        return 0u;

    return (*self).height;
}

;;GETTER
bool TtyHost_headless(const TtyHost *self)
{
    if (!self)
        return true;

    return (*self).headless;
}

;;GETTER
TerminalCanvas *TtyHost_canvas(TtyHost *self)
{
    if (!self)
        return nullptr;

    return &(*self).back;
}

;;GETTER
static bool TtyHost_rawActive(const TtyHost *self)
{
    if (!self)
        return false;

    return (*self).rawActive;
}

;;GETTER
static i32 TtyHost_ttyFd(const TtyHost *self)
{
    if (!self)
        return -1;

    return (*self).ttyFd;
}

;;GETTER
static utf8 *TtyHost_outBuf(const TtyHost *self)
{
    if (!self)
        return nullptr;

    return (*self).outBuf;
}

;;GETTER
static bytes TtyHost_outUsed(const TtyHost *self)
{
    if (!self)
        return 0u;

    return (*self).outUsed;
}

;;GETTER
static bytes TtyHost_outCap(const TtyHost *self)
{
    if (!self)
        return 0u;

    return (*self).outCap;
}

;;GETTER
static TerminalSurface *TtyHost_surfaceMut(TtyHost *self)
{
    if (!self)
        return nullptr;

    return &(*self).surface;
}

;;GETTER
static TerminalInput *TtyHost_mouseInMut(TtyHost *self)
{
    if (!self)
        return nullptr;

    return &(*self).mouseIn;
}

;;SETTER
static fn TtyHost_setDims(TtyHost *self, bytes width, bytes height, bytes capacity)
{
    if (!self)
        return;

    (*self).width = width;
    (*self).height = height;
    (*self).capacity = capacity;
}

;;SETTER
static fn TtyHost_setBackPlanes(TtyHost *self, u32 *cells, u16 *styles, u32 *fg, u32 *bg)
{
    if (!self)
        return;

    (*self).backCells = cells;
    (*self).backStyles = styles;
    (*self).backFg = fg;
    (*self).backBg = bg;
}

;;SETTER
static fn TtyHost_setFrontPlanes(TtyHost *self, u32 *cells, u16 *styles, u32 *fg, u32 *bg)
{
    if (!self)
        return;

    (*self).frontCells = cells;
    (*self).frontStyles = styles;
    (*self).frontFg = fg;
    (*self).frontBg = bg;
}

;;SETTER
static fn TtyHost_setCanvases(TtyHost *self, TerminalCanvas back, TerminalCanvas front)
{
    if (!self)
        return;

    (*self).back = back;
    (*self).front = front;
}

;;SETTER
static fn TtyHost_setOut(TtyHost *self, utf8 *buf, bytes used, bytes cap)
{
    if (!self)
        return;

    (*self).outBuf = buf;
    (*self).outUsed = used;
    (*self).outCap = cap;
}

;;SETTER
static fn TtyHost_setOutUsed(TtyHost *self, bytes used)
{
    if (!self)
        return;

    (*self).outUsed = used;
}

;;SETTER
static fn TtyHost_setFlags(TtyHost *self, bool headless, bool rawActive, i32 ttyFd)
{
    if (!self)
        return;

    (*self).headless = headless;
    (*self).rawActive = rawActive;
    (*self).ttyFd = ttyFd;
}

static fn TtyHost_freePlanes(TtyHost *self)
{
    if (!self)
        return;

    MemoryArena *arena = Semicolon_arena();
    if ((*self).backCells)
        MemoryArena_free(arena, (*self).backCells);

    if ((*self).backStyles)
        MemoryArena_free(arena, (*self).backStyles);

    if ((*self).backFg)
        MemoryArena_free(arena, (*self).backFg);

    if ((*self).backBg)
        MemoryArena_free(arena, (*self).backBg);

    if ((*self).frontCells)
        MemoryArena_free(arena, (*self).frontCells);

    if ((*self).frontStyles)
        MemoryArena_free(arena, (*self).frontStyles);

    if ((*self).frontFg)
        MemoryArena_free(arena, (*self).frontFg);

    if ((*self).frontBg)
        MemoryArena_free(arena, (*self).frontBg);

    TtyHost_setBackPlanes(self, nullptr, nullptr, nullptr, nullptr);
    TtyHost_setFrontPlanes(self, nullptr, nullptr, nullptr, nullptr);
}

static bool TtyHost_appendBytes(TtyHost *self, string data, bytes len)
{
    if (!self || !data || len == 0u)
        return true;

    bytes used = TtyHost_outUsed(self);
    bytes cap = TtyHost_outCap(self);
    utf8 *buf = TtyHost_outBuf(self);
    if (used + len > cap) {
        bytes nextCap = cap > 0u ? cap * 2u : TTY_OUT_INIT_CAP;
        while (nextCap < used + len)
            nextCap = nextCap * 2u;

        utf8 *grown = (utf8*) Memory_alloc(0u, Semicolon_arena(), nextCap);
        if (!grown)
            return false;

        if (buf && used > 0u)
            memcpy(grown, buf, used);

        if (buf)
            MemoryArena_free(Semicolon_arena(), buf);

        TtyHost_setOut(self, grown, used, nextCap);
        buf = grown;
    }

    memcpy(buf + used, data, len);
    TtyHost_setOutUsed(self, used + len);
    return true;
}

static fn TtyHost_appendUtf8(TtyHost *self, u32 cp)
{
    utf8 encoded[4];
    bytes len = 0u;
    if (cp == 0u)
        return;

    if (cp < 0x80u) {
        encoded[0] = (utf8) cp;
        len = 1u;
    } else if (cp < 0x800u) {
        encoded[0] = (utf8) (0xC0u | (cp >> 6u));
        encoded[1] = (utf8) (0x80u | (cp & 0x3Fu));
        len = 2u;
    } else if (cp < 0x10000u) {
        encoded[0] = (utf8) (0xE0u | (cp >> 12u));
        encoded[1] = (utf8) (0x80u | ((cp >> 6u) & 0x3Fu));
        encoded[2] = (utf8) (0x80u | (cp & 0x3Fu));
        len = 3u;
    } else {
        encoded[0] = (utf8) (0xF0u | (cp >> 18u));
        encoded[1] = (utf8) (0x80u | ((cp >> 12u) & 0x3Fu));
        encoded[2] = (utf8) (0x80u | ((cp >> 6u) & 0x3Fu));
        encoded[3] = (utf8) (0x80u | (cp & 0x3Fu));
        len = 4u;
    }
    (discard) TtyHost_appendBytes(self, encoded, len);
}

static fn TtyHost_flushOut(TtyHost *self)
{
    if (!self || TtyHost_headless(self)) {
        TtyHost_setOutUsed(self, 0u);
        return;
    }

    bytes used = TtyHost_outUsed(self);
    utf8 *buf = TtyHost_outBuf(self);
    i32 fd = TtyHost_ttyFd(self);
    if (fd >= 0 && buf && used > 0u) {
        bytes written = 0u;
        while (written < used) {
            i64 rc = write(fd, buf + written, used - written);
            if (rc <= 0)
                break;

            written = written + (bytes) rc;
        }
    }
    TtyHost_setOutUsed(self, 0u);
}

static fn TtyHost_frameHook(any ctx, TerminalPresentPhase phase)
{
    TtyHost *self = (TtyHost*) ctx;
    if (!self || TtyHost_headless(self))
        return;

    if (phase == TERMINAL_PRESENT_BEGIN) {
        TtyHost_setOutUsed(self, 0u);
        (discard) TtyHost_appendBytes(self, "\x1b[?2026h", 8u);
    } else {
        (discard) TtyHost_appendBytes(self, "\x1b[0m\x1b[?2026l", 12u);
        TtyHost_flushOut(self);
    }
}

static bool TtyHost_runSink(any ctx, TerminalRun run)
{
    TtyHost *self = (TtyHost*) ctx;
    if (!self || TtyHost_headless(self))
        return true;

    utf8 seq[128];
    i32 posLen = snprintf(seq, sizeof(seq), "\x1b[%llu;%lluH",
                          (u64) (run.y + 1u), (u64) (run.x + 1u));
    if (posLen > 0)
        (discard) TtyHost_appendBytes(self, seq, (bytes) posLen);

    u16 lastStyle = 0xFFFFu;
    u32 lastFg = 0xFFFFFFFFu;
    u32 lastBg = 0xFFFFFFFFu;

    for (bytes i = 0u; i < run.length; i++) {
        u16 st = run.styles ? run.styles[i] : 0u;
        u32 fg = run.fg ? run.fg[i] : TERMINAL_COLOR_DEFAULT;
        u32 bg = run.bg ? run.bg[i] : TERMINAL_COLOR_DEFAULT;

        if (st != lastStyle || fg != lastFg || bg != lastBg) {
            (discard) TtyHost_appendBytes(self, "\x1b[0m", 4u);
            if ((st & TERMINAL_STYLE_BOLD) != 0u)
                (discard) TtyHost_appendBytes(self, "\x1b[1m", 4u);

            if ((st & TERMINAL_STYLE_DIM) != 0u)
                (discard) TtyHost_appendBytes(self, "\x1b[2m", 4u);

            if ((st & TERMINAL_STYLE_ITALIC) != 0u)
                (discard) TtyHost_appendBytes(self, "\x1b[3m", 4u);

            if ((st & TERMINAL_STYLE_UNDERLINE) != 0u)
                (discard) TtyHost_appendBytes(self, "\x1b[4m", 4u);

            if ((st & TERMINAL_STYLE_REVERSE) != 0u)
                (discard) TtyHost_appendBytes(self, "\x1b[7m", 4u);

            if (fg != TERMINAL_COLOR_DEFAULT) {
                u8 r = (u8) ((fg >> 24u) & 0xFFu);
                u8 g = (u8) ((fg >> 16u) & 0xFFu);
                u8 b = (u8) ((fg >> 8u) & 0xFFu);
                i32 n = snprintf(seq, sizeof(seq), "\x1b[38;2;%u;%u;%um", r, g, b);
                if (n > 0)
                    (discard) TtyHost_appendBytes(self, seq, (bytes) n);
            }
            if (bg != TERMINAL_COLOR_DEFAULT) {
                u8 r = (u8) ((bg >> 24u) & 0xFFu);
                u8 g = (u8) ((bg >> 16u) & 0xFFu);
                u8 b = (u8) ((bg >> 8u) & 0xFFu);
                i32 n = snprintf(seq, sizeof(seq), "\x1b[48;2;%u;%u;%um", r, g, b);
                if (n > 0)
                    (discard) TtyHost_appendBytes(self, seq, (bytes) n);
            }
            lastStyle = st;
            lastFg = fg;
            lastBg = bg;
        }
        TtyHost_appendUtf8(self, run.cells[i]);
    }
    return true;
}

;;CONSTRUCTOR
/**
 * Constructs a TtyHost with explicit dimensions and headless toggle.
 * @param width    initial columns (clamped to >= 20)
 * @param height   initial rows (clamped to >= 8)
 * @param headless true to disable live TTY syscalls
 * @return owned TtyHost allocated from Semicolon_arena()
 */
TtyHost *TtyHost_3(bytes width, bytes height, bool headless)
{
    TtyHost *self = (TtyHost*) Memory_alloc(0u, Semicolon_arena(), sizeof(TtyHost));
    if (!self)
        return nullptr;

    memset(self, 0, sizeof(TtyHost));
    TtyHost_setFlags(self, headless, false, STDOUT_FILENO);
    (*self).surface = TerminalSurface();
    (*self).mouseIn = TerminalInput();

    bytes w = width < 20u ? 100u : width;
    bytes h = height < 8u ? 30u : height;
    if (!TtyHost_resize(self, w, h)) {
        TtyHost_destroy(self);
        return nullptr;
    }
    return self;
}

;;CONSTRUCTOR
TtyHost *TtyHost_0()
{
    return TtyHost_3(100u, 30u, true);
}

;;DECONSTRUCT
fn TtyHost_destroy(TtyHost *self)
{
    if (!self)
        return;

    TtyHost_close(self);
    TtyHost_freePlanes(self);
    utf8 *outBuf = TtyHost_outBuf(self);
    if (outBuf)
        MemoryArena_free(Semicolon_arena(), outBuf);

    MemoryArena_free(Semicolon_arena(), self);
}

/**
 * Reallocates the 4-plane back/front cell buffers and rebinds TerminalSurface.
 * @param self   host instance
 * @param width  new width in cells
 * @param height new height in cells
 * @return true on success
 */
bool TtyHost_resize(TtyHost *self, bytes width, bytes height)
{
    if (!self || width < 10u || height < 5u)
        return false;

    TtyHost_freePlanes(self);
    bytes cap = width * height;
    MemoryArena *arena = Semicolon_arena();

    u32 *bCells = (u32*) Memory_alloc(0u, arena, cap * sizeof(u32));
    u16 *bStyles = (u16*) Memory_alloc(0u, arena, cap * sizeof(u16));
    u32 *bFg = (u32*) Memory_alloc(0u, arena, cap * sizeof(u32));
    u32 *bBg = (u32*) Memory_alloc(0u, arena, cap * sizeof(u32));
    u32 *fCells = (u32*) Memory_alloc(0u, arena, cap * sizeof(u32));
    u16 *fStyles = (u16*) Memory_alloc(0u, arena, cap * sizeof(u16));
    u32 *fFg = (u32*) Memory_alloc(0u, arena, cap * sizeof(u32));
    u32 *fBg = (u32*) Memory_alloc(0u, arena, cap * sizeof(u32));

    if (!bCells || !bStyles || !bFg || !bBg || !fCells || !fStyles || !fFg || !fBg) {
        TtyHost_setBackPlanes(self, bCells, bStyles, bFg, bBg);
        TtyHost_setFrontPlanes(self, fCells, fStyles, fFg, fBg);
        TtyHost_freePlanes(self);
        return false;
    }

    for (bytes i = 0u; i < cap; i++) {
        bCells[i] = (u32) ' ';
        bStyles[i] = 0u;
        bFg[i] = TERMINAL_COLOR_DEFAULT;
        bBg[i] = TERMINAL_COLOR_DEFAULT;
        fCells[i] = 0u;
        fStyles[i] = 0u;
        fFg[i] = TERMINAL_COLOR_DEFAULT;
        fBg[i] = TERMINAL_COLOR_DEFAULT;
    }

    TtyHost_setDims(self, width, height, cap);
    TtyHost_setBackPlanes(self, bCells, bStyles, bFg, bBg);
    TtyHost_setFrontPlanes(self, fCells, fStyles, fFg, fBg);

    TerminalCanvas back = TerminalCanvas(bCells, bStyles, bFg, bBg, width, height);
    TerminalCanvas front = TerminalCanvas(fCells, fStyles, fFg, fBg, width, height);
    TtyHost_setCanvases(self, back, front);

    TerminalSurface *surface = TtyHost_surfaceMut(self);
    (discard) TerminalSurface_bind(surface, &(*self).back, &(*self).front, TtyHost_runSink, self);
    (discard) TerminalSurface_setFrame(surface, TtyHost_frameHook, self);
    return true;
}

/**
 * Enters raw alternate-screen TTY mode with SGR mouse reporting when not headless.
 * @param self host instance
 * @return true on success
 */
bool TtyHost_open(TtyHost *self)
{
    if (!self)
        return false;

    if (TtyHost_headless(self))
        return true;

    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO))
        return false;

    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col >= 20 && ws.ws_row >= 8)
        (discard) TtyHost_resize(self, (bytes) ws.ws_col, (bytes) ws.ws_row);

    if (tcgetattr(STDIN_FILENO, &s_savedTermios) == 0) {
        s_hasSavedTermios = true;
        struct termios raw = s_savedTermios;
        cfmakeraw(&raw);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == 0)
            TtyHost_setFlags(self, false, true, STDOUT_FILENO);
    }

    string enterSeq = "\x1b[?1049h\x1b[?25l\x1b[?1000h\x1b[?1003h\x1b[?1006h\x1b[2J";
    (discard) TtyHost_appendBytes(self, enterSeq, strlen(enterSeq));
    TtyHost_flushOut(self);
    return true;
}

/**
 * Restores cooked terminal mode, mouse reporting, and main screen buffer.
 * @param self host instance
 */
fn TtyHost_close(TtyHost *self)
{
    if (!self || TtyHost_headless(self))
        return;

    if (TtyHost_rawActive(self)) {
        string exitSeq = "\x1b[?1006l\x1b[?1003l\x1b[?1000l\x1b[?25h\x1b[0m\x1b[?1049l";
        (discard) TtyHost_appendBytes(self, exitSeq, strlen(exitSeq));
        TtyHost_flushOut(self);
        if (s_hasSavedTermios)
            (discard) tcsetattr(STDIN_FILENO, TCSAFLUSH, &s_savedTermios);

        TtyHost_setFlags(self, false, false, STDOUT_FILENO);
    }
}

/**
 * Diffs the back canvas against front and emits only changed runs.
 * @param self host instance
 * @return true when present succeeded
 */
bool TtyHost_present(TtyHost *self)
{
    if (!self)
        return false;

    TerminalPresentResult res = TerminalSurface_present(TtyHost_surfaceMut(self));
    return res.ok;
}

/**
 * Polls stdin with a bounded timeout and decodes one normalized SemicolonEvent.
 * @param self      host instance
 * @param timeoutMs poll timeout in milliseconds
 * @param outEvent  destination event record
 * @return true when an event was decoded
 */
bool TtyHost_pollEvent(TtyHost *self, i32 timeoutMs, SemicolonEvent *outEvent)
{
    if (!self || !outEvent || TtyHost_headless(self))
        return false;

    memset(outEvent, 0, sizeof(SemicolonEvent));

    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col >= 20 && ws.ws_row >= 8) {
        if ((bytes) ws.ws_col != TtyHost_width(self) || (bytes) ws.ws_row != TtyHost_height(self)) {
            (discard) TtyHost_resize(self, (bytes) ws.ws_col, (bytes) ws.ws_row);
            (*outEvent).kind = SEMICOLON_KEY_RESIZE;
            return true;
        }
    }

    struct pollfd pfd;
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    pfd.revents = 0;

    i32 ready = poll(&pfd, 1u, timeoutMs);
    if (ready <= 0)
        return false;

    u8 byte = 0u;
    i64 got = read(STDIN_FILENO, &byte, 1u);
    if (got != 1)
        return false;

    if (byte == 0x1Bu) {
        TerminalInput *mouse = TtyHost_mouseInMut(self);
        TerminalInput_reset(mouse);
        (discard) TerminalInput_feed(mouse, (i32) byte);

        struct pollfd escPfd;
        escPfd.fd = STDIN_FILENO;
        escPfd.events = POLLIN;
        escPfd.revents = 0;
        if (poll(&escPfd, 1u, 15) <= 0) {
            (*outEvent).kind = SEMICOLON_KEY_ESC;
            return true;
        }

        u8 seq[32];
        bytes seqLen = 0u;
        while (seqLen < sizeof(seq)) {
            u8 b = 0u;
            if (read(STDIN_FILENO, &b, 1u) != 1)
                break;

            seq[seqLen++] = b;
            if (TerminalInput_feed(mouse, (i32) b)) {
                (*outEvent).kind = SEMICOLON_KEY_MOUSE;
                (*outEvent).mouse = TerminalInput_getEvent(mouse);
                return true;
            }
            if (seqLen == 2u && seq[0] == '[' && seq[1] != '<' && seq[1] != 'M') {
                if (seq[1] == 'A')
                    (*outEvent).kind = SEMICOLON_KEY_UP;
                else if (seq[1] == 'B')
                    (*outEvent).kind = SEMICOLON_KEY_DOWN;
                else if (seq[1] == 'C')
                    (*outEvent).kind = SEMICOLON_KEY_RIGHT;
                else if (seq[1] == 'D')
                    (*outEvent).kind = SEMICOLON_KEY_LEFT;

                return (*outEvent).kind != SEMICOLON_KEY_NONE;
            }
            if (seqLen == 2u && seq[0] == 'O') {
                if (seq[1] == 'P')
                    (*outEvent).kind = SEMICOLON_KEY_F1;
                else if (seq[1] == 'Q')
                    (*outEvent).kind = SEMICOLON_KEY_F2;
                else if (seq[1] == 'R')
                    (*outEvent).kind = SEMICOLON_KEY_F3;
                else if (seq[1] == 'S')
                    (*outEvent).kind = SEMICOLON_KEY_F4;

                return (*outEvent).kind != SEMICOLON_KEY_NONE;
            }
            if (poll(&escPfd, 1u, 5) <= 0)
                break;
        }
        (*outEvent).kind = SEMICOLON_KEY_ESC;
        return true;
    }

    if (byte == 17u) {
        (*outEvent).kind = SEMICOLON_KEY_CTRL_Q;
        return true;
    }
    if (byte == 19u) {
        (*outEvent).kind = SEMICOLON_KEY_CTRL_S;
        return true;
    }
    if (byte == 2u) {
        (*outEvent).kind = SEMICOLON_KEY_CTRL_B;
        return true;
    }
    if (byte == 18u) {
        (*outEvent).kind = SEMICOLON_KEY_CTRL_R;
        return true;
    }
    if (byte == 12u) {
        (*outEvent).kind = SEMICOLON_KEY_CTRL_L;
        return true;
    }
    if (byte == 16u) {
        (*outEvent).kind = SEMICOLON_KEY_CTRL_P;
        return true;
    }
    if (byte == 11u) {
        (*outEvent).kind = SEMICOLON_KEY_CTRL_K;
        return true;
    }
    if (byte == 6u) {
        (*outEvent).kind = SEMICOLON_KEY_CTRL_F;
        return true;
    }
    if (byte == 4u) {
        (*outEvent).kind = SEMICOLON_KEY_CTRL_D;
        return true;
    }
    if (byte == '\r' || byte == '\n') {
        (*outEvent).kind = SEMICOLON_KEY_ENTER;
        return true;
    }
    if (byte == 127u || byte == 8u) {
        (*outEvent).kind = SEMICOLON_KEY_BACKSPACE;
        return true;
    }
    if (byte == '\t') {
        (*outEvent).kind = SEMICOLON_KEY_TAB;
        return true;
    }
    if (byte >= 32u && byte < 127u) {
        (*outEvent).kind = SEMICOLON_KEY_CHAR;
        (*outEvent).codepoint = (u32) byte;
        return true;
    }
    return false;
}

/**
 * Dumps the current back canvas as plain UTF-8 text rows for --dump WxH.
 * @param self host instance
 * @param out  destination FILE stream
 * @return true on success
 */
bool TtyHost_dumpPlain(const TtyHost *self, FILE *out)
{
    if (!self || !out)
        return false;

    bytes height = TtyHost_height(self);
    for (bytes y = 0u; y < height; y++) {
        TerminalCanvasTextRow row = TerminalCanvas_copyRow(&(*self).back, y);
        if (row.bytes > 0u)
            fwrite(row.data, 1u, row.bytes, out);

        fputc('\n', out);
    }
    return fflush(out) == 0;
}
