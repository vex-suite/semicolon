#include "vex.h"
#include "gui/gui.h"
#include "nio/semicolon_memory.h"
#include "theme/theme.h"
#include "re/primitive/vex-string.h"
#include "re/io/dialog/re_file_dialog.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: SemicolonGuiApp
 * ============================================================================
 * Native Darling GUI shell for Semicolon. Composes a FRAME_DECORATED_NAKED,
 * backdrop-blurred Frame (chrome stack: NSWindow, NSVisualEffectView,
 * IOSurface, Darling UI), clickable Tabler SVG back/forward navigation panels,
 * a SplitPanel dividing a collapsible left CollapseListPanel file explorer
 * from a translucent right code/media workspace, Welcome / Open Folder
 * launcher when no workspace is open, Google Sans Code typography across every
 * surface (ligatures disabled in CodeField), and automatic tab routing across
 * CodeField, SvgPanel, MarkdownPanel, Compositor images, VideoPanel, and
 * ScenePanel.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * CLASS: SemicolonGuiApp (gui/gui_app.c)
 * ============================================================================
 * --CONSTANTS----------------------------
 * private  TABLER_ARROW_LEFT            Tabler SVG icon for back navigation
 * private  TABLER_ARROW_RIGHT           Tabler SVG icon for forward navigation
 *
 * --CONSTRUCTORS-------------------------
 * public   SemicolonGuiApp_2            builds naked/blurred Frame and SplitPanel 
 * --FUNCTIONS----------------------------
 * public   SemicolonGuiApp_destroy      tears down Frame, session, search, metadata
 * public   SemicolonGuiApp_run          runs Darling Frame event loop
 * public   SemicolonGuiApp_renderHeadless renders one frame into GraphicsImage
 * public   SemicolonGuiApp_openWorkspace loads project folder and opens first file
 * public   SemicolonGuiApp_openPath     opens file into matching code/media viewer
 * private  guiPopulateTreeRoot          populates root entries in CollapseListPanel  private  guiLoadTreeChildren          lazily populates child entries of a folder
 * private  guiRevealPathInTree          expands ancestor folders and selects active file
 * private  guiSyncTabs                  populates top tab strip
 * private  guiSyncActiveView            routes active file to CodeField/SVG/MD/3D/Video
 * private  guiSyncStatus                updates persistent status bar and diag pill
 * private  guiSyncLayout                resolves header, split, and status geometry
 *
 * --GETTERS------------------------------
 * public   SemicolonGuiApp_frame        borrows Darling Frame  public   SemicolonGuiApp_session      borrows ProjectSession
 * public   SemicolonGuiApp_codeField    borrows CodeField editor
 * public   SemicolonGuiApp_fileTree     borrows CollapseListPanel file explorer
 * ============================================================================
 */

static string TABLER_ARROW_LEFT =
    "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"0 0 24 24\">"
    "<path d=\"M5 12l14 0\" fill=\"none\" stroke=\"#D8DEE9\" stroke-width=\"2.2\"/>"
    "<path d=\"M5 12l6 6\" fill=\"none\" stroke=\"#D8DEE9\" stroke-width=\"2.2\"/>"
    "<path d=\"M5 12l6 -6\" fill=\"none\" stroke=\"#D8DEE9\" stroke-width=\"2.2\"/>"
    "</svg>";

static string TABLER_ARROW_RIGHT =
    "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"0 0 24 24\">"
    "<path d=\"M5 12l14 0\" fill=\"none\" stroke=\"#D8DEE9\" stroke-width=\"2.2\"/>"
    "<path d=\"M13 18l6 -6\" fill=\"none\" stroke=\"#D8DEE9\" stroke-width=\"2.2\"/>"
    "<path d=\"M13 6l6 6\" fill=\"none\" stroke=\"#D8DEE9\" stroke-width=\"2.2\"/>"
    "</svg>";

;;GETTER
Frame SemicolonGuiApp_frame(const SemicolonGuiApp *self)
{
    if (!self)
        return Frame_zero();

    return (*self).frame;
}

;;GETTER
ProjectSession *SemicolonGuiApp_session(SemicolonGuiApp *self)
{
    if (!self)
        return nullptr;

    return (*self).session;
}

;;GETTER
CodeField SemicolonGuiApp_codeField(const SemicolonGuiApp *self)
{
    if (!self)
        return CodeField_zero();

    return (*self).codeField;
}

;;GETTER
CollapseListPanel SemicolonGuiApp_fileTree(const SemicolonGuiApp *self)
{
    if (!self)
        return CollapseListPanel_zero();

    return (*self).fileTree;
}

;;SETTER
static fn guiSetFrameField(SemicolonGuiApp *self, Frame f)
{
    if (self)
        (*self).frame = f;
}

;;SETTER
static fn guiSetSessionField(SemicolonGuiApp *self, ProjectSession *s)
{
    if (self)
        (*self).session = s;
}

;;GETTER
static SearchEverywhere *guiSearchField(const SemicolonGuiApp *self)
{
    if (!self)
        return nullptr;

    return (*self).search;
}

;;SETTER
static fn guiSetSearchField(SemicolonGuiApp *self, SearchEverywhere *s)
{
    if (self)
        (*self).search = s;
}

;;SETTER
static fn guiSetRootPanelField(SemicolonGuiApp *self, Panel p)
{
    if (self)
        (*self).rootPanel = p;
}

;;GETTER
static Panel guiHeaderBarField(const SemicolonGuiApp *self)
{
    if (!self)
        return Panel_zero();

    return (*self).headerBar;
}

;;SETTER
static fn guiSetHeaderBarField(SemicolonGuiApp *self, Panel p)
{
    if (self)
        (*self).headerBar = p;
}

;;GETTER
static Panel guiBackBtnField(const SemicolonGuiApp *self)
{
    if (!self)
        return Panel_zero();

    return (*self).backBtn;
}

;;GETTER
static Panel guiFwdBtnField(const SemicolonGuiApp *self)
{
    if (!self)
        return Panel_zero();

    return (*self).fwdBtn;
}

;;SETTER
static fn guiSetNavFields(SemicolonGuiApp *self, Panel backBtn, Panel fwdBtn,
                          SvgPanel backIcon, SvgPanel fwdIcon)
{
    if (!self)
        return;

    (*self).backBtn = backBtn;
    (*self).fwdBtn = fwdBtn;
    (*self).backIcon = backIcon;
    (*self).fwdIcon = fwdIcon;
}

;;GETTER
static FlexPanel guiTabBarField(const SemicolonGuiApp *self)
{
    if (!self)
        return FlexPanel_zero();

    return (*self).tabBar;
}

;;GETTER
static Button guiOpenFolderBtnField(const SemicolonGuiApp *self)
{
    if (!self)
        return Button_zero();

    return (*self).openFolderBtn;
}

;;GETTER
static Button guiRunBtnField(const SemicolonGuiApp *self)
{
    if (!self)
        return Button_zero();

    return (*self).runBtn;
}

;;GETTER
static Button guiDiagBtnField(const SemicolonGuiApp *self)
{
    if (!self)
        return Button_zero();

    return (*self).diagBtn;
}

;;SETTER
static fn guiSetHeaderControls(SemicolonGuiApp *self, FlexPanel tabBar,
                               Button openBtn, Button runBtn, Button diagBtn)
{
    if (!self)
        return;

    (*self).tabBar = tabBar;
    (*self).openFolderBtn = openBtn;
    (*self).runBtn = runBtn;
    (*self).diagBtn = diagBtn;
}

;;GETTER
static SplitPanel guiSplitField(const SemicolonGuiApp *self)
{
    if (!self)
        return SplitPanel_zero();

    return (*self).split;
}

;;GETTER
static ScrollPanel guiRailScrollField(const SemicolonGuiApp *self)
{
    if (!self)
        return ScrollPanel_zero();

    return (*self).railScroll;
}

;;SETTER
static fn guiSetWorkspaceLayoutFields(SemicolonGuiApp *self, SplitPanel split,
                                      ScrollPanel railScroll, CollapseListPanel fileTree,
                                      Panel viewerHost)
{
    if (!self)
        return;

    (*self).split = split;
    (*self).railScroll = railScroll;
    (*self).fileTree = fileTree;
    (*self).viewerHost = viewerHost;
}

;;GETTER
static Panel guiWelcomePanelField(const SemicolonGuiApp *self)
{
    if (!self)
        return Panel_zero();

    return (*self).welcomePanel;
}

;;SETTER
static fn guiSetWelcomeFields(SemicolonGuiApp *self, Panel panel, Label title,
                              Label sub, Button openBtn, Button wtBtn)
{
    if (!self)
        return;

    (*self).welcomePanel = panel;
    (*self).welcomeTitle = title;
    (*self).welcomeSub = sub;
    (*self).welcomeOpenBtn = openBtn;
    (*self).welcomeWorktreeBtn = wtBtn;
}

;;GETTER
static SvgPanel guiSvgViewerField(const SemicolonGuiApp *self)
{
    if (!self)
        return SvgPanel_zero();

    return (*self).svgViewer;
}

