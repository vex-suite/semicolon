#ifndef SEMICOLON_V2_STATE_H
#define SEMICOLON_V2_STATE_H

#include "vex.h"
#include "ui/panel/terminal_panel.h"
#include "ui/panel/terminal_anchor.h"
#include "ui/text/terminal_text.h"
#include "ui/surface/terminal_canvas.h"
#include "ui/tree/terminal_tree_view.h"
#include "ui/markdown/terminal_markdown_view.h"
#include "editor/semicolon_syntax.h"

#include <time.h>

#define SEMICOLON_V2_MAX_TABS 16u
#define SEMICOLON_V2_MAX_ROWS 128u
#define SEMICOLON_V2_MAX_PATH 1024u
#define SEMICOLON_V2_RAIL_DEFAULT_WIDTH 50u
#define SEMICOLON_V2_RAIL_MIN_WIDTH 20u
#define SEMICOLON_V2_GUTTER_MIN_WIDTH 1u

typedef struct SemicolonDirEntry {
    utf8 entryName[256];
    bool isFolder;
} SemicolonDirEntry;

typedef struct SemicolonIgnorePattern {
    utf8 *patternText;
    bool isNegated;
    bool isDirectoryOnly;
    bool isAnchored;
    bool hasSlash;
} SemicolonIgnorePattern;

typedef struct SemicolonRailEntry {
    utf8 entryLabel[256];
    utf8 entryPath[SEMICOLON_V2_MAX_PATH];
    TerminalTreeNodeId parentNodeId;
    bool isFolder;
    bool isLoaded;
} SemicolonRailEntry;

typedef struct SemicolonEditorTab {
    utf8 tabPath[SEMICOLON_V2_MAX_PATH];
    utf8 tabLabel[256];
    utf8 tabDisplay[256];
    utf8 tabShown[256];
    TerminalText *tabTextView;
    TerminalChildId tabChildId;
    bytes tabPixelX;
    bytes tabPixelWidth;
    bool isPreviewMode;
} SemicolonEditorTab;

typedef struct SemicolonState {
    /** Project environment paths */
    utf8 railRootDirectory[SEMICOLON_V2_MAX_PATH];
    utf8 railLocationPath[SEMICOLON_V2_MAX_PATH];
    utf8 openFilePath[SEMICOLON_V2_MAX_PATH];

    /** Styling & mode configuration */
    u32 themeAccentColor;
    bool isNerdIcons;
    bool isDumpMode;
    bytes terminalWidth;
    bytes terminalHeight;

    /** Rail model */
    TerminalTreeView *treeView;
    SemicolonRailEntry *railEntries;
    bytes railEntryCount;
    bytes railEntryCapacity;
    TerminalTreeNodeId railRootNodeId;
    bytes railPanelWidth;
    bytes railRestoreWidth;
    bool isRailVisible;
    bool isRailWidthCustomized;
    bytes railScrollRow;
    bytes railColumnOffset;
    bytes railMaxColumn;

    /** Gitignore model */
    SemicolonIgnorePattern *ignorePatterns;
    bytes ignorePatternCount;
    bytes ignorePatternCapacity;
    struct timespec ignoreFileModifiedTime;
    bool isIgnoreStatValid;

    /** File buffer & editor model */
    utf8 openFileName[256];
    utf8 **fileLines;
    bytes *fileLineLengths;
    bytes fileLineCount;
    bytes fileLineCapacity;
    bytes cursorLineIndex;
    bytes cursorByteOffset;
    bool isCursorVisible;
    bool isFileDirty;
    bytes editorScrollTop;
    bytes editorScrollLeft;
    bytes lineNumberWidth;
    SemicolonSyntax *syntaxHighlighter;
    bool isSyntaxCurrent;
    bool isMarkdownFile;
    bool isMarkdownPreview;
    TerminalMarkdownView *markdownView;

    /** Editor tab strip */
    SemicolonEditorTab tabs[SEMICOLON_V2_MAX_TABS];
    bytes tabCount;
    bytes activeTabIndex;

    /** Layout panels (owned hierarchy) */
    TerminalPanel *rootMainPanel;
    TerminalPanel *headerPanel;
    TerminalPanel *railPanel;
    TerminalPanel *codePanel;
    TerminalPanel *footerPanel;
    TerminalPanel *editorSubPanel;
    TerminalPanel *gutterSubPanel;
    TerminalPanel *actionSubPanel;

    /** Child identities inside container panels */
    TerminalChildId headerChildId;
    TerminalChildId railChildId;
    TerminalChildId codeChildId;
    TerminalChildId footerChildId;
    TerminalChildId gutterChildId;
    TerminalChildId headerProjectSpacerChildId;

    /** Header UI elements */
    TerminalText *headerGripText;
    TerminalText *headerProjectSpacerText;

    /** Rail text widget pool */
    TerminalText *railRowTexts[SEMICOLON_V2_MAX_ROWS];
    utf8 railRowBuffers[SEMICOLON_V2_MAX_ROWS][512];
    bytes railRowCount;

    /** Editor & gutter text widget pool */
    TerminalText *gutterRowTexts[SEMICOLON_V2_MAX_ROWS];
    utf8 gutterRowBuffers[SEMICOLON_V2_MAX_ROWS][32];
    TerminalText *codeRowTexts[SEMICOLON_V2_MAX_ROWS];
    bytes codeRowCount;

    /** Action chip widgets */
    TerminalText *hintChipText;
    TerminalText *runChipText;
    TerminalText *codeModeChipText;
    TerminalText *previewModeChipText;

    /** Footer chip widgets */
    TerminalText *codeModeBadgeText;
    TerminalText *agentsModeBadgeText;
    TerminalText *breadcrumbText;
    utf8 breadcrumbBuffer[512];
    TerminalText *encodingChipText;
    TerminalText *timeChipText;
    utf8 timeChipBuffer[32];
    TerminalText *lineChipText;
    utf8 lineChipBuffer[32];
    TerminalText *projectChipText;
    utf8 projectChipBuffer[64];

    /** Interaction & dragging state */
    bool isSplitterHovered;
    bool isSplitterDragging;
    i32 dragStartXCoordinate;
    bytes dragStartRailWidth;
} SemicolonState;

