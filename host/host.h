#ifndef SEMICOLON_HOST_H
#define SEMICOLON_HOST_H

#include "vex.h"
#include "ui/surface/terminal_canvas.h"
#include "ui/surface/terminal_surface.h"
#include "events/terminal_input.h"

#define SEMICOLON_KEY_NONE       0u
#define SEMICOLON_KEY_CHAR       1u
#define SEMICOLON_KEY_ENTER      2u
#define SEMICOLON_KEY_BACKSPACE  3u
#define SEMICOLON_KEY_TAB        4u
#define SEMICOLON_KEY_ESC        5u
#define SEMICOLON_KEY_UP         6u
#define SEMICOLON_KEY_DOWN       7u
#define SEMICOLON_KEY_LEFT       8u
#define SEMICOLON_KEY_RIGHT      9u
#define SEMICOLON_KEY_CTRL_B     10u
#define SEMICOLON_KEY_CTRL_R     11u
#define SEMICOLON_KEY_CTRL_S     12u
#define SEMICOLON_KEY_CTRL_Q     13u
#define SEMICOLON_KEY_CTRL_L     14u
#define SEMICOLON_KEY_F1         15u
#define SEMICOLON_KEY_F2         16u
#define SEMICOLON_KEY_F3         17u
#define SEMICOLON_KEY_MOUSE      18u
#define SEMICOLON_KEY_RESIZE     19u
#define SEMICOLON_KEY_CTRL_P     20u
#define SEMICOLON_KEY_CTRL_K     21u
#define SEMICOLON_KEY_CTRL_F     22u
#define SEMICOLON_KEY_CTRL_D     23u
#define SEMICOLON_KEY_F4         24u

;;CLASSNAME("SemicolonEvent")

/**
 * Normalized input event produced by TtyHost.
 *
 * u32 kind                   - SEMICOLON_KEY_* event kind
 * u32 codepoint              - UTF-8 / ASCII scalar when kind == SEMICOLON_KEY_CHAR
 * TerminalPointerEvent mouse - decoded mouse event when kind == SEMICOLON_KEY_MOUSE
 */
typedef struct SemicolonEvent {
    u32 kind;
    u32 codepoint;
    TerminalPointerEvent mouse;
} SemicolonEvent;

;;CLASSNAME("TtyHost")

/**
 * Terminal host owning the back/front cell grids, Determinant TerminalSurface
 * diff presenter, SGR mouse decoder, and raw-mode TTY lifecycle.
 *
 * bytes width             - current terminal columns
 * bytes height            - current terminal rows
 * bytes capacity          - allocated cell count (width * height)
 * u32 *backCells          - arena-backed back glyph plane
 * u16 *backStyles         - arena-backed back style plane
 * u32 *backFg             - arena-backed back foreground plane
 * u32 *backBg             - arena-backed back background plane
 * u32 *frontCells         - arena-backed front glyph mirror
 * u16 *frontStyles        - arena-backed front style mirror
 * u32 *frontFg            - arena-backed front foreground mirror
 * u32 *frontBg            - arena-backed front background mirror
 * TerminalCanvas back     - active back canvas view
 * TerminalCanvas front    - active front canvas mirror
 * TerminalSurface surface - Determinant diff presenter
 * TerminalInput mouseIn   - Determinant SGR/X10 mouse byte decoder
 * utf8 *outBuf            - arena-backed ANSI batch output buffer
 * bytes outUsed           - bytes queued in outBuf
 * bytes outCap            - capacity of outBuf
 * bool headless           - true when running without a live TTY
 * bool rawActive          - true when raw TTY mode is active
 * i32 ttyFd               - file descriptor for TTY I/O
 */
typedef struct TtyHost {
    bytes width;
    bytes height;
    bytes capacity;
    u32 *backCells;
    u16 *backStyles;
    u32 *backFg;
    u32 *backBg;
    u32 *frontCells;
    u16 *frontStyles;
    u32 *frontFg;
    u32 *frontBg;
    TerminalCanvas back;
    TerminalCanvas front;
    TerminalSurface surface;
    TerminalInput mouseIn;
    utf8 *outBuf;
    bytes outUsed;
    bytes outCap;
    bool headless;
    bool rawActive;
    i32 ttyFd;
} TtyHost;

TtyHost *TtyHost_0();
TtyHost *TtyHost_3(bytes width, bytes height, bool headless);
#define TtyHost(...) CONSTRUCTOR_DISPATCH(TtyHost, __VA_ARGS__)
fn TtyHost_destroy(TtyHost *self);

bool TtyHost_open(TtyHost *self);
fn TtyHost_close(TtyHost *self);
bool TtyHost_resize(TtyHost *self, bytes width, bytes height);
bool TtyHost_present(TtyHost *self);
bool TtyHost_pollEvent(TtyHost *self, i32 timeoutMs, SemicolonEvent *outEvent);
bool TtyHost_dumpPlain(const TtyHost *self, FILE *out);

TerminalCanvas *TtyHost_canvas(TtyHost *self);
bytes TtyHost_width(const TtyHost *self);
bytes TtyHost_height(const TtyHost *self);
bool TtyHost_headless(const TtyHost *self);

#endif