;;GETTER
static MarkdownPanel guiMdViewerField(const SemicolonGuiApp *self)
{
    if (!self)
        return MarkdownPanel_zero();

    return (*self).mdViewer;
}

;;GETTER
static Panel guiImageViewerField(const SemicolonGuiApp *self)
{
    if (!self)
        return Panel_zero();

    return (*self).imageViewer;
}

;;GETTER
static VideoPanel guiVideoViewerField(const SemicolonGuiApp *self)
{
    if (!self)
        return VideoPanel_zero();

    return (*self).videoViewer;
}

;;GETTER
static ScenePanel guiSceneViewerField(const SemicolonGuiApp *self)
{
    if (!self)
        return ScenePanel_zero();

    return (*self).sceneViewer;
}

;;SETTER
static fn guiSetViewerFields(SemicolonGuiApp *self, CodeField cf, SvgPanel svg,
                             MarkdownPanel md, Panel img, VideoPanel vid, ScenePanel sc)
{
    if (!self)
        return;

    (*self).codeField = cf;
    (*self).svgViewer = svg;
    (*self).mdViewer = md;
    (*self).imageViewer = img;
    (*self).videoViewer = vid;
    (*self).sceneViewer = sc;
}

;;GETTER
static Panel guiStatusBarField(const SemicolonGuiApp *self)
{
    if (!self)
        return Panel_zero();

    return (*self).statusBar;
}

;;GETTER
static Label guiStatusLeftField(const SemicolonGuiApp *self)
{
    if (!self)
        return Label_zero();

    return (*self).statusLeft;
}

;;GETTER
static Label guiStatusRightField(const SemicolonGuiApp *self)
{
    if (!self)
        return Label_zero();

    return (*self).statusRight;
}

;;SETTER
static fn guiSetStatusFields(SemicolonGuiApp *self, Panel bar, Label left, Label right)
{
    if (!self)
        return;

    (*self).statusBar = bar;
    (*self).statusLeft = left;
    (*self).statusRight = right;
}

;;GETTER
static utf8 *guiStatusLeftBufMut(SemicolonGuiApp *self)
{
    if (!self)
        return nullptr;

    return (*self).statusLeftBuf;
}

;;GETTER
static utf8 *guiStatusRightBufMut(SemicolonGuiApp *self)
{
    if (!self)
        return nullptr;

    return (*self).statusRightBuf;
}

;;GETTER
static utf8 *guiDiagPillBufMut(SemicolonGuiApp *self)
{
    if (!self)
        return nullptr;

    return (*self).diagPillBuf;
}

;;GETTER
static SemicolonGuiTreeNode *guiTreeNodesField(const SemicolonGuiApp *self)
{
    if (!self)
        return nullptr;

    return (*self).treeNodes;
}

;;SETTER
static fn guiSetTreeNodesField(SemicolonGuiApp *self, SemicolonGuiTreeNode *nodes)
{
    if (self)
        (*self).treeNodes = nodes;
}

;;GETTER
static u32 guiTreeNodeCountField(const SemicolonGuiApp *self)
{
    if (!self)
        return 0u;

    return (*self).treeNodeCount;
}

;;SETTER
static fn guiSetTreeNodeCountField(SemicolonGuiApp *self, u32 count)
{
    if (self)
        (*self).treeNodeCount = count;
}

;;GETTER
static SemicolonGuiTabBind *guiTabBindAtMut(SemicolonGuiApp *self, u32 idx)
{
    if (!self || idx >= SEMICOLON_MAX_TABS)
        return nullptr;

    return &(*self).tabBinds[idx];
}

;;SETTER
static fn guiTabBindSet(SemicolonGuiTabBind *tb, SemicolonGuiApp *app, u32 idx)
{
    if (!tb)
        return;

    (*tb).app = app;
    (*tb).tabIndex = idx;
}

;;GETTER
static SemicolonGuiApp *guiTabBindApp(const SemicolonGuiTabBind *tb)
{
    if (!tb)
        return nullptr;

    return (*tb).app;
}

;;GETTER
static u32 guiTabBindIndex(const SemicolonGuiTabBind *tb)
{
    if (!tb)
        return 0u;

    return (*tb).tabIndex;
}

;;GETTER
static u32 guiHistoryCountField(const SemicolonGuiApp *self)
{
    if (!self)
        return 0u;

    return (*self).historyCount;
}

;;GETTER
static i32 guiHistoryIndexField(const SemicolonGuiApp *self)
{
    if (!self)
        return -1;

    return (*self).historyIndex;
}

;;SETTER
static fn guiSetHistoryState(SemicolonGuiApp *self, u32 count, i32 index)
{
    if (!self)
        return;

    (*self).historyCount = count;
    (*self).historyIndex = index;
}

;;GETTER
static string guiHistoryEntryConst(const SemicolonGuiApp *self, u32 idx)
{
    if (!self || idx >= SEMICOLON_GUI_HISTORY_CAP)
        return "";

    return (*self).history[idx];
}

;;GETTER
static utf8 *guiHistoryEntryMut(SemicolonGuiApp *self, u32 idx)
{
    if (!self || idx >= SEMICOLON_GUI_HISTORY_CAP)
        return nullptr;

    return (*self).history[idx];
}

;;GETTER
static bool guiSyncingTextField(const SemicolonGuiApp *self)
{
    if (!self)
        return false;

    return (*self).syncingText;
}

;;SETTER
static fn guiSetSyncingTextField(SemicolonGuiApp *self, bool v)
{
    if (self)
        (*self).syncingText = v;
}

;;GETTER
static SemicolonGuiTreeNode guiTreeNodeRead(const SemicolonGuiTreeNode *n)
{
    SemicolonGuiTreeNode zero;
    memset(&zero, 0, sizeof(SemicolonGuiTreeNode));
    if (!n)
        return zero;

    return *n;
}

;;GETTER
static string guiTreeNodeRelPtr(const SemicolonGuiTreeNode *n)
{
    if (!n)
        return "";

    return (*n).relPath;
}

;;GETTER
static string guiTreeNodeAbsPtr(const SemicolonGuiTreeNode *n)
{
    if (!n)
        return "";

    return (*n).absPath;
}

;;GETTER
static utf8 *guiTreeNodeRelMut(SemicolonGuiTreeNode *n)
{
    if (!n)
        return nullptr;

    return (*n).relPath;
}

;;GETTER
static utf8 *guiTreeNodeAbsMut(SemicolonGuiTreeNode *n)
{
    if (!n)
        return nullptr;

    return (*n).absPath;
}

;;SETTER
static fn guiTreeNodeSetMeta(SemicolonGuiTreeNode *n, u32 nodeId, u32 depth, bool isDir)
{
    if (!n)
        return;

    (*n).nodeId = nodeId;
    (*n).depth = depth;
    (*n).isDir = isDir;
    (*n).childrenLoaded = false;
}

static fn guiTreeNodeWrite(SemicolonGuiTreeNode *n, u32 nodeId, u32 depth,
                           bool isDir, string relPath, string absPath)
{
    if (!n)
        return;

    memset(n, 0, sizeof(SemicolonGuiTreeNode));
    guiTreeNodeSetMeta(n, nodeId, depth, isDir);
    snprintf(guiTreeNodeRelMut(n), SEMICOLON_PATH_CAP, "%s", relPath ? relPath : "");
    snprintf(guiTreeNodeAbsMut(n), SEMICOLON_PATH_CAP, "%s", absPath ? absPath : "");
}

;;SETTER
static fn guiTreeNodeSetLoaded(SemicolonGuiTreeNode *n, bool loaded)
{
    if (n)
        (*n).childrenLoaded = loaded;
}

;;GETTER
static bool guiFileBufferLoaded(const FileBuffer *buf)
{
    if (!buf)
        return false;

    return (*buf).loaded;
}

;;GETTER
static string guiFileBufferRelPath(const FileBuffer *buf)
{
    if (!buf)
        return "";

    return (*buf).relPath;
}

;;GETTER
static string guiFileBufferAbsPath(const FileBuffer *buf)
{
    if (!buf)
        return "";

    return (*buf).absPath;
}

;;GETTER
static string guiFileBufferDataConst(const FileBuffer *buf)
{
    if (!buf || !(*buf).data)
        return "";

    return (*buf).data;
}

;;GETTER
static utf8 *guiFileBufferDataMut(FileBuffer *buf)
{
    if (!buf)
        return nullptr;

    return (*buf).data;
}

;;GETTER
static bytes guiFileBufferCapField(const FileBuffer *buf)
{
    if (!buf)
        return 0u;

    return (*buf).capacity;
}

;;SETTER
static fn guiFileBufferMarkEdited(FileBuffer *buf, bytes len)
{
    if (!buf)
        return;

    (*buf).length = len;
    (*buf).dirty = true;
}

static fn guiFileBufferReplaceData(FileBuffer *buf, string code, bytes len)
{
    utf8 *dst = guiFileBufferDataMut(buf);
    if (!dst || len + 1u > guiFileBufferCapField(buf))
        return;

    memcpy(dst, code ? code : "", len + 1u);
    guiFileBufferMarkEdited(buf, len);
}