SemicolonState *SemicolonState_0();
#define SemicolonState(...) CONSTRUCTOR_DISPATCH(SemicolonState, __VA_ARGS__)
fn SemicolonState_destroy(SemicolonState *semicolonState);
bool SemicolonState_openFile(SemicolonState *semicolonState, const utf8 *filePath);
bool SemicolonState_closeTab(SemicolonState *semicolonState, bytes tabIndex);
bool SemicolonState_switchTab(SemicolonState *semicolonState, bytes tabIndex);

/** Session Cache (persisting state across runs) */
fn SemicolonCache_load(SemicolonState *semicolonState, const utf8 *rootDirectory);
fn SemicolonCache_save(const SemicolonState *semicolonState);

/** Complete symmetric accessors and mutators (Java Law / Preferences 2.1) */
bytes SemicolonState_getTerminalWidth(const SemicolonState *semicolonState);
bytes SemicolonState_getTerminalHeight(const SemicolonState *semicolonState);
fn SemicolonState_setTerminalDimensions(SemicolonState *semicolonState, bytes terminalWidth, bytes terminalHeight);

bytes SemicolonState_getScrollTop(const SemicolonState *semicolonState);
bytes SemicolonState_getScrollLeft(const SemicolonState *semicolonState);
fn SemicolonState_setScrollTop(SemicolonState *semicolonState, bytes scrollTop);
fn SemicolonState_setScrollLeft(SemicolonState *semicolonState, bytes scrollLeft);
fn SemicolonState_scrollVertical(SemicolonState *semicolonState, i64 deltaRows);
fn SemicolonState_scrollHorizontal(SemicolonState *semicolonState, i64 deltaColumns);
fn SemicolonState_scrollToTop(SemicolonState *semicolonState);
fn SemicolonState_scrollToBottom(SemicolonState *semicolonState);

bytes SemicolonState_getRailWidth(const SemicolonState *semicolonState);
bytes SemicolonState_getRailRestoreWidth(const SemicolonState *semicolonState);
fn SemicolonState_setRailWidth(SemicolonState *semicolonState, bytes railWidth);
bool SemicolonState_isRailVisible(const SemicolonState *semicolonState);
fn SemicolonState_setRailVisible(SemicolonState *semicolonState, bool isVisible);
fn SemicolonState_toggleRailVisible(SemicolonState *semicolonState);
bool SemicolonState_isRailCustomized(const SemicolonState *semicolonState);
fn SemicolonState_setRailCustomized(SemicolonState *semicolonState, bool isCustomized);

