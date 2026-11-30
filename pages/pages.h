#ifndef SEMICOLON_PAGES_H
#define SEMICOLON_PAGES_H

#include "vex.h"
#include "host/host.h"
#include "workspace/workspace.h"

;;CLASSNAME("SemicolonPageId")

/**
 * Active main page selected in the Semicolon shell.
 *
 * SEMICOLON_PAGE_EDITOR  - 13-language code editor with 4-pillar live diagnostics
 * SEMICOLON_PAGE_BUILD   - .smc/.b target overview and one-click Build/Run/Pack
 * SEMICOLON_PAGE_CONSOLE - streaming b output log ring and exit status
 */
typedef enum SemicolonPageId {
    SEMICOLON_PAGE_EDITOR = 0,
    SEMICOLON_PAGE_BUILD = 1,
    SEMICOLON_PAGE_CONSOLE = 2
} SemicolonPageId;

;;CLASSNAME("SemicolonApp")

/**
 * Top-level Semicolon TUI shell composing TtyHost, ProjectSession, collapsible
 * Nerd-Font file rail, draggable transparent divider, tab strip, status
 * breadcrumbs, and page dispatch.
 *
 * TtyHost *host           - owns TtyHost, 1:1
 * ProjectSession *session - owns ProjectSession, 1:1
 * SemicolonPageId page    - active page tab
 * bool railVisible        - true when left file rail is shown
 * bytes railWidth         - width in cells of left file rail
 * bool railFocused        - true when keyboard focus is on the file rail
 * bool dividerHovered     - true when pointer hovers the vertical divider
 * bool dividerDragging    - true while dragging the vertical divider
 * bool running            - true while interactive loop is active
 */
typedef struct SemicolonApp {
    TtyHost *host;
    ProjectSession *session;
    SemicolonPageId page;
    bool railVisible;
    bytes railWidth;
    bool railFocused;
    bool dividerHovered;
    bool dividerDragging;
    bool running;
} SemicolonApp;

SemicolonApp *SemicolonApp_5(string rootPath, string initialFile,
                             bytes width, bytes height, bool headless);
#define SemicolonApp(...) CONSTRUCTOR_DISPATCH(SemicolonApp, __VA_ARGS__)
fn SemicolonApp_destroy(SemicolonApp *self);

bool SemicolonApp_render(SemicolonApp *self);
bool SemicolonApp_handleEvent(SemicolonApp *self, const SemicolonEvent *ev);
i32 SemicolonApp_run(SemicolonApp *self);
bool SemicolonApp_dump(SemicolonApp *self, FILE *out);

fn SemicolonApp_setPage(SemicolonApp *self, SemicolonPageId page);
SemicolonPageId SemicolonApp_page(const SemicolonApp *self);
ProjectSession *SemicolonApp_session(SemicolonApp *self);
TtyHost *SemicolonApp_host(SemicolonApp *self);

fn EditorPage_paint(ProjectSession *session, TerminalCanvas *canvas, bool focused);
bool EditorPage_handleEvent(ProjectSession *session, const SemicolonEvent *ev,
                            SemicolonPageId *outNextPage);

fn BuildPage_paint(ProjectSession *session, TerminalCanvas *canvas);
bool BuildPage_handleEvent(ProjectSession *session, const SemicolonEvent *ev,
                           SemicolonPageId *outNextPage);

fn ConsolePage_paint(ProjectSession *session, TerminalCanvas *canvas);
bool ConsolePage_handleEvent(ProjectSession *session, const SemicolonEvent *ev);

#endif