;;GETTER
static string guiOpenTabBaseName(const OpenTab *tab)
{
    if (!tab)
        return "";

    return (*tab).baseName;
}

;;GETTER
static WorkspaceFile guiWorkspaceFileRead(const WorkspaceFile *wf)
{
    WorkspaceFile zero;
    memset(&zero, 0, sizeof(WorkspaceFile));
    if (!wf)
        return zero;

    return *wf;
}

static fn guiSyncNavVisuals(SemicolonGuiApp *self)
{
    if (!self)
        return;

    Panel backP = guiBackBtnField(self);
    Panel fwdP = guiFwdBtnField(self);
    bool canBack = guiHistoryIndexField(self) > 0;
    bool canFwd = guiHistoryIndexField(self) + 1 < (i32) guiHistoryCountField(self);

    if (backP.pointer) {
        u32 bg = Panel_isPressed(backP)
            ? ColorRGBA_pack(255u, 255u, 255u, 36u)
            : (Panel_isHovered(backP)
                ? ColorRGBA_pack(255u, 255u, 255u, 20u)
                : 0u);
        Panel_setBackground(backP, bg);
        Panel_setBorderWidth(backP, 0.0f);
        Panel_setOpacity(backP, canBack ? 1.0f : 0.42f);
    }

    if (fwdP.pointer) {
        u32 bg = Panel_isPressed(fwdP)
            ? ColorRGBA_pack(255u, 255u, 255u, 36u)
            : (Panel_isHovered(fwdP)
                ? ColorRGBA_pack(255u, 255u, 255u, 20u)
                : 0u);
        Panel_setBackground(fwdP, bg);
        Panel_setBorderWidth(fwdP, 0.0f);
        Panel_setOpacity(fwdP, canFwd ? 1.0f : 0.42f);
    }
}

static fn guiNavOnHover([[maybe_unused]] Panel panel, [[maybe_unused]] bool hovered, any ud)
{
    guiSyncNavVisuals((SemicolonGuiApp*) ud);
}

static fn guiNavOnPress([[maybe_unused]] Panel panel,
                        [[maybe_unused]] f32 lx, [[maybe_unused]] f32 ly, any ud)
{
    guiSyncNavVisuals((SemicolonGuiApp*) ud);
}

static fn guiOnBackRelease(Panel panel, f32 lx, f32 ly, any ud)
{
    SemicolonGuiApp *self = (SemicolonGuiApp*) ud;
    if (!self || !panel.pointer)
        return;

    guiSyncNavVisuals(self);
    if (lx < 0.0f || ly < 0.0f || lx > Panel_width(panel) || ly > Panel_height(panel))
        return;

    i32 idx = guiHistoryIndexField(self);
    if (idx <= 0)
        return;

    guiSetHistoryState(self, guiHistoryCountField(self), idx - 1);
    (discard) SemicolonGuiApp_openPath(self, guiHistoryEntryConst(self, (u32) (idx - 1)), false);
}

static fn guiOnFwdRelease(Panel panel, f32 lx, f32 ly, any ud)
{
    SemicolonGuiApp *self = (SemicolonGuiApp*) ud;
    if (!self || !panel.pointer)
        return;

    guiSyncNavVisuals(self);
    if (lx < 0.0f || ly < 0.0f || lx > Panel_width(panel) || ly > Panel_height(panel))
        return;

    i32 idx = guiHistoryIndexField(self);
    u32 count = guiHistoryCountField(self);
    if (idx + 1 >= (i32) count)
        return;

    guiSetHistoryState(self, count, idx + 1);
    (discard) SemicolonGuiApp_openPath(self, guiHistoryEntryConst(self, (u32) (idx + 1)), false);
}

static fn guiSyncStatus(SemicolonGuiApp *self)
{
    if (!self)
        return;

    Label leftLbl = guiStatusLeftField(self);
    Label rightLbl = guiStatusRightField(self);
    Button runBtn = guiRunBtnField(self);
    Button diagBtn = guiDiagBtnField(self);
    Panel bar = guiStatusBarField(self);
    utf8 *leftBuf = guiStatusLeftBufMut(self);
    utf8 *rightBuf = guiStatusRightBufMut(self);
    utf8 *pillBuf = guiDiagPillBufMut(self);

    ProjectSession *session = SemicolonGuiApp_session(self);
    if (!session) {
        snprintf(leftBuf, SEMICOLON_PATH_CAP, "No folder open");
        snprintf(rightBuf, 128u, "[welcome]");
        snprintf(pillBuf, 64u, "0!! 0! 0?");

        if (leftLbl.pointer)
            Label_setText(leftLbl, leftBuf);

        if (rightLbl.pointer)
            Label_setText(rightLbl, rightBuf);

        if (runBtn.pointer)
            Panel_setVisible(Button_panel(runBtn), false);

        if (diagBtn.pointer)
            Button_setText(diagBtn, pillBuf);

        if (bar.pointer && rightLbl.pointer) {
            f32 bw = Panel_width(bar);
            f32 rw = Label_width(rightLbl);
            Label_setOffset(rightLbl, bw - rw - 16.0f, 6.0f);
        }
        return;
    }

    FileBuffer *buf = ProjectSession_buffer(session);
    ParseBridge *pb = ProjectSession_parse(session);
    string proj = ProjectSession_projectName(session);

    string relPath = guiFileBufferRelPath(buf);
    if (guiFileBufferLoaded(buf) && relPath[0] != '\0')
        snprintf(leftBuf, SEMICOLON_PATH_CAP, "%s / %s", proj, relPath);
    else
        snprintf(leftBuf, SEMICOLON_PATH_CAP, "%s", proj);

    if (leftLbl.pointer)
        Label_setText(leftLbl, leftBuf);

    ParseLangVersion ver = ParseBridge_activeVersion(pb);
    string langBadge = (ver != PARSE_VER_AUTO)
        ? ParseLangVersion_name(ver)
        : ParseLangId_name(ParseBridge_activeLang(pb));
    CodeField cf = SemicolonGuiApp_codeField(self);
    u32 ln = cf.pointer ? TextInput_caretLine(CodeField_editor(cf)) : 1u;
    u32 col = cf.pointer ? TextInput_caretCol(CodeField_editor(cf)) : 1u;
    u32 lines = cf.pointer ? CodeField_lineCount(cf) : 0u;

    snprintf(rightBuf, 128u, "Ln %u, Col %u  |  %u lines  |  %s  |  utf-8",
             ln, col, lines, langBadge);
    if (rightLbl.pointer)
        Label_setText(rightLbl, rightBuf);

    if (bar.pointer && rightLbl.pointer) {
        f32 bw = Panel_width(bar);
        f32 rw = Label_width(rightLbl);
        Label_setOffset(rightLbl, bw - rw - 16.0f, 6.0f);
    }

    if (diagBtn.pointer) {
        u32 e1 = ParseBridge_hardCompileCount(pb);
        u32 e2 = ParseBridge_hardBehaviorCount(pb);
        u32 s3 = ParseBridge_suggestiveCount(pb);
        snprintf(pillBuf, 64u, "%u!! %u! %u?", e1, e2, s3);
        Button_setText(diagBtn, pillBuf);
    }
    if (runBtn.pointer) {
        bool hasMain = ParseBridge_activeHasMain(pb);
        Panel_setVisible(Button_panel(runBtn), hasMain);
    }
    guiSyncNavVisuals(self);
}

static fn guiOnTabClick([[maybe_unused]] Button btn, any ud)
{
    const SemicolonGuiTabBind *tb = (const SemicolonGuiTabBind*) ud;
    SemicolonGuiApp *self = guiTabBindApp(tb);
    if (!self)
        return;

    ProjectSession *session = SemicolonGuiApp_session(self);
    if (ProjectSession_selectTab(session, guiTabBindIndex(tb))) {
        FileBuffer *buf = ProjectSession_buffer(session);
        if (guiFileBufferLoaded(buf))
            (discard) SemicolonGuiApp_openPath(self, guiFileBufferAbsPath(buf), false);
    }
}