bool SemicolonState_isSplitterHovered(const SemicolonState *semicolonState);
fn SemicolonState_setSplitterHovered(SemicolonState *semicolonState, bool isHovered);
bool SemicolonState_isSplitterDragging(const SemicolonState *semicolonState);
fn SemicolonState_setSplitterDragging(SemicolonState *semicolonState, bool isDragging);

bool SemicolonState_isDumpMode(const SemicolonState *semicolonState);
fn SemicolonState_setDumpMode(SemicolonState *semicolonState, bool isDumpMode);
bool SemicolonState_isNerdIcons(const SemicolonState *semicolonState);
fn SemicolonState_setNerdIcons(SemicolonState *semicolonState, bool isNerdIcons);
u32 SemicolonState_getThemeAccentColor(const SemicolonState *semicolonState);
fn SemicolonState_setThemeAccentColor(SemicolonState *semicolonState, u32 accentColor);

bool SemicolonState_isMarkdownFile(const SemicolonState *semicolonState);
bool SemicolonState_isMarkdownPreview(const SemicolonState *semicolonState);
fn SemicolonState_setMarkdownPreview(SemicolonState *semicolonState, bool isPreview);
fn SemicolonState_toggleMarkdownPreview(SemicolonState *semicolonState);

bytes SemicolonState_getFileLineCount(const SemicolonState *semicolonState);
bytes SemicolonState_getTabCount(const SemicolonState *semicolonState);
bytes SemicolonState_getActiveTabIndex(const SemicolonState *semicolonState);
const utf8 *SemicolonState_getOpenFilePath(const SemicolonState *semicolonState);
const utf8 *SemicolonState_getOpenFileName(const SemicolonState *semicolonState);
const utf8 *SemicolonState_getRailRootDirectory(const SemicolonState *semicolonState);
const utf8 *SemicolonState_getRailLocationPath(const SemicolonState *semicolonState);
fn SemicolonState_setRailLocationPath(SemicolonState *semicolonState, const utf8 *locationPath);
TerminalPanel *SemicolonState_getRootMainPanel(const SemicolonState *semicolonState);
TerminalTreeView *SemicolonState_getTreeView(const SemicolonState *semicolonState);
TerminalMarkdownView *SemicolonState_getMarkdownView(const SemicolonState *semicolonState);

/** General utility helpers */
bytes SemicolonUtil_cellsOf(const utf8 *byteSpan, bytes byteLength);
bytes SemicolonUtil_bytesForCells(const utf8 *byteSpan, bytes byteLength, bytes cellTarget);
fn SemicolonUtil_copyCellsEllipsis(const utf8 *sourceString, bytes maximumCells,
                                     utf8 *destinationBuffer, bytes destinationCapacity);
const utf8 *SemicolonUtil_iconUtf8(u32 codepointValue);

;;GETTER
static inline u32 *TerminalCanvas_fgMut(TerminalCanvas *c)
{
    return (*c).fg;
}
;;GETTER
static inline u16 *TerminalCanvas_stylesMut(TerminalCanvas *c)
{
    return (*c).styles;
}
;;GETTER
static inline bytes TerminalCanvas_x(const TerminalCanvas *c)
{
    return (*c).x;
}
;;GETTER
static inline bytes TerminalCanvas_y(const TerminalCanvas *c)
{
    return (*c).y;
}
;;GETTER
static inline bytes TerminalCanvas_gridWidth(const TerminalCanvas *c)
{
    return (*c).gridWidth;
}

