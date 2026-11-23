#ifndef SEMICOLON_MAIN_TUI_MAIN_H
#define SEMICOLON_MAIN_TUI_MAIN_H

#include "vex.h"
#include "ui/panel/terminal_panel.h"
#include "ui/text/terminal_text.h"
#include "ui/surface/terminal_canvas.h"
#include "ui/tree/terminal_tree_view.h"
#include "events/terminal_input.h"
#include "ui/markdown/terminal_markdown_view.h"
#include "editor/semicolon_syntax.h"
#include <sys/stat.h>

#ifndef TUI_MAX_ROWS
#define TUI_MAX_ROWS 160
#endif

#ifndef TUI_RAIL_TEXT
#define TUI_RAIL_TEXT 96
#endif

/** Document undo/redo snapshot with individually owned UTF-8 line copies. */
typedef struct FileSnapshot {
    utf8 **lineStorage;
    const utf8 **lines;
    bytes *lineLengths;
    bytes *lineCapacities;
    u8 *lineEndings;
    bytes lineCount;
    bytes lineCapacity;
    bytes cursorLine;
    bytes cursorByte;
    u64 revision;
    bool valid;
} FileSnapshot;

/** Bounded stack of document snapshots for undo or redo history. */
typedef struct FileSnapshotStack {
    FileSnapshot *items;
    bytes count;
    bytes capacity;
} FileSnapshotStack;

/** Undo/redo stack pair with pending pre-edit capture and revision counters. */
typedef struct FileHistory {
    FileSnapshotStack undo;
    FileSnapshotStack redo;
    FileSnapshot pending;
    bool pendingValid;
    u64 currentRevision;
    u64 nextRevision;
    u64 savedRevision;
} FileHistory;

/** Editable in-memory file buffer with UTF-8 lines, cursor, syntax state, and undo history. */
typedef struct FileText {
    utf8 **lineStorage;
    bytes length;
    const utf8 **lines;
    bytes *lineLengths;
    bytes *lineCapacities;
    u8 *lineEndings;
    bytes lineCount;
    bytes lineCapacity;
    bytes longestCells;
    bytes longestLine;
    bytes cursorLine;
    bytes cursorByte;
    bool cursorVisible;
    u64 lastEditNs;
    bool dirty;
    bool saveFailed;
    bool baselineValid;
    struct stat baseline;
    utf8 name[64];
    SemicolonSyntax *syntax;
    bool syntaxPending;
    bool syntaxCurrent;
    FileHistory history;
} FileText;

/** Editor tab slot storing file path, display labels, suspended buffer, and view handles. */
typedef struct EditorTab {
    utf8 path[1024];
    utf8 label[128];
    utf8 display[160];
    utf8 shown[160];
    FileText suspended;
    bytes x;
    bytes width;
    bool preview;
    TerminalText *view;
    TerminalChildId child;
} EditorTab;

/** Visible editor row pairing a gutter text object with a code text object. */
typedef struct TuiRow {
    TerminalText *gutter;
    TerminalText *code;
} TuiRow;

/** Top-level terminal scene holding panels, visible rows, rail rows, header chips, and markdown view state. */
typedef struct Scene {
    TerminalPanel *root;
    TerminalPanel *header;
    TerminalPanel *rail;
    TerminalPanel *centre;
    TerminalPanel *editor;
    TerminalPanel *codeActions;
    TerminalChildId railId;
    TerminalChildId gutterId;
    TerminalChildId editorId;
    bool editorPanelVisible;
    TerminalChildId projectTextId;
    TerminalChildId gripId;
    TerminalChildId warningId;
    bytes headerLeftWidth;
    bool railVisible;
    bool edgeRailHandle;
    bytes railRestoreWidth;
    bool warningVisible;
    TuiRow rows[TUI_MAX_ROWS];
    bytes rowCount;
    TerminalText *lineChip;
    TerminalText *projectChip;
    TerminalText *timeChip;
    TerminalText *gripChip;
    TerminalText *warningText;
    TerminalText *warningLabel;
    bool gripHovered;
    bytes railWidth;
    bytes numberWidth;
    TerminalText *railRows[TUI_MAX_ROWS];
    bytes railRowCount;
    utf8 railText[TUI_MAX_ROWS][TUI_RAIL_TEXT];
    TerminalText *breadcrumb;
    TerminalText *activeTab;
    TerminalText *languageHints;
    TerminalText *runHint;
    TerminalText *runTab;
    TerminalChildId runTabId;
    utf8 runTabText[160];
    utf8 runTabShown[160];
    TerminalText *codeMode;
    TerminalText *previewMode;
    TerminalMarkdownView *markdown;
    bool markdownFile;
    bool preview;
    bytes codeModeWidth;
    bytes previewModeWidth;
    bytes markdownModeGap;
    bytes copiedBlock;
    u64 copiedUntilNs;
    utf8 markdownNotice[48];
    u64 markdownNoticeUntilNs;
} Scene;

/** File-tree rail entry storing display label, absolute path, parent node, and load state. */
typedef struct RailEntry {
    utf8 label[TUI_RAIL_TEXT];
    utf8 path[1024];
    TerminalTreeNodeId parent;
    bool loaded;
    bool folder;
} RailEntry;

/** Pointer, divider-drag, scrollbar-tracking, and mouse-capture interaction state. */
typedef struct Interaction {
    TerminalInput input;
    bool grabbing;
    bool dividerHovered;
    bool tracking;
    bytes trackX;
    bytes trackLeft;
    bytes grabX;
    bytes grabWidth;
    bool gripPress;
    bool grabMoved;
    u64 lastDividerClickNs;
    bool haveLastDividerClick;
    bool pressed;
    bool havePointer;
    bytes pointerX;
    bytes pointerY;
    bool mouseCapture;
    u64 mouseCaptureUntilNs;
    bool mouseCaptureDetect;
} Interaction;

/** Directory scan entry pairing a filename with its folder flag. */
typedef struct DirEntry {
    utf8 name[TUI_RAIL_TEXT];
    bool folder;
} DirEntry;

/** Parsed .gitignore rule with negation, directory-only, anchor, and slash flags. */
typedef struct IgnorePattern {
    utf8 *text;
    bool negated;
    bool directoryOnly;
    bool anchored;
    bool hasSlash;
} IgnorePattern;

/** Viewport rectangle allocated to the rendered markdown view. */
typedef struct MarkdownContent {
    bytes x;
    bytes y;
    bytes width;
    bytes height;
} MarkdownContent;

/** Keyboard scroll delta in vertical rows and horizontal columns. */
typedef struct ScrollStep {
    bool keyed;
    i32 rows;
    i32 columns;
} ScrollStep;

#endif