static fn guiSyncTabs(SemicolonGuiApp *self)
{
    FlexPanel tabBar = guiTabBarField(self);
    if (!self || !tabBar.pointer)
        return;

    Panel tbPanel = FlexPanel_panel(tabBar);
    while (Panel_childCount(tbPanel) > 0) {
        Panel ch = Panel_child(tbPanel, Panel_childCount(tbPanel) - 1);
        if (!ch.pointer || !(Panel_remove)(tbPanel, ch))
            break;

        Panel_destroy(&ch);
    }

    ProjectSession *session = SemicolonGuiApp_session(self);
    if (!session)
        return;

    u32 count = ProjectSession_tabCount(session);
    u32 active = ProjectSession_activeTab(session);
    for (u32 i = 0u; i < count && i < SEMICOLON_MAX_TABS; i++) {
        const OpenTab *tab = ProjectSession_tabAt(session, i);
        if (!tab)
            continue;

        string baseName = guiOpenTabBaseName(tab);
        bytes nlen = strlen(baseName);
        f32 bw = (f32) nlen * 10.5f + 32.0f;
        if (bw < 108.0f)
            bw = 108.0f;

        if (bw > 260.0f)
            bw = 260.0f;

        Button b = Button(baseName, bw, 30.0f);
        if (!b.pointer)
            continue;

        Panel bp = Button_panel(b);
        Panel_setRadius(bp, 0.0f);
        Panel_setPressLift(bp, 0.0f);
        Button_setFont(b, SEMICOLON_GUI_FONT, 17.0f, i == active);
        Button_setBorderColors(b, 0u, 0u, 0.0f);
        if (i == active) {
            Button_setColors(b,
                             ColorRGBA_pack(255u, 255u, 255u, 26u),
                             ColorRGBA_pack(255u, 255u, 255u, 36u),
                             ColorRGBA_pack(255u, 255u, 255u, 44u));
            Button_setTextColor(b, ColorRGBA_pack(238u, 242u, 250u, 255u));
        } else {
            Button_setColors(b,
                             0u,
                             ColorRGBA_pack(255u, 255u, 255u, 14u),
                             ColorRGBA_pack(255u, 255u, 255u, 24u));
            Button_setTextColor(b, ColorRGBA_pack(164u, 174u, 192u, 255u));
        }

        SemicolonGuiTabBind *tb = guiTabBindAtMut(self, i);
        guiTabBindSet(tb, self, i);
        Button_onClick(b, guiOnTabClick, tb);
        FlexPanel_add(tabBar, b);
    }
}

static string guiBadgeForRootKind(WorktreeRootKind kind)
{
    if (kind == WORKTREE_ROOT_SOURCE)
        return "src";

    if (kind == WORKTREE_ROOT_TEST)
        return "test";

    if (kind == WORKTREE_ROOT_RESOURCE)
        return "res";

    return nullptr;
}

static u32 guiAddTreeEntries(SemicolonGuiApp *self, u32 parentId, u32 depth,
                             const WorkspaceFile *entries, u32 entryCount)
{
    CollapseListPanel tree = SemicolonGuiApp_fileTree(self);
    SemicolonGuiTreeNode *nodes = guiTreeNodesField(self);
    if (!self || !tree.pointer || !nodes || !entries)
        return 0u;

    u32 added = 0u;
    for (u32 i = 0u; i < entryCount; i++) {
        if (guiTreeNodeCountField(self) >= SEMICOLON_GUI_MAX_NODES)
            break;

        WorkspaceFile wf = guiWorkspaceFileRead(&entries[i]);
        u32 nodeId = CollapseListPanel_addNode(tree, parentId, wf.baseName, wf.isDir, self);
        if (nodeId == 0u || nodeId > SEMICOLON_GUI_MAX_NODES)
            continue;

        guiTreeNodeWrite(&nodes[nodeId - 1u], nodeId, depth, wf.isDir, wf.relPath, wf.absPath);
        if (nodeId > guiTreeNodeCountField(self))
            guiSetTreeNodeCountField(self, nodeId);

        if (wf.isDir) {
            CollapseListPanel_setExpanded(tree, nodeId, false);
            string badge = guiBadgeForRootKind(wf.rootKind);
            if (badge)
                CollapseListPanel_setBadge(tree, nodeId, badge);
        }
        added = added + 1u;
    }
    return added;
}

static fn guiLoadTreeChildren(SemicolonGuiApp *self, u32 folderNodeId)
{
    ProjectSession *session = SemicolonGuiApp_session(self);
    SemicolonGuiTreeNode *nodes = guiTreeNodesField(self);
    if (!self || !session || !nodes || folderNodeId == 0u ||
        folderNodeId > guiTreeNodeCountField(self)) {
        return;
    }

    SemicolonGuiTreeNode *meta = &nodes[folderNodeId - 1u];
    SemicolonGuiTreeNode cur = guiTreeNodeRead(meta);
    if (!cur.isDir || cur.childrenLoaded)
        return;

    guiTreeNodeSetLoaded(meta, true);

    u32 batchMax = 256u;
    WorkspaceFile *batch = (WorkspaceFile*) MemoryArena_alloc(
        Semicolon_arena(), 0u, (bytes) batchMax * sizeof(WorkspaceFile));
    if (!batch)
        return;

    u32 got = ProjectSession_listDir(session, guiTreeNodeRelPtr(meta),
                                     cur.depth + 1u, batch, batchMax);
    (discard) guiAddTreeEntries(self, folderNodeId, cur.depth + 1u, batch, got);
    MemoryArena_free(Semicolon_arena(), batch);

    if (guiRailScrollField(self).pointer)
        ScrollPanel_revalidate(guiRailScrollField(self));
}

static fn guiPopulateTreeRoot(SemicolonGuiApp *self)
{
    CollapseListPanel tree = SemicolonGuiApp_fileTree(self);
    if (!self || !tree.pointer)
        return;

    CollapseListPanel_clear(tree);
    guiSetTreeNodeCountField(self, 0u);

    ProjectSession *session = SemicolonGuiApp_session(self);
    if (!session) {
        if (guiRailScrollField(self).pointer)
            ScrollPanel_revalidate(guiRailScrollField(self));

        return;
    }

    u32 batchMax = 256u;
    WorkspaceFile *batch = (WorkspaceFile*) MemoryArena_alloc(
        Semicolon_arena(), 0u, (bytes) batchMax * sizeof(WorkspaceFile));
    if (!batch)
        return;

    u32 got = ProjectSession_listDir(session, "", 0u, batch, batchMax);
    (discard) guiAddTreeEntries(self, 0u, 0u, batch, got);
    MemoryArena_free(Semicolon_arena(), batch);

    if (guiRailScrollField(self).pointer)
        ScrollPanel_revalidate(guiRailScrollField(self));
}

static u32 guiFindNodeByRelPath(const SemicolonGuiApp *self, string relPath)
{
    if (!self || !relPath || relPath[0] == '\0')
        return 0u;

    const SemicolonGuiTreeNode *nodes = guiTreeNodesField(self);
    u32 count = guiTreeNodeCountField(self);
    for (u32 i = 0u; i < count; i++) {
        if (string_equals(guiTreeNodeRelPtr(&nodes[i]), relPath))
            return i + 1u;
    }
    return 0u;
}

static u32 guiFindNodeByAbsPath(const SemicolonGuiApp *self, string absPath)
{
    if (!self || !absPath || absPath[0] == '\0')
        return 0u;

    const SemicolonGuiTreeNode *nodes = guiTreeNodesField(self);
    u32 count = guiTreeNodeCountField(self);
    for (u32 i = 0u; i < count; i++) {
        if (string_equals(guiTreeNodeAbsPtr(&nodes[i]), absPath))
            return i + 1u;
    }
    return 0u;
}

static fn guiRevealPathInTree(SemicolonGuiApp *self, string absPath)
{
    CollapseListPanel tree = SemicolonGuiApp_fileTree(self);
    ProjectSession *session = SemicolonGuiApp_session(self);
    if (!self || !tree.pointer || !session || !absPath || absPath[0] == '\0')
        return;

    u32 existing = guiFindNodeByAbsPath(self, absPath);
    if (existing > 0u) {
        CollapseListPanel_setSelected(tree, existing);
        return;
    }

    string root = ProjectSession_rootPath(session);
    bytes rootLen = strlen(root);
    string rel = absPath;
    if (rootLen > 0u && string_startsWith(absPath, root, rootLen) && absPath[rootLen] == '/')
        rel = absPath + rootLen + 1u;

    utf8 prefix[SEMICOLON_PATH_CAP];
    bytes relLen = strlen(rel);
    for (bytes i = 0u; i < relLen; i++) {
        if (rel[i] != '/')
            continue;

        bytes segLen = i < SEMICOLON_PATH_CAP - 1u ? i : SEMICOLON_PATH_CAP - 1u;
        memcpy(prefix, rel, segLen);
        prefix[segLen] = '\0';

        u32 folderId = guiFindNodeByRelPath(self, prefix);
        if (folderId > 0u) {
            guiLoadTreeChildren(self, folderId);
            CollapseListPanel_setExpanded(tree, folderId, true);
        }
    }

    u32 targetId = guiFindNodeByAbsPath(self, absPath);
    if (targetId == 0u)
        targetId = guiFindNodeByRelPath(self, rel);

    if (targetId > 0u)
        CollapseListPanel_setSelected(tree, targetId);

    if (guiRailScrollField(self).pointer)
        ScrollPanel_revalidate(guiRailScrollField(self));
}