;;GETTER
static inline utf8 *SemicolonState_railRootDirMut(SemicolonState *s)
{
    return (*s).railRootDirectory;
}
;;GETTER
static inline utf8 *SemicolonState_railLocationMut(SemicolonState *s)
{
    return (*s).railLocationPath;
}
;;GETTER
static inline utf8 *SemicolonState_openFilePathMut(SemicolonState *s)
{
    return (*s).openFilePath;
}
;;GETTER
static inline utf8 *SemicolonState_openFileNameMut(SemicolonState *s)
{
    return (*s).openFileName;
}
;;GETTER
static inline bytes SemicolonState_rawTerminalWidth(const SemicolonState *s)
{
    return (*s).terminalWidth;
}
;;GETTER
static inline bytes SemicolonState_rawTerminalHeight(const SemicolonState *s)
{
    return (*s).terminalHeight;
}
;;GETTER
static inline bytes SemicolonState_rawRailWidth(const SemicolonState *s)
{
    return (*s).railPanelWidth;
}
;;GETTER
static inline bytes SemicolonState_rawRailRestoreWidth(const SemicolonState *s)
{
    return (*s).railRestoreWidth;
}
;;GETTER
static inline bool SemicolonState_rawRailVisible(const SemicolonState *s)
{
    return (*s).isRailVisible;
}
;;GETTER
static inline bool SemicolonState_rawRailCustomized(const SemicolonState *s)
{
    return (*s).isRailWidthCustomized;
}
;;GETTER
static inline bool SemicolonState_rawIsNerdIcons(const SemicolonState *s)
{
    return (*s).isNerdIcons;
}
;;GETTER
static inline bool SemicolonState_rawIsDumpMode(const SemicolonState *s)
{
    return (*s).isDumpMode;
}
;;GETTER
static inline u32 SemicolonState_rawThemeAccent(const SemicolonState *s)
{
    return (*s).themeAccentColor;
}
;;GETTER
static inline bool SemicolonState_rawIsSplitterHovered(const SemicolonState *s)
{
    return (*s).isSplitterHovered;
}
;;GETTER
static inline bool SemicolonState_rawIsSplitterDragging(const SemicolonState *s)
{
    return (*s).isSplitterDragging;
}

;;SETTER
static inline fn SemicolonState_setRawRailWidth(SemicolonState *s, bytes w)
{
    (*s).railPanelWidth = w;
}
;;SETTER
static inline fn SemicolonState_setRawRailRestoreWidth(SemicolonState *s, bytes w)
{
    (*s).railRestoreWidth = w;
}
;;SETTER
static inline fn SemicolonState_setRawRailVisible(SemicolonState *s, bool v)
{
    (*s).isRailVisible = v;
}
;;SETTER
static inline fn SemicolonState_setRawTerminalWidth(SemicolonState *s, bytes w)
{
    (*s).terminalWidth = w;
}
;;SETTER
static inline fn SemicolonState_setRawTerminalHeight(SemicolonState *s, bytes h)
{
    (*s).terminalHeight = h;
}

;;GETTER
static inline SemicolonRailEntry *SemicolonState_railEntriesMut(const SemicolonState *s)
{
    return (*s).railEntries;
}
;;SETTER
static inline fn SemicolonState_setRailEntries(SemicolonState *s, SemicolonRailEntry *e)
{
    (*s).railEntries = e;
}
;;GETTER
static inline bytes SemicolonState_railEntryCount(const SemicolonState *s)
{
    return (*s).railEntryCount;
}
;;SETTER
static inline fn SemicolonState_setRailEntryCount(SemicolonState *s, bytes c)
{
    (*s).railEntryCount = c;
}
;;GETTER
static inline bytes SemicolonState_railEntryCapacity(const SemicolonState *s)
{
    return (*s).railEntryCapacity;
}
;;SETTER
static inline fn SemicolonState_setRailEntryCapacity(SemicolonState *s, bytes c)
{
    (*s).railEntryCapacity = c;
}
;;GETTER
static inline TerminalTreeNodeId SemicolonState_railRootNodeId(const SemicolonState *s)
{
    return (*s).railRootNodeId;
}
;;SETTER
static inline fn SemicolonState_setRailRootNodeId(SemicolonState *s, TerminalTreeNodeId id)
{
    (*s).railRootNodeId = id;
}
;;SETTER
static inline fn SemicolonState_setTreeView(SemicolonState *s, TerminalTreeView *tv)
{
    (*s).treeView = tv;
}

;;GETTER
static inline SemicolonIgnorePattern *SemicolonState_ignorePatternsMut(const SemicolonState *s)
{
    return (*s).ignorePatterns;
}
;;SETTER
static inline fn SemicolonState_setIgnorePatterns(SemicolonState *s, SemicolonIgnorePattern *p)
{
    (*s).ignorePatterns = p;
}
;;GETTER
static inline bytes SemicolonState_ignorePatternCount(const SemicolonState *s)
{
    return (*s).ignorePatternCount;
}
;;SETTER
static inline fn SemicolonState_setIgnorePatternCount(SemicolonState *s, bytes c)
{
    (*s).ignorePatternCount = c;
}
;;GETTER
static inline bytes SemicolonState_ignorePatternCapacity(const SemicolonState *s)
{
    return (*s).ignorePatternCapacity;
}
;;SETTER
static inline fn SemicolonState_setIgnorePatternCapacity(SemicolonState *s, bytes c)
{
    (*s).ignorePatternCapacity = c;
}
;;GETTER
static inline bool SemicolonState_isIgnoreStatValid(const SemicolonState *s)
{
    return (*s).isIgnoreStatValid;
}
;;SETTER
static inline fn SemicolonState_setIgnoreStatValid(SemicolonState *s, bool v)
{
    (*s).isIgnoreStatValid = v;
}

