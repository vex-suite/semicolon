#ifndef SEMICOLON_GUI_H
#define SEMICOLON_GUI_H

#include "vex.h"
#include "frame/frame.h"
#include "panel/panel.h"
#include "panel/split_panel.h"
#include "panel/scroll_panel.h"
#include "panel/flex_panel.h"
#include "panel/svg_panel.h"
#include "panel/markdown_panel.h"
#include "panel/video_panel.h"
#include "panel/scene_panel.h"
#include "list/collapse_list_panel.h"
#include "button/button.h"
#include "label/label.h"
#include "code/code_field.h"
#include "workspace/workspace.h"
#include "workspace/search_everywhere.h"

#define SEMICOLON_GUI_WIN_W       2240
#define SEMICOLON_GUI_WIN_H       1400
#define SEMICOLON_GUI_SIDEBAR_W   340.0f
#define SEMICOLON_GUI_HEADER_H    56.0f
#define SEMICOLON_GUI_STATUS_H    32.0f
#define SEMICOLON_GUI_CODE_PX     22.0f
#define SEMICOLON_GUI_HISTORY_CAP 64u
#define SEMICOLON_GUI_MAX_NODES   1024u
#define SEMICOLON_GUI_FONT        "Google Sans Code"

;;CLASSNAME("SemicolonGuiApp")

typedef struct SemicolonGuiApp SemicolonGuiApp;

/**
 * Metadata binding one CollapseListPanel nodeId to a workspace file or folder
 * for lazy directory expansion and file opening.
 *
 * u32 nodeId           - 1-based CollapseListPanel node identifier
 * u32 depth            - nesting depth in project tree (0 = root level)
 * bool isDir           - true for directory nodes
 * bool childrenLoaded  - true once direct children were populated into the tree
 * utf8 relPath[]       - project-relative path
 * utf8 absPath[]       - absolute filesystem path
 */
typedef struct SemicolonGuiTreeNode {
    u32 nodeId;
    u32 depth;
    bool isDir;
    bool childrenLoaded;
    utf8 relPath[SEMICOLON_PATH_CAP];
    utf8 absPath[SEMICOLON_PATH_CAP];
} SemicolonGuiTreeNode;

/**
 * Tab binding connecting a top tab Button to an OpenTab index.
 *
 * SemicolonGuiApp *app - owning GUI shell
 * u32 tabIndex         - index inside ProjectSession tabs[]
 */
typedef struct SemicolonGuiTabBind {
    SemicolonGuiApp *app;
    u32 tabIndex;
} SemicolonGuiTabBind;

/**
 * Darling GUI shell state composing a naked, backdrop-blurred Frame, SplitPanel,
 * collapsible left file explorer (CollapseListPanel), translucent right
 * code/media viewer, and Tabler SVG navigation buttons.
 *
 * Frame *frame                      - owns Darling Frame, 1:1
 * ProjectSession *session           - owns workspace ProjectSession, 1:1
 * SearchEverywhere *search          - owns SearchEverywhere engine, 1:1
 * Panel *rootPanel                  - root layout Panel
 * Panel *headerBar                  - top minimalist chrome bar (back/fwd, tabs, pills)
 * Panel *backBtn                    - clickable ContentPanel hosting backIcon
 * Panel *fwdBtn                     - clickable ContentPanel hosting fwdIcon
 * SvgPanel *backIcon                - Tabler arrow-left SVG icon
 * SvgPanel *fwdIcon                 - Tabler arrow-right SVG icon
 * FlexPanel *tabBar                 - open tab strip container
 * Button *openFolderBtn             - header Open Folder button
 * Button *runBtn                    - entry-point-gated Run button
 * Button *diagBtn                   - clickable diagnostic summary pill button
 * SplitPanel *split                 - horizontal split (collapsible tree | workspace)
 * ScrollPanel *railScroll           - scrollable left file explorer viewport
 * CollapseListPanel *fileTree       - collapsible hierarchical left file tree
 * Panel *viewerHost                 - translucent right workspace container
 * Panel *welcomePanel               - welcome / Open Folder view when no file is open
 * Label *welcomeTitle               - welcome heading label
 * Label *welcomeSub                 - welcome subtitle label
 * Button *welcomeOpenBtn            - primary Open Folder... button
 * Button *welcomeWorktreeBtn        - quick-open worktree button
 * CodeField *codeField              - Google Sans Code editor with gutter and footer
 * SvgPanel *svgViewer               - native .svg viewer
 * MarkdownPanel *mdViewer           - native .md previewer
 * Panel *imageViewer                - native raster image viewer
 * VideoPanel *videoViewer           - native datamosh .mp4/.mov viewer
 * ScenePanel *sceneViewer           - native meld 3D .obj/.gltf/.glb viewer
 * Panel *statusBar                  - bottom breadcrumb and language standard bar
 * Label *statusLeft                 - breadcrumb path label
 * Label *statusRight                - language, caret, and encoding readout label
 * SemicolonGuiTreeNode *treeNodes   - arena-owned metadata array indexed by nodeId - 1
 * u32 treeNodeCount                 - active tree node metadata count
 * SemicolonGuiTabBind tabBinds[]    - tab button click bindings
 * utf8 statusLeftBuf[]              - persistent text buffer backing statusLeft
 * utf8 statusRightBuf[]             - persistent text buffer backing statusRight
 * utf8 diagPillBuf[]                - persistent text buffer backing diagBtn
 * utf8 history[][]                  - visited file paths for back/forward navigation
 * u32 historyCount                  - total history entries
 * i32 historyIndex                  - active history cursor
 * bool syncingText                  - guards programmatic CodeField_setText updates
 */