static fn guiOnTreeSelect(CollapseListPanel tree, u32 nodeId,
                          [[maybe_unused]] string title, bool isFolder, any ud)
{
    SemicolonGuiApp *self = (SemicolonGuiApp*) ud;
    SemicolonGuiTreeNode *nodes = guiTreeNodesField(self);
    if (!self || !nodes || nodeId == 0u || nodeId > guiTreeNodeCountField(self))
        return;

    SemicolonGuiTreeNode *meta = &nodes[nodeId - 1u];
    if (isFolder) {
        if (CollapseListPanel_isExpanded(tree, nodeId))
            guiLoadTreeChildren(self, nodeId);

        if (guiRailScrollField(self).pointer)
            ScrollPanel_revalidate(guiRailScrollField(self));

        return;
    }

    (discard) SemicolonGuiApp_openPath(self, guiTreeNodeAbsPtr(meta), true);
}

static fn guiHideAllViewers(SemicolonGuiApp *self)
{
    if (guiWelcomePanelField(self).pointer)
        Panel_setVisibility(guiWelcomePanelField(self), PANEL_COLLAPSED);

    if (SemicolonGuiApp_codeField(self).pointer)
        Panel_setVisibility(CodeField_panel(SemicolonGuiApp_codeField(self)), PANEL_COLLAPSED);

    if (guiSvgViewerField(self).pointer)
        Panel_setVisibility(SvgPanel_panel(guiSvgViewerField(self)), PANEL_COLLAPSED);

    if (guiMdViewerField(self).pointer)
        Panel_setVisibility(MarkdownPanel_panel(guiMdViewerField(self)), PANEL_COLLAPSED);

    if (guiImageViewerField(self).pointer)
        Panel_setVisibility(guiImageViewerField(self), PANEL_COLLAPSED);

    if (guiVideoViewerField(self).pointer)
        Panel_setVisibility(VideoPanel_panel(guiVideoViewerField(self)), PANEL_COLLAPSED);

    if (guiSceneViewerField(self).pointer)
        Panel_setVisibility(ScenePanel_panel(guiSceneViewerField(self)), PANEL_COLLAPSED);
}

static fn guiSyncActiveView(SemicolonGuiApp *self, string absPath)
{
    if (!self)
        return;

    guiHideAllViewers(self);
    if (!absPath || absPath[0] == '\0') {
        if (guiWelcomePanelField(self).pointer)
            Panel_setVisibility(guiWelcomePanelField(self), PANEL_VISIBLE);

        return;
    }

    WorkspaceMediaKind mk = ProjectSession_mediaKindForPath(absPath);

    if (mk == WORKSPACE_MEDIA_SVG && guiSvgViewerField(self).pointer) {
        (discard) SvgPanel_loadFile(guiSvgViewerField(self), absPath);
        Panel_setVisibility(SvgPanel_panel(guiSvgViewerField(self)), PANEL_VISIBLE);
        return;
    }

    if (mk == WORKSPACE_MEDIA_IMAGE && guiImageViewerField(self).pointer) {
        Frame frame = SemicolonGuiApp_frame(self);
        Graphics g = Frame_graphics(frame);
        ImageArena arena = Frame_assetArena(frame);
        GraphicsImage img;
        memset(&img, 0, sizeof(GraphicsImage));
        Panel imgView = guiImageViewerField(self);
        Panel_clearImages(imgView);
        if (g.pointer && arena.pointer && Compositor_loadImageFile(g, arena, absPath, 1024u, &img)) {
            (discard) Panel_addImageFitted(imgView, img, 0.0f, 0.0f,
                                           Panel_width(imgView),
                                           Panel_height(imgView),
                                           IMAGE_FIT_CONTAIN, 1.0f, false);
        }
        Panel_setVisibility(imgView, PANEL_VISIBLE);
        return;
    }

    if (mk == WORKSPACE_MEDIA_VIDEO && guiVideoViewerField(self).pointer) {
        (discard) VideoPanel_openFile(guiVideoViewerField(self), absPath);
        Panel_setVisibility(VideoPanel_panel(guiVideoViewerField(self)), PANEL_VISIBLE);
        return;
    }

    if (mk == WORKSPACE_MEDIA_SCENE3D && guiSceneViewerField(self).pointer) {
        Panel_setVisibility(ScenePanel_panel(guiSceneViewerField(self)), PANEL_VISIBLE);
        ScenePanel_renderFrameNow(guiSceneViewerField(self));
        return;
    }

    ProjectSession *session = SemicolonGuiApp_session(self);
    FileBuffer *buf = ProjectSession_buffer(session);
    string text = guiFileBufferLoaded(buf) ? guiFileBufferDataConst(buf) : "";

    if (mk == WORKSPACE_MEDIA_MARKDOWN && guiMdViewerField(self).pointer) {
        MarkdownPanel_setMarkdown(guiMdViewerField(self), text);
        Panel_setVisibility(MarkdownPanel_panel(guiMdViewerField(self)), PANEL_VISIBLE);
        return;
    }

    CodeField cf = SemicolonGuiApp_codeField(self);
    if (cf.pointer) {
        guiSetSyncingTextField(self, true);
        CodeField_setText(cf, text);
        TextInput_setSelection(CodeField_editor(cf), 0u, 0u);
        ParseBridge *pb = ProjectSession_parse(session);
        ParseLangVersion ver = ParseBridge_activeVersion(pb);
        string lang = (ver != PARSE_VER_AUTO)
            ? ParseLangVersion_name(ver)
            : ParseLangId_name(ParseBridge_activeLang(pb));
        CodeField_setLanguage(cf, lang);
        guiSetSyncingTextField(self, false);
        Panel_setVisibility(CodeField_panel(cf), PANEL_VISIBLE);
    }
}

static fn guiPushHistory(SemicolonGuiApp *self, string absPath)
{
    if (!self || !absPath || absPath[0] == '\0')
        return;

    i32 curIdx = guiHistoryIndexField(self);
    u32 curCount = guiHistoryCountField(self);
    if (curIdx >= 0 && (u32) curIdx < curCount &&
        string_equals(guiHistoryEntryConst(self, (u32) curIdx), absPath)) {
        return;
    }

    u32 nextIdx = (u32) (curIdx + 1);
    if (nextIdx >= SEMICOLON_GUI_HISTORY_CAP)
        nextIdx = SEMICOLON_GUI_HISTORY_CAP - 1u;

    utf8 *slot = guiHistoryEntryMut(self, nextIdx);
    if (slot)
        snprintf(slot, SEMICOLON_PATH_CAP, "%s", absPath);

    guiSetHistoryState(self, nextIdx + 1u, (i32) nextIdx);
}

static fn guiOnOpenFolderClick([[maybe_unused]] Button btn, any ud)
{
    SemicolonGuiApp *self = (SemicolonGuiApp*) ud;
    if (!self)
        return;

    utf8 picked[RE_FILE_DIALOG_PATH_CAP];
    memset(picked, 0, sizeof(picked));
    if (ReFileDialog_folder("Open Project Folder", picked, sizeof(picked)))
        (discard) SemicolonGuiApp_openWorkspace(self, picked, nullptr);
}

static fn guiOnOpenWorktreeClick([[maybe_unused]] Button btn, any ud)
{
    SemicolonGuiApp *self = (SemicolonGuiApp*) ud;
    if (!self)
        return;

    (discard) SemicolonGuiApp_openWorkspace(self, "/Users/vexgraph/~v/worktree", nullptr);
}

static fn guiOnCodeChange([[maybe_unused]] CodeField cf, string code, any ud)
{
    SemicolonGuiApp *self = (SemicolonGuiApp*) ud;
    ProjectSession *session = SemicolonGuiApp_session(self);
    if (!self || guiSyncingTextField(self) || !session)
        return;

    FileBuffer *buf = ProjectSession_buffer(session);
    if (!guiFileBufferLoaded(buf))
        return;

    bytes len = code ? strlen(code) : 0u;
    guiFileBufferReplaceData(buf, code, len);
    (discard) ParseBridge_reparseActive(ProjectSession_parse(session), buf);
    guiSyncStatus(self);
}

static f32 guiHeaderLeftInset(const SemicolonGuiApp *self)
{
    f32 inset = 156.0f;
    Frame frame = SemicolonGuiApp_frame(self);
    if (frame.pointer && Frame_decorated(frame) == FRAME_DECORATED_NAKED) {
        f32 fScale = Frame_scale(frame);
        f32 wScale = Frame_displayScale(frame);
        if (fScale > 0.0f && wScale > 0.0f) {
            f32 ptToFrame = wScale / fScale;
            if (ptToFrame < 1.0f)
                ptToFrame = 1.0f;

            if (ptToFrame > 2.5f)
                ptToFrame = 2.5f;

            f32 scaled = 78.0f * ptToFrame + 16.0f;
            if (scaled > inset)
                inset = scaled;
        }
    }
    return inset;
}