;;GETTER
static inline utf8 **SemicolonState_fileLinesMut(const SemicolonState *s)
{
    return (*s).fileLines;
}
;;SETTER
static inline fn SemicolonState_setFileLines(SemicolonState *s, utf8 **l)
{
    (*s).fileLines = l;
}
;;GETTER
static inline bytes *SemicolonState_fileLineLengthsMut(const SemicolonState *s)
{
    return (*s).fileLineLengths;
}
;;SETTER
static inline fn SemicolonState_setFileLineLengths(SemicolonState *s, bytes *l)
{
    (*s).fileLineLengths = l;
}
;;GETTER
static inline bytes SemicolonState_rawFileLineCount(const SemicolonState *s)
{
    return (*s).fileLineCount;
}
;;SETTER
static inline fn SemicolonState_setFileLineCount(SemicolonState *s, bytes c)
{
    (*s).fileLineCount = c;
}
;;GETTER
static inline bytes SemicolonState_fileLineCapacity(const SemicolonState *s)
{
    return (*s).fileLineCapacity;
}
;;SETTER
static inline fn SemicolonState_setFileLineCapacity(SemicolonState *s, bytes c)
{
    (*s).fileLineCapacity = c;
}
;;GETTER
static inline bytes SemicolonState_cursorLineIndex(const SemicolonState *s)
{
    return (*s).cursorLineIndex;
}
;;GETTER
static inline bytes SemicolonState_cursorByteOffset(const SemicolonState *s)
{
    return (*s).cursorByteOffset;
}
;;GETTER
static inline bool SemicolonState_isCursorVisible(const SemicolonState *s)
{
    return (*s).isCursorVisible;
}
;;SETTER
static inline fn SemicolonState_setIsCursorVisible(SemicolonState *s, bool v)
{
    (*s).isCursorVisible = v;
}
;;GETTER
static inline bytes SemicolonState_editorScrollTop(const SemicolonState *s)
{
    return (*s).editorScrollTop;
}
;;SETTER
static inline fn SemicolonState_setEditorScrollTop(SemicolonState *s, bytes t)
{
    (*s).editorScrollTop = t;
}
;;GETTER
static inline bytes SemicolonState_editorScrollLeft(const SemicolonState *s)
{
    return (*s).editorScrollLeft;
}
;;SETTER
static inline fn SemicolonState_setEditorScrollLeft(SemicolonState *s, bytes l)
{
    (*s).editorScrollLeft = l;
}
;;GETTER
static inline bytes SemicolonState_lineNumberWidth(const SemicolonState *s)
{
    return (*s).lineNumberWidth;
}
;;SETTER
static inline fn SemicolonState_setLineNumberWidth(SemicolonState *s, bytes w)
{
    (*s).lineNumberWidth = w;
}
;;GETTER
static inline SemicolonSyntax *SemicolonState_syntaxHighlighter(const SemicolonState *s)
{
    return (*s).syntaxHighlighter;
}
;;SETTER
static inline fn SemicolonState_setSyntaxHighlighter(SemicolonState *s, SemicolonSyntax *sh)
{
    (*s).syntaxHighlighter = sh;
}
;;GETTER
static inline bool SemicolonState_isSyntaxCurrent(const SemicolonState *s)
{
    return (*s).isSyntaxCurrent;
}
;;SETTER
static inline fn SemicolonState_setSyntaxCurrent(SemicolonState *s, bool v)
{
    (*s).isSyntaxCurrent = v;
}
;;SETTER
static inline fn SemicolonState_setIsMarkdownFile(SemicolonState *s, bool v)
{
    (*s).isMarkdownFile = v;
}
;;GETTER
static inline bool SemicolonState_rawIsMarkdownFile(const SemicolonState *s)
{
    return (*s).isMarkdownFile;
}
;;GETTER
static inline bool SemicolonState_rawIsMarkdownPreview(const SemicolonState *s)
{
    return (*s).isMarkdownPreview;
}
;;SETTER
static inline fn SemicolonState_setRawMarkdownPreview(SemicolonState *s, bool v)
{
    (*s).isMarkdownPreview = v;
}
;;SETTER
static inline fn SemicolonState_setMarkdownView(SemicolonState *s, TerminalMarkdownView *mv)
{
    (*s).markdownView = mv;
}