struct SemicolonGuiApp {
    Frame *frame;
    ProjectSession *session;
    SearchEverywhere *search;
    Panel *rootPanel;
    Panel *headerBar;
    Panel *backBtn;
    Panel *fwdBtn;
    SvgPanel *backIcon;
    SvgPanel *fwdIcon;
    FlexPanel *tabBar;
    Button *openFolderBtn;
    Button *runBtn;
    Button *diagBtn;
    SplitPanel *split;
    ScrollPanel *railScroll;
    CollapseListPanel *fileTree;
    Panel *viewerHost;
    Panel *welcomePanel;
    Label *welcomeTitle;
    Label *welcomeSub;
    Button *welcomeOpenBtn;
    Button *welcomeWorktreeBtn;
    CodeField *codeField;
    SvgPanel *svgViewer;
    MarkdownPanel *mdViewer;
    Panel *imageViewer;
    VideoPanel *videoViewer;
    ScenePanel *sceneViewer;
    Panel *statusBar;
    Label *statusLeft;
    Label *statusRight;
    SemicolonGuiTreeNode *treeNodes;
    u32 treeNodeCount;
    SemicolonGuiTabBind tabBinds[SEMICOLON_MAX_TABS];
    utf8 statusLeftBuf[SEMICOLON_PATH_CAP];
    utf8 statusRightBuf[128];
    utf8 diagPillBuf[64];
    utf8 history[SEMICOLON_GUI_HISTORY_CAP][SEMICOLON_PATH_CAP];
    u32 historyCount;
    i32 historyIndex;
    bool syncingText;
};

SemicolonGuiApp *SemicolonGuiApp_2(string rootPath, string initialFile);
#define SemicolonGuiApp(...) CONSTRUCTOR_DISPATCH(SemicolonGuiApp, __VA_ARGS__)
fn SemicolonGuiApp_destroy(SemicolonGuiApp *self);

i32 SemicolonGuiApp_run(SemicolonGuiApp *self);
bool SemicolonGuiApp_renderHeadless(SemicolonGuiApp *self, u32 width, u32 height,
                                    GraphicsImage *outImage);
bool SemicolonGuiApp_openWorkspace(SemicolonGuiApp *self, string rootPath, string initialFile);
bool SemicolonGuiApp_openPath(SemicolonGuiApp *self, string path, bool recordHistory);
Frame *SemicolonGuiApp_frame(const SemicolonGuiApp *self);
ProjectSession *SemicolonGuiApp_session(SemicolonGuiApp *self);
CodeField *SemicolonGuiApp_codeField(const SemicolonGuiApp *self);
CollapseListPanel *SemicolonGuiApp_fileTree(const SemicolonGuiApp *self);

#endif