static fn guiSyncLayout(SemicolonGuiApp *self, Rect rect)
{
    if (!self || rect.width <= 0.0f || rect.height <= 0.0f)
        return;

    f32 w = rect.width;
    f32 h = rect.height;
    f32 bodyH = h - SEMICOLON_GUI_HEADER_H - SEMICOLON_GUI_STATUS_H;
    if (bodyH < 120.0f)
        bodyH = 120.0f;

    f32 leftX = guiHeaderLeftInset(self);
    f32 fwdX = leftX + 34.0f;
    f32 tabX = leftX + 76.0f;
    f32 barItemY = 13.0f;

    if (guiHeaderBarField(self).pointer) {
        Panel_setLocation(guiHeaderBarField(self), 0.0f, 0.0f);
        Panel_setSize(guiHeaderBarField(self), w, SEMICOLON_GUI_HEADER_H);
    }
    if (guiBackBtnField(self).pointer)
        Panel_setLocation(guiBackBtnField(self), leftX, barItemY);

    if (guiFwdBtnField(self).pointer)
        Panel_setLocation(guiFwdBtnField(self), fwdX, barItemY);

    if (guiDiagBtnField(self).pointer)
        Panel_setLocation(Button_panel(guiDiagBtnField(self)), w - 154.0f, barItemY);

    if (guiOpenFolderBtnField(self).pointer)
        Panel_setLocation(Button_panel(guiOpenFolderBtnField(self)), w - 246.0f, barItemY);

    if (guiRunBtnField(self).pointer)
        Panel_setLocation(Button_panel(guiRunBtnField(self)), w - 330.0f, barItemY);

    if (guiTabBarField(self).pointer) {
        f32 rightReserve = 346.0f;
        f32 tabW = w - tabX - rightReserve;
        if (tabW < 120.0f)
            tabW = 120.0f;

        Panel_setLocation(FlexPanel_panel(guiTabBarField(self)), tabX, barItemY);
        Panel_setSize(FlexPanel_panel(guiTabBarField(self)), tabW, 30.0f);
    }

    if (guiSplitField(self).pointer) {
        Panel sp = SplitPanel_panel(guiSplitField(self));
        Panel_setLocation(sp, 0.0f, SEMICOLON_GUI_HEADER_H);
        Panel_setSize(sp, w, bodyH);
    }
    if (guiStatusBarField(self).pointer) {
        Panel_setLocation(guiStatusBarField(self), 0.0f, SEMICOLON_GUI_HEADER_H + bodyH);
        Panel_setSize(guiStatusBarField(self), w, SEMICOLON_GUI_STATUS_H);
        if (guiStatusRightField(self).pointer) {
            f32 rw = Label_width(guiStatusRightField(self));
            Label_setOffset(guiStatusRightField(self), w - rw - 16.0f, 6.0f);
        }
    }
}

static fn guiRootLayoutHook([[maybe_unused]] Panel panel, Rect resolvedRect, any ud)
{
    guiSyncLayout((SemicolonGuiApp*) ud, resolvedRect);
}

/**
 * Loads a project folder into the GUI session, populates the collapsible left
 * file explorer, and opens the requested or first project file.
 * @param self        owning SemicolonGuiApp
 * @param rootPath    project root directory path
 * @param initialFile optional initial file path to open (may be nullptr)
 * @return true when workspace loaded cleanly
 */
bool SemicolonGuiApp_openWorkspace(SemicolonGuiApp *self, string rootPath, string initialFile)
{
    if (!self || !rootPath || rootPath[0] == '\0')
        return false;

    ProjectSession *prev = SemicolonGuiApp_session(self);
    if (prev) {
        ProjectSession_destroy(prev);
        guiSetSessionField(self, nullptr);
    }

    ProjectSession *session = ProjectSession(rootPath);
    if (!session)
        return false;

    guiSetSessionField(self, session);
    guiSetHistoryState(self, 0u, -1);
    (discard) ProjectSession_scan(session);
    guiPopulateTreeRoot(self);

    if (initialFile && initialFile[0] != '\0') {
        if (SemicolonGuiApp_openPath(self, initialFile, true))
            return true;
    }

    u32 fcount = ProjectSession_fileCount(session);
    for (u32 i = 0u; i < fcount; i++) {
        const WorkspaceFile *wf = ProjectSession_fileAt(session, i);
        if (wf) {
            WorkspaceFile entry = guiWorkspaceFileRead(wf);
            if (!entry.isDir && SemicolonGuiApp_openPath(self, entry.absPath, true))
                return true;
        }
    }

    guiSyncTabs(self);
    guiSyncActiveView(self, nullptr);
    guiSyncStatus(self);
    return true;
}

/**
 * Opens a file in the matching viewer (CodeField, Markdown, SVG, image, video,
 * or 3D scene), updates tabs and history, and reveals it in CollapseListPanel.
 * @param self          owning SemicolonGuiApp
 * @param path          relative or absolute file path
 * @param recordHistory true to push onto back/forward navigation stack
 * @return true on success
 */
bool SemicolonGuiApp_openPath(SemicolonGuiApp *self, string path, bool recordHistory)
{
    ProjectSession *session = SemicolonGuiApp_session(self);
    if (!self || !session || !path || path[0] == '\0')
        return false;

    WorkspaceMediaKind mk = ProjectSession_mediaKindForPath(path);
    if (mk == WORKSPACE_MEDIA_CODE || mk == WORKSPACE_MEDIA_MARKDOWN) {
        if (!ProjectSession_openFile(session, path))
            return false;
    }

    FileBuffer *buf = ProjectSession_buffer(session);
    string absPath = (mk == WORKSPACE_MEDIA_CODE || mk == WORKSPACE_MEDIA_MARKDOWN)
        ? guiFileBufferAbsPath(buf)
        : path;

    if (recordHistory)
        guiPushHistory(self, absPath);

    guiRevealPathInTree(self, absPath);
    guiSyncTabs(self);
    guiSyncActiveView(self, absPath);
    guiSyncStatus(self);
    return true;
}

static bool guiShouldStartWelcome(string rootPath, string initialFile)
{
    if (initialFile && initialFile[0] != '\0')
        return false;

    if (!rootPath || rootPath[0] == '\0')
        return true;

    if (string_equals(rootPath, ".")) {
        utf8 cwd[SEMICOLON_PATH_CAP];
        if (getcwd(cwd, sizeof(cwd)) != nullptr && string_equals(cwd, "/"))
            return true;
    }
    return string_equals(rootPath, "/");
}

static Panel guiCreateNavIconButton(SemicolonGuiApp *self, SvgPanel icon,
                                     string svgXml, PanelPointerFn onRelease)
{
    Panel btn = Panel(30.0f, 30.0f);
    if (!btn.pointer || !icon.pointer) {
        Panel_destroy(&btn);
        return Panel_zero();
    }

    (discard) SvgPanel_setSvg(icon, svgXml);
    Panel_setLocation(SvgPanel_panel(icon), 5.0f, 5.0f);
    Panel_setPointerEvents(SvgPanel_panel(icon), PANEL_POINTER_NONE);

    Panel_setRadius(btn, 0.0f);
    Panel_setBackground(btn, 0u);
    Panel_setBorderWidth(btn, 0.0f);
    Panel_setPressLift(btn, 0.0f);
    Panel_onHover(btn, guiNavOnHover, self);
    Panel_onPress(btn, guiNavOnPress, self);
    Panel_onRelease(btn, onRelease, self);

    if (!Panel_add(btn, SvgPanel_panel(icon))) {
        Panel_destroy(&btn);
        return Panel_zero();
    }

    return btn;
}

;;CONSTRUCTOR
/**
 * Constructs the native Darling GUI shell for Semicolon with a naked
 * backdrop-blurred Frame, CollapseListPanel file tree, and Google Sans Code
 * typography across all controls.
 * @param rootPath    project root directory path (may be nullptr)
 * @param initialFile optional initial file path (may be nullptr)
 * @return newly allocated SemicolonGuiApp, or nullptr on allocation failure
 */