;;GETTER
static inline SemicolonEditorTab *SemicolonState_tabAt(SemicolonState *s, bytes i)
{
    return &(*s).tabs[i];
}
;;GETTER
static inline bytes SemicolonState_rawTabCount(const SemicolonState *s)
{
    return (*s).tabCount;
}
;;SETTER
static inline fn SemicolonState_setRawTabCount(SemicolonState *s, bytes c)
{
    (*s).tabCount = c;
}
;;GETTER
static inline bytes SemicolonState_rawActiveTabIndex(const SemicolonState *s)
{
    return (*s).activeTabIndex;
}
;;SETTER
static inline fn SemicolonState_setRawActiveTabIndex(SemicolonState *s, bytes i)
{
    (*s).activeTabIndex = i;
}

;;SETTER
static inline fn SemicolonState_setRootMainPanel(SemicolonState *s, TerminalPanel *p)
{
    (*s).rootMainPanel = p;
}
;;GETTER
static inline TerminalPanel *SemicolonState_headerPanel(const SemicolonState *s)
{
    return (*s).headerPanel;
}
;;SETTER
static inline fn SemicolonState_setHeaderPanel(SemicolonState *s, TerminalPanel *p)
{
    (*s).headerPanel = p;
}
;;SETTER
static inline fn SemicolonState_setRailPanel(SemicolonState *s, TerminalPanel *p)
{
    (*s).railPanel = p;
}
;;SETTER
static inline fn SemicolonState_setCodePanel(SemicolonState *s, TerminalPanel *p)
{
    (*s).codePanel = p;
}
;;SETTER
static inline fn SemicolonState_setFooterPanel(SemicolonState *s, TerminalPanel *p)
{
    (*s).footerPanel = p;
}
;;SETTER
static inline fn SemicolonState_setEditorSubPanel(SemicolonState *s, TerminalPanel *p)
{
    (*s).editorSubPanel = p;
}
;;SETTER
static inline fn SemicolonState_setGutterSubPanel(SemicolonState *s, TerminalPanel *p)
{
    (*s).gutterSubPanel = p;
}
;;GETTER
static inline TerminalPanel *SemicolonState_actionSubPanel(const SemicolonState *s)
{
    return (*s).actionSubPanel;
}
;;SETTER
static inline fn SemicolonState_setActionSubPanel(SemicolonState *s, TerminalPanel *p)
{
    (*s).actionSubPanel = p;
}

;;SETTER
static inline fn SemicolonState_setHeaderChildId(SemicolonState *s, TerminalChildId id)
{
    (*s).headerChildId = id;
}
;;GETTER
static inline TerminalChildId SemicolonState_headerChildId(const SemicolonState *s)
{
    return (*s).headerChildId;
}
;;SETTER
static inline fn SemicolonState_setRailChildId(SemicolonState *s, TerminalChildId id)
{
    (*s).railChildId = id;
}
;;GETTER
static inline TerminalChildId SemicolonState_railChildId(const SemicolonState *s)
{
    return (*s).railChildId;
}
;;SETTER
static inline fn SemicolonState_setCodeChildId(SemicolonState *s, TerminalChildId id)
{
    (*s).codeChildId = id;
}
;;GETTER
static inline TerminalChildId SemicolonState_codeChildId(const SemicolonState *s)
{
    return (*s).codeChildId;
}
;;SETTER
static inline fn SemicolonState_setFooterChildId(SemicolonState *s, TerminalChildId id)
{
    (*s).footerChildId = id;
}
;;GETTER
static inline TerminalChildId SemicolonState_footerChildId(const SemicolonState *s)
{
    return (*s).footerChildId;
}
;;SETTER
static inline fn SemicolonState_setGutterChildId(SemicolonState *s, TerminalChildId id)
{
    (*s).gutterChildId = id;
}
;;SETTER
static inline fn SemicolonState_setHeaderProjectSpacerChildId(SemicolonState *s, TerminalChildId id)
{
    (*s).headerProjectSpacerChildId = id;
}
;;GETTER
static inline TerminalChildId SemicolonState_headerProjectSpacerChildId(const SemicolonState *s)
{
    return (*s).headerProjectSpacerChildId;
}