SemicolonGuiApp *SemicolonGuiApp_2(string rootPath, string initialFile)
{
    SemicolonGuiApp *self = (SemicolonGuiApp*) MemoryArena_alloc(
        Semicolon_arena(), 0u, sizeof(SemicolonGuiApp));
    if (!self)
        return nullptr;

    memset(self, 0, sizeof(SemicolonGuiApp));
    guiSetHistoryState(self, 0u, -1);

    SemicolonGuiTreeNode *treeNodes = (SemicolonGuiTreeNode*) MemoryArena_alloc(
        Semicolon_arena(), 0u, (bytes) SEMICOLON_GUI_MAX_NODES * sizeof(SemicolonGuiTreeNode));
    if (!treeNodes) {
        SemicolonGuiApp_destroy(self);
        return nullptr;
    }
    memset(treeNodes, 0, (bytes) SEMICOLON_GUI_MAX_NODES * sizeof(SemicolonGuiTreeNode));
    guiSetTreeNodesField(self, treeNodes);

    Frame frame = Frame("semicolon", SEMICOLON_GUI_WIN_W, SEMICOLON_GUI_WIN_H);
    SearchEverywhere *search = SearchEverywhere();
    guiSetFrameField(self, frame);
    guiSetSearchField(self, search);
    if (!frame.pointer || !search) {
        SemicolonGuiApp_destroy(self);
        return nullptr;
    }

    Frame_setDecorated(frame, FRAME_DECORATED_NAKED);
    Frame_setBackdropBlur(frame, 24.0f);
    Frame_setBackground(frame, ColorRGBA_pack(12u, 16u, 24u, 72u));

    Graphics g = Frame_graphics(frame);
    ImageArena arena = Frame_assetArena(frame);

    f32 bodyH = (f32) SEMICOLON_GUI_WIN_H - SEMICOLON_GUI_HEADER_H - SEMICOLON_GUI_STATUS_H;
    Panel rootPanel = Panel((f32) SEMICOLON_GUI_WIN_W, (f32) SEMICOLON_GUI_WIN_H);
    Panel headerBar = Panel((f32) SEMICOLON_GUI_WIN_W, SEMICOLON_GUI_HEADER_H);
    SvgPanel backIcon = SvgPanel(20.0f, 20.0f);
    SvgPanel fwdIcon = SvgPanel(20.0f, 20.0f);
    FlexPanel tabBar = FlexPanel(FLEX_ROW, 1000.0f, 30.0f);
    Button openFolderBtn = Button("open", 82.0f, 30.0f);
    Button runBtn = Button("run", 74.0f, 30.0f);
    Button diagBtn = Button("0!! 0! 0?", 140.0f, 30.0f);
    SplitPanel split = SplitPanel(SPLIT_ROW, (f32) SEMICOLON_GUI_WIN_W, bodyH);
    ScrollPanel railScroll = ScrollPanel(SEMICOLON_GUI_SIDEBAR_W, bodyH);
    CollapseListPanel fileTree = CollapseListPanel(SEMICOLON_GUI_SIDEBAR_W, bodyH);
    Panel viewerHost = Panel((f32) SEMICOLON_GUI_WIN_W - SEMICOLON_GUI_SIDEBAR_W, bodyH);
    Panel welcomePanel = Panel(960.0f, 540.0f);
    Label welcomeTitle = Label("Semicolon", ColorRGBA_pack(235u, 240u, 250u, 255u));
    Label welcomeSub = Label("Open a project folder to browse files, edit code, and preview media",
                              ColorRGBA_pack(154u, 162u, 178u, 255u));
    Button welcomeOpenBtn = Button("Open Folder...", 220.0f, 42.0f);
    Button welcomeWorktreeBtn = Button("Open worktree", 220.0f, 42.0f);
    CodeField codeField = CodeField(800.0f, 600.0f);
    SvgPanel svgViewer = SvgPanel(800.0f, 600.0f);
    MarkdownPanel mdViewer = MarkdownPanel(800.0f, 600.0f);
    Panel imageViewer = Panel(800.0f, 600.0f);
    VideoPanel videoViewer = VideoPanel(800.0f, 600.0f);
    ScenePanel sceneViewer = ScenePanel(800.0f, 600.0f);
    Panel statusBar = Panel((f32) SEMICOLON_GUI_WIN_W, SEMICOLON_GUI_STATUS_H);
    Label statusLeft = Label("", ColorRGBA_pack(176u, 188u, 208u, 255u));
    Label statusRight = Label("", ColorRGBA_pack(148u, 160u, 182u, 255u));

    if (g.pointer && arena.pointer) {
        SvgPanel_bindGraphics(backIcon, g, arena);
        SvgPanel_bindGraphics(fwdIcon, g, arena);
        SvgPanel_bindGraphics(svgViewer, g, arena);
        VideoPanel_bindGraphics(videoViewer, g, arena);
        ScenePanel_bindGraphics(sceneViewer, g, arena);
    }

    Panel backBtn = guiCreateNavIconButton(self, backIcon, TABLER_ARROW_LEFT, guiOnBackRelease);
    Panel fwdBtn = guiCreateNavIconButton(self, fwdIcon, TABLER_ARROW_RIGHT, guiOnFwdRelease);

    guiSetRootPanelField(self, rootPanel);
    guiSetHeaderBarField(self, headerBar);
    guiSetNavFields(self, backBtn, fwdBtn, backIcon, fwdIcon);
    guiSetHeaderControls(self, tabBar, openFolderBtn, runBtn, diagBtn);
    guiSetWorkspaceLayoutFields(self, split, railScroll, fileTree, viewerHost);
    guiSetWelcomeFields(self, welcomePanel, welcomeTitle, welcomeSub,
                        welcomeOpenBtn, welcomeWorktreeBtn);
    guiSetViewerFields(self, codeField, svgViewer, mdViewer, imageViewer, videoViewer, sceneViewer);
    guiSetStatusFields(self, statusBar, statusLeft, statusRight);

    if (!rootPanel.pointer || !headerBar.pointer || !backBtn.pointer || !fwdBtn.pointer || !backIcon.pointer || !fwdIcon.pointer ||
        !tabBar.pointer || !openFolderBtn.pointer || !runBtn.pointer || !diagBtn.pointer || !split.pointer || !railScroll.pointer ||
        !fileTree.pointer || !viewerHost.pointer || !welcomePanel.pointer || !welcomeTitle.pointer || !welcomeSub.pointer ||
        !welcomeOpenBtn.pointer || !welcomeWorktreeBtn.pointer || !codeField.pointer || !svgViewer.pointer ||
        !mdViewer.pointer || !imageViewer.pointer || !videoViewer.pointer || !sceneViewer.pointer ||
        !statusBar.pointer || !statusLeft.pointer || !statusRight.pointer) {
        SemicolonGuiApp_destroy(self);
        return nullptr;
    }

    Panel_setFillParent(rootPanel, true);
    Panel_setRadius(rootPanel, 0.0f);
    Panel_setBorderWidth(rootPanel, 0.0f);
    Panel_setBackground(rootPanel, 0u);
    Panel_setOnLayout(rootPanel, guiRootLayoutHook, self);

    Panel_setBackground(headerBar, ColorRGBA_pack(14u, 18u, 26u, 130u));
    Panel_setRadius(headerBar, 0.0f);
    Panel_setBorderWidth(headerBar, 0.0f);

    FlexPanel_setGap(tabBar, 4.0f);
    FlexPanel_setPadding(tabBar, 0.0f, 0.0f);
    FlexPanel_setAlign(tabBar, FLEX_CENTER);
    Panel_setBackground(FlexPanel_panel(tabBar), 0u);

    Panel_setRadius(Button_panel(openFolderBtn), 0.0f);
    Panel_setPressLift(Button_panel(openFolderBtn), 0.0f);
    Button_setColors(openFolderBtn,
                     ColorRGBA_pack(255u, 255u, 255u, 14u),
                     ColorRGBA_pack(255u, 255u, 255u, 28u),
                     ColorRGBA_pack(255u, 255u, 255u, 38u));
    Button_setBorderColors(openFolderBtn, 0u, 0u, 0.0f);
    Button_setFont(openFolderBtn, SEMICOLON_GUI_FONT, 17.0f, false);
    Button_onClick(openFolderBtn, guiOnOpenFolderClick, self);

    Panel_setRadius(Button_panel(runBtn), 0.0f);
    Panel_setPressLift(Button_panel(runBtn), 0.0f);
    Button_setColors(runBtn,
                     ColorRGBA_pack(45u, 96u, 52u, 195u),
                     ColorRGBA_pack(58u, 118u, 68u, 220u),
                     ColorRGBA_pack(36u, 78u, 42u, 210u));
    Button_setBorderColors(runBtn, 0u, 0u, 0.0f);
    Button_setFont(runBtn, SEMICOLON_GUI_FONT, 17.0f, true);

    Panel_setRadius(Button_panel(diagBtn), 0.0f);
    Panel_setPressLift(Button_panel(diagBtn), 0.0f);
    Button_setColors(diagBtn,
                     ColorRGBA_pack(255u, 255u, 255u, 14u),
                     ColorRGBA_pack(255u, 255u, 255u, 28u),
                     ColorRGBA_pack(255u, 255u, 255u, 38u));
    Button_setBorderColors(diagBtn, 0u, 0u, 0.0f);
    Button_setFont(diagBtn, SEMICOLON_GUI_FONT, 17.0f, false);

    (discard) Panel_add(headerBar, backBtn);
    (discard) Panel_add(headerBar, fwdBtn);
    (discard) Panel_add(headerBar, FlexPanel_panel(tabBar));
    (discard) Panel_add(headerBar, Button_panel(openFolderBtn));
    (discard) Panel_add(headerBar, Button_panel(runBtn));
    (discard) Panel_add(headerBar, Button_panel(diagBtn));

    Panel_setBackground(railScroll, ColorRGBA_pack(12u, 16u, 24u, 80u));
    Panel_setRadius(railScroll, 0.0f);
    Panel_setBorderWidth(railScroll, 0.0f);
    ScrollPanel_setFitWidth(railScroll, true);

    Panel_setBackground(CollapseListPanel_panel(fileTree), 0u);
    Panel_setRadius(CollapseListPanel_panel(fileTree), 0.0f);
    Panel_setBorderWidth(CollapseListPanel_panel(fileTree), 0.0f);
    CollapseListPanel_setFont(fileTree, SEMICOLON_GUI_FONT, 18.0f, false);
    CollapseListPanel_setIndent(fileTree, 20.0f);
    CollapseListPanel_setRowHeight(fileTree, 32.0f);
    CollapseListPanel_setListSpacing(fileTree, 0.0f, 0.0f);
    CollapseListPanel_setRowColors(
        fileTree,
        0u,
        ColorRGBA_pack(255u, 255u, 255u, 16u),
        ColorRGBA_pack(72u, 126u, 196u, 96u),
        0u);
    CollapseListPanel_onSelect(fileTree, guiOnTreeSelect, self);
    (discard) ScrollPanel_setContent(railScroll, CollapseListPanel_panel(fileTree));

    Panel_setBackground(viewerHost, ColorRGBA_pack(14u, 18u, 26u, 175u));
    Panel_setRadius(viewerHost, 0.0f);
    Panel_setBorderWidth(viewerHost, 0.0f);

    Panel_setFillParent(welcomePanel, true);
    Panel_setBackground(welcomePanel, 0u);
    Panel_setRadius(welcomePanel, 0.0f);
    Panel_setBorderWidth(welcomePanel, 0.0f);
    Label_setFont(welcomeTitle, SEMICOLON_GUI_FONT, 38.0f, true);
    Label_setOffset(welcomeTitle, 80.0f, 140.0f);
    Label_setFont(welcomeSub, SEMICOLON_GUI_FONT, 19.0f, false);
    Label_setOffset(welcomeSub, 80.0f, 196.0f);
    Panel_setLocation(Button_panel(welcomeOpenBtn), 80.0f, 252.0f);
    Panel_setRadius(Button_panel(welcomeOpenBtn), 0.0f);
    Panel_setPressLift(Button_panel(welcomeOpenBtn), 0.0f);
    Button_setColors(welcomeOpenBtn,
                     ColorRGBA_pack(53u, 88u, 132u, 210u),
                     ColorRGBA_pack(68u, 108u, 158u, 230u),
                     ColorRGBA_pack(40u, 70u, 108u, 225u));
    Button_setBorderColors(welcomeOpenBtn, 0u, 0u, 0.0f);
    Button_setFont(welcomeOpenBtn, SEMICOLON_GUI_FONT, 17.0f, true);
    Button_onClick(welcomeOpenBtn, guiOnOpenFolderClick, self);

    Panel_setLocation(Button_panel(welcomeWorktreeBtn), 316.0f, 252.0f);
    Panel_setRadius(Button_panel(welcomeWorktreeBtn), 0.0f);
    Panel_setPressLift(Button_panel(welcomeWorktreeBtn), 0.0f);
    Button_setColors(welcomeWorktreeBtn,
                     ColorRGBA_pack(255u, 255u, 255u, 18u),
                     ColorRGBA_pack(255u, 255u, 255u, 32u),
                     ColorRGBA_pack(255u, 255u, 255u, 42u));
    Button_setBorderColors(welcomeWorktreeBtn, 0u, 0u, 0.0f);
    Button_setFont(welcomeWorktreeBtn, SEMICOLON_GUI_FONT, 17.0f, false);
    Button_onClick(welcomeWorktreeBtn, guiOnOpenWorktreeClick, self);

    (discard) Panel_addLabel(welcomePanel, welcomeTitle);
    (discard) Panel_addLabel(welcomePanel, welcomeSub);
    (discard) Panel_add(welcomePanel, Button_panel(welcomeOpenBtn));
    (discard) Panel_add(welcomePanel, Button_panel(welcomeWorktreeBtn));

    Panel cfPanel = CodeField_panel(codeField);
    Panel_setFillParent(cfPanel, true);
    Panel_setRadius(cfPanel, 0.0f);
    Panel_setBorderWidth(cfPanel, 0.0f);
    Panel_setBackground(cfPanel, 0u);
    CodeField_setShowStatus(codeField, false);
    CodeField_setFont(codeField, SEMICOLON_GUI_FONT, SEMICOLON_GUI_CODE_PX, false);
    CodeField_setLigatures(codeField, false);
    CodeField_onChange(codeField, guiOnCodeChange, self);

    Panel_setFillParent(SvgPanel_panel(svgViewer), true);
    Panel_setFillParent(MarkdownPanel_panel(mdViewer), true);
    MarkdownPanel_setFlavor(mdViewer, MARKDOWN_FLAVOR_GITHUB);
    MarkdownPanel_setFontFamily(mdViewer, SEMICOLON_GUI_FONT);
    MarkdownPanel_setMonoFamily(mdViewer, SEMICOLON_GUI_FONT);
    Panel_setFillParent(imageViewer, true);
    Panel_setFillParent(VideoPanel_panel(videoViewer), true);
    Panel_setFillParent(ScenePanel_panel(sceneViewer), true);

    (discard) Panel_add(viewerHost, welcomePanel);
    (discard) Panel_add(viewerHost, cfPanel);
    (discard) Panel_add(viewerHost, SvgPanel_panel(svgViewer));
    (discard) Panel_add(viewerHost, MarkdownPanel_panel(mdViewer));
    (discard) Panel_add(viewerHost, imageViewer);
    (discard) Panel_add(viewerHost, VideoPanel_panel(videoViewer));
    (discard) Panel_add(viewerHost, ScenePanel_panel(sceneViewer));
    guiHideAllViewers(self);

    SplitPanel_setDividerThickness(split, 2.0f);
    SplitPanel_setDividerColor(split,
                               ColorRGBA_pack(255u, 255u, 255u, 24u),
                               ColorRGBA_pack(120u, 178u, 255u, 170u));
    (discard) SplitPanel_add(split, railScroll);
    (discard) SplitPanel_setAnchor(split, 0u, true);
    (discard) SplitPanel_add(split, viewerHost);

    Panel_setBackground(statusBar, ColorRGBA_pack(12u, 16u, 24u, 165u));
    Panel_setRadius(statusBar, 0.0f);
    Panel_setBorderWidth(statusBar, 0.0f);
    Label_setFont(statusLeft, SEMICOLON_GUI_FONT, 16.0f, false);
    Label_setFont(statusRight, SEMICOLON_GUI_FONT, 16.0f, false);
    Label_setOffset(statusLeft, 16.0f, 6.0f);
    (discard) Panel_addLabel(statusBar, statusLeft);
    (discard) Panel_addLabel(statusBar, statusRight);

    (discard) Panel_add(rootPanel, headerBar);
    (discard) Panel_add(rootPanel, SplitPanel_panel(split));
    (discard) Panel_add(rootPanel, statusBar);
    (discard) Frame_setContentPanel(frame, rootPanel);

    Rect initRect = Rect_4(0.0f, 0.0f, (f32) SEMICOLON_GUI_WIN_W, (f32) SEMICOLON_GUI_WIN_H);
    guiSyncLayout(self, initRect);

    if (guiShouldStartWelcome(rootPath, initialFile)) {
        guiPopulateTreeRoot(self);
        guiSyncTabs(self);
        guiSyncActiveView(self, nullptr);
        guiSyncStatus(self);
    } else {
        (discard) SemicolonGuiApp_openWorkspace(self, rootPath, initialFile);
    }

    return self;
}