;;SETTER
static inline fn SemicolonState_setHeaderGripText(SemicolonState *s, TerminalText *t)
{
    (*s).headerGripText = t;
}
;;SETTER
static inline fn SemicolonState_setHeaderProjectSpacerText(SemicolonState *s, TerminalText *t)
{
    (*s).headerProjectSpacerText = t;
}

;;GETTER
static inline TerminalText *SemicolonState_railRowTextAt(const SemicolonState *s, bytes i)
{
    return (*s).railRowTexts[i];
}
;;SETTER
static inline fn SemicolonState_setRailRowTextAt(SemicolonState *s, bytes i, TerminalText *t)
{
    (*s).railRowTexts[i] = t;
}
;;GETTER
static inline utf8 *SemicolonState_railRowBufferAt(SemicolonState *s, bytes i)
{
    return (*s).railRowBuffers[i];
}
;;GETTER
static inline bytes SemicolonState_railRowCount(const SemicolonState *s)
{
    return (*s).railRowCount;
}
;;SETTER
static inline fn SemicolonState_setRailRowCount(SemicolonState *s, bytes c)
{
    (*s).railRowCount = c;
}

;;GETTER
static inline TerminalText *SemicolonState_gutterRowTextAt(const SemicolonState *s, bytes i)
{
    return (*s).gutterRowTexts[i];
}
;;SETTER
static inline fn SemicolonState_setGutterRowTextAt(SemicolonState *s, bytes i, TerminalText *t)
{
    (*s).gutterRowTexts[i] = t;
}
;;GETTER
static inline utf8 *SemicolonState_gutterRowBufferAt(SemicolonState *s, bytes i)
{
    return (*s).gutterRowBuffers[i];
}
;;GETTER
static inline TerminalText *SemicolonState_codeRowTextAt(const SemicolonState *s, bytes i)
{
    return (*s).codeRowTexts[i];
}
;;SETTER
static inline fn SemicolonState_setCodeRowTextAt(SemicolonState *s, bytes i, TerminalText *t)
{
    (*s).codeRowTexts[i] = t;
}
;;GETTER
static inline bytes SemicolonState_codeRowCount(const SemicolonState *s)
{
    return (*s).codeRowCount;
}
;;SETTER
static inline fn SemicolonState_setCodeRowCount(SemicolonState *s, bytes c)
{
    (*s).codeRowCount = c;
}

;;SETTER
static inline fn SemicolonState_setHintChipText(SemicolonState *s, TerminalText *t)
{
    (*s).hintChipText = t;
}
;;GETTER
static inline TerminalText *SemicolonState_codeModeChipText(const SemicolonState *s)
{
    return (*s).codeModeChipText;
}
;;SETTER
static inline fn SemicolonState_setCodeModeChipText(SemicolonState *s, TerminalText *t)
{
    (*s).codeModeChipText = t;
}
;;GETTER
static inline TerminalText *SemicolonState_previewModeChipText(const SemicolonState *s)
{
    return (*s).previewModeChipText;
}
;;SETTER
static inline fn SemicolonState_setPreviewModeChipText(SemicolonState *s, TerminalText *t)
{
    (*s).previewModeChipText = t;
}

;;SETTER
static inline fn SemicolonState_setCodeModeBadgeText(SemicolonState *s, TerminalText *t)
{
    (*s).codeModeBadgeText = t;
}
;;SETTER
static inline fn SemicolonState_setAgentsModeBadgeText(SemicolonState *s, TerminalText *t)
{
    (*s).agentsModeBadgeText = t;
}
;;GETTER
static inline TerminalText *SemicolonState_breadcrumbText(const SemicolonState *s)
{
    return (*s).breadcrumbText;
}
;;SETTER
static inline fn SemicolonState_setBreadcrumbText(SemicolonState *s, TerminalText *t)
{
    (*s).breadcrumbText = t;
}
;;GETTER
static inline utf8 *SemicolonState_breadcrumbBufferMut(SemicolonState *s)
{
    return (*s).breadcrumbBuffer;
}
;;SETTER
static inline fn SemicolonState_setEncodingChipText(SemicolonState *s, TerminalText *t)
{
    (*s).encodingChipText = t;
}
;;GETTER
static inline TerminalText *SemicolonState_timeChipText(const SemicolonState *s)
{
    return (*s).timeChipText;
}
;;SETTER
static inline fn SemicolonState_setTimeChipText(SemicolonState *s, TerminalText *t)
{
    (*s).timeChipText = t;
}
;;GETTER
static inline utf8 *SemicolonState_timeChipBufferMut(SemicolonState *s)
{
    return (*s).timeChipBuffer;
}
;;GETTER
static inline TerminalText *SemicolonState_lineChipText(const SemicolonState *s)
{
    return (*s).lineChipText;
}
;;SETTER
static inline fn SemicolonState_setLineChipText(SemicolonState *s, TerminalText *t)
{
    (*s).lineChipText = t;
}
;;GETTER
static inline utf8 *SemicolonState_lineChipBufferMut(SemicolonState *s)
{
    return (*s).lineChipBuffer;
}
;;SETTER
static inline fn SemicolonState_setProjectChipText(SemicolonState *s, TerminalText *t)
{
    (*s).projectChipText = t;
}
;;GETTER
static inline utf8 *SemicolonState_projectChipBufferMut(SemicolonState *s)
{
    return (*s).projectChipBuffer;
}

;;GETTER
static inline utf8 *SemicolonRailEntry_labelMut(SemicolonRailEntry *e)
{
    return (*e).entryLabel;
}
;;GETTER
static inline utf8 *SemicolonRailEntry_pathMut(SemicolonRailEntry *e)
{
    return (*e).entryPath;
}
;;GETTER
static inline TerminalTreeNodeId SemicolonRailEntry_parentNodeId(const SemicolonRailEntry *e)
{
    return (*e).parentNodeId;
}
;;SETTER
static inline fn SemicolonRailEntry_setParentNodeId(SemicolonRailEntry *e, TerminalTreeNodeId id)
{
    (*e).parentNodeId = id;
}
;;GETTER
static inline bool SemicolonRailEntry_isFolder(const SemicolonRailEntry *e)
{
    return (*e).isFolder;
}
;;SETTER
static inline fn SemicolonRailEntry_setIsFolder(SemicolonRailEntry *e, bool f)
{
    (*e).isFolder = f;
}
;;GETTER
static inline bool SemicolonRailEntry_isLoaded(const SemicolonRailEntry *e)
{
    return (*e).isLoaded;
}
;;SETTER
static inline fn SemicolonRailEntry_setIsLoaded(SemicolonRailEntry *e, bool l)
{
    (*e).isLoaded = l;
}

;;GETTER
static inline utf8 *SemicolonEditorTab_pathMut(SemicolonEditorTab *t)
{
    return (*t).tabPath;
}
;;GETTER
static inline utf8 *SemicolonEditorTab_labelMut(SemicolonEditorTab *t)
{
    return (*t).tabLabel;
}
;;GETTER
static inline utf8 *SemicolonEditorTab_displayMut(SemicolonEditorTab *t)
{
    return (*t).tabDisplay;
}
;;GETTER
static inline utf8 *SemicolonEditorTab_shownMut(SemicolonEditorTab *t)
{
    return (*t).tabShown;
}
;;GETTER
static inline TerminalText *SemicolonEditorTab_textView(const SemicolonEditorTab *t)
{
    return (*t).tabTextView;
}
;;SETTER
static inline fn SemicolonEditorTab_setTextView(SemicolonEditorTab *t, TerminalText *v)
{
    (*t).tabTextView = v;
}
;;GETTER
static inline TerminalChildId SemicolonEditorTab_childId(const SemicolonEditorTab *t)
{
    return (*t).tabChildId;
}
;;SETTER
static inline fn SemicolonEditorTab_setChildId(SemicolonEditorTab *t, TerminalChildId id)
{
    (*t).tabChildId = id;
}
;;GETTER
static inline bytes SemicolonEditorTab_pixelX(const SemicolonEditorTab *t)
{
    return (*t).tabPixelX;
}
;;SETTER
static inline fn SemicolonEditorTab_setPixelX(SemicolonEditorTab *t, bytes x)
{
    (*t).tabPixelX = x;
}
;;GETTER
static inline bytes SemicolonEditorTab_pixelWidth(const SemicolonEditorTab *t)
{
    return (*t).tabPixelWidth;
}
;;SETTER
static inline fn SemicolonEditorTab_setPixelWidth(SemicolonEditorTab *t, bytes w)
{
    (*t).tabPixelWidth = w;
}
;;SETTER
static inline fn SemicolonEditorTab_setPreviewMode(SemicolonEditorTab *t, bool p)
{
    (*t).isPreviewMode = p;
}

#endif