;;DECONSTRUCT
/**
 * Destroys the SemicolonGuiApp shell in strict reverse ownership order.
 * @param self target SemicolonGuiApp
 */
fn SemicolonGuiApp_destroy(SemicolonGuiApp *self)
{
    if (!self)
        return;

    Frame fr = SemicolonGuiApp_frame(self);
    if (fr.pointer)
        Frame_destroy(&fr);

    if (guiTreeNodesField(self)) {
        MemoryArena_free(Semicolon_arena(), guiTreeNodesField(self));
        guiSetTreeNodesField(self, nullptr);
    }

    if (guiSearchField(self))
        SearchEverywhere_destroy(guiSearchField(self));

    if (SemicolonGuiApp_session(self))
        ProjectSession_destroy(SemicolonGuiApp_session(self));

    MemoryArena_free(Semicolon_arena(), self);
}

/**
 * Starts the interactive Darling Frame event loop.
 * @param self target SemicolonGuiApp
 * @return 0 on clean exit, 1 on failure
 */
i32 SemicolonGuiApp_run(SemicolonGuiApp *self)
{
    if (!self || !SemicolonGuiApp_frame(self).pointer)
        return 1;

    return Frame_run(SemicolonGuiApp_frame(self)) ? 0 : 1;
}

/**
 * Renders one GUI frame headlessly into outImage for automated verification.
 * @param self     target SemicolonGuiApp
 * @param width    target pixel width
 * @param height   target pixel height
 * @param outImage destination GraphicsImage
 * @return true on successful render
 */
bool SemicolonGuiApp_renderHeadless(SemicolonGuiApp *self, u32 width, u32 height,
                                    GraphicsImage *outImage)
{
    if (!self || !SemicolonGuiApp_frame(self).pointer || !outImage)
        return false;

    return Frame_renderInto(SemicolonGuiApp_frame(self), width, height, outImage);
}
