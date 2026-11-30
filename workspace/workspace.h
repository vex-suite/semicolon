#ifndef SEMICOLON_WORKSPACE_H
#define SEMICOLON_WORKSPACE_H

#include "vex.h"
#include "parse.h"
#include "ui/surface/terminal_canvas.h"

#define SEMICOLON_PATH_CAP     512u
#define SEMICOLON_NAME_CAP     128u
#define SEMICOLON_LINE_CAP     512u
#define SEMICOLON_MAX_FILES    512u
#define SEMICOLON_MAX_TABS     12u
#define SEMICOLON_MAX_TARGETS  64u
#define SEMICOLON_LOG_CAP      1024u

;;CLASSNAME("WorkspaceFile")

/**
 * Single visible row in the collapsible project tree rail (folder or file).
 *
 * utf8 relPath[]   - project-relative path
 * utf8 absPath[]   - absolute filesystem path
 * utf8 baseName[]  - display filename or directory name
 * ParseLangId lang - detected language from most-vexing-parse
 * u32 parseFileId  - file id in ParseProjectIndex (0 if unindexed)
 * u32 depth        - indentation depth (0 = project root)
 * u32 iconGlyph    - Nerd Font Unicode codepoint from icon_catalog.h
 * u32 iconColor    - packed 0xRRGGBBAA foreground color for icon
 * bool isDir       - true when entry is a directory
 * bool expanded    - true when directory is currently expanded
 */
typedef struct WorkspaceFile {
    utf8 relPath[SEMICOLON_PATH_CAP];
    utf8 absPath[SEMICOLON_PATH_CAP];
    utf8 baseName[SEMICOLON_NAME_CAP];
    ParseLangId lang;
    u32 parseFileId;
    u32 depth;
    u32 iconGlyph;
    u32 iconColor;
    bool isDir;
    bool expanded;
} WorkspaceFile;

;;CLASSNAME("OpenTab")

/**
 * Open editor tab entry shown in the top tab strip.
 *
 * utf8 absPath[]   - absolute path of file
 * utf8 relPath[]   - project-relative path
 * utf8 baseName[]  - short tab label
 * u32 iconGlyph    - Nerd Font glyph
 * u32 iconColor    - packed 0xRRGGBBAA icon color
 */
typedef struct OpenTab {
    utf8 absPath[SEMICOLON_PATH_CAP];
    utf8 relPath[SEMICOLON_PATH_CAP];
    utf8 baseName[SEMICOLON_NAME_CAP];
    u32 iconGlyph;
    u32 iconColor;
} OpenTab;

;;CLASSNAME("BuildTargetInfo")

/**
 * Target summary discovered from .smc/.b/graph.json.
 *
 * utf8 name[]    - target name in graph.json
 * utf8 kind[]    - target kind (exe, lib, jar)
 * utf8 adapter[] - language adapter name (c, objc, cpp, java, rust)
 * utf8 output[]  - output artifact path
 */
typedef struct BuildTargetInfo {
    utf8 name[SEMICOLON_NAME_CAP];
    utf8 kind[32];
    utf8 adapter[32];
    utf8 output[SEMICOLON_PATH_CAP];
} BuildTargetInfo;

;;CLASSNAME("FileBuffer")

/**
 * Arena-backed editable UTF-8 text buffer for the active file.
 *
 * utf8 absPath[]  - absolute path of loaded file
 * utf8 relPath[]  - project-relative display path
 * utf8 *data      - arena-backed NUL-terminated text bytes
 * bytes length    - active byte length
 * bytes capacity  - allocated byte capacity
 * u32 cursorLine  - 0-based cursor line
 * u32 cursorCol   - 0-based cursor column
 * u32 scrollTop   - 0-based first visible line
 * bool dirty      - true when buffer has unsaved edits
 * bool loaded     - true when a file is open
 */
typedef struct FileBuffer {
    utf8 absPath[SEMICOLON_PATH_CAP];
    utf8 relPath[SEMICOLON_PATH_CAP];
    utf8 *data;
    bytes length;
    bytes capacity;
    u32 cursorLine;
    u32 cursorCol;
    u32 scrollTop;
    bool dirty;
    bool loaded;
} FileBuffer;

;;CLASSNAME("ParseBridge")

/**
 * Live 4-pillar bridge connecting Semicolon to most-vexing-parse (vex/parse).
 *
 * ParseEngine *engine           - owns ParseEngine with all 13 built-in adapters
 * u32 activeFileId              - ParseProjectIndex fileId of active buffer
 * ParseLangId activeLang        - detected language of active buffer
 * u32 hardCompileCount          - Tier 1 count on active buffer
 * u32 hardBehaviorCount         - Tier 2 count on active buffer
 * u32 suggestiveCount           - Tier 3 count on active buffer
 * u32 proseGrammarCount         - Tier 4 count on active buffer
 * u32 sequenceFaultCount        - Pillar 2 VarSequence fault count
 */
typedef struct ParseBridge {
    ParseEngine *engine;
    ParseTheme theme;
    u32 activeFileId;
    ParseLangId activeLang;
    u32 hardCompileCount;
    u32 hardBehaviorCount;
    u32 suggestiveCount;
    u32 proseGrammarCount;
    u32 sequenceFaultCount;
} ParseBridge;

;;CLASSNAME("BuildRunner")

/**
 * Child-process supervisor running b graph / b box against .smc/.b/graph.json
 * with an arena-backed streaming log ring.
 *
 * utf8 bPath[]        - resolved path to b binary or b.sh
 * utf8 *lines         - flat arena ring of SEMICOLON_LOG_CAP * SEMICOLON_LINE_CAP bytes
 * u32 lineCount       - total lines currently stored (0..SEMICOLON_LOG_CAP)
 * u32 scrollTop       - top visible log line index
 * i32 childPid        - running child PID (0 when idle)
 * i32 pipeFd          - non-blocking read fd for child stdout/stderr (-1 when idle)
 * i32 lastExitCode    - exit code of last completed command
 * bool running        - true while child process is live
 * bool hasRun         - true after at least one build/run command
 * utf8 lastCommand[]  - human-readable summary of last command
 */
typedef struct BuildRunner {
    utf8 bPath[SEMICOLON_PATH_CAP];
    utf8 *lines;
    u32 lineCount;
    u32 scrollTop;
    i32 childPid;
    i32 pipeFd;
    i32 lastExitCode;
    bool running;
    bool hasRun;
    utf8 lastCommand[SEMICOLON_PATH_CAP];
} BuildRunner;

;;CLASSNAME("ProjectSession")

/**
 * Workspace session owning project root, .smc/.b paths, collapsible tree rail,
 * open editor tabs, active FileBuffer, ParseBridge, BuildRunner, and targets.
 *
 * utf8 rootPath[]          - absolute project root directory
 * utf8 projectName[]       - base directory name of rootPath
 * utf8 smcDir[]            - <root>/.smc directory path
 * utf8 bDir[]              - <root>/.smc/.b directory path
 * utf8 graphPath[]         - <root>/.smc/.b/graph.json path
 * utf8 compileCmdsPath[]   - <root>/.smc/compile_commands.json path
 * WorkspaceFile *files     - arena-backed visible tree rail rows
 * u32 fileCount            - number of visible rows in rail
 * u32 selectedFileIndex    - highlighted row in rail
 * u32 railScrollTop        - first visible rail row
 * OpenTab tabs[]           - open editor tab strip
 * u32 tabCount             - active open tab count
 * u32 activeTabIndex       - active tab index
 * BuildTargetInfo *targets - arena-backed target summaries from graph.json
 * u32 targetCount          - number of targets parsed from graph.json
 * u32 selectedTargetIndex  - selected target index on BuildPage
 * FileBuffer buffer        - active open file buffer
 * ParseBridge *parse       - owns live 4-pillar ParseBridge, 1:1
 * BuildRunner *runner      - owns b BuildRunner, 1:1
 * utf8 statusMessage[]     - transient user feedback message
 */
typedef struct ProjectSession {
    utf8 rootPath[SEMICOLON_PATH_CAP];
    utf8 projectName[SEMICOLON_NAME_CAP];
    utf8 smcDir[SEMICOLON_PATH_CAP];
    utf8 bDir[SEMICOLON_PATH_CAP];
    utf8 graphPath[SEMICOLON_PATH_CAP];
    utf8 compileCmdsPath[SEMICOLON_PATH_CAP];
    WorkspaceFile *files;
    u32 fileCount;
    u32 selectedFileIndex;
    u32 railScrollTop;
    OpenTab tabs[SEMICOLON_MAX_TABS];
    u32 tabCount;
    u32 activeTabIndex;
    BuildTargetInfo *targets;
    u32 targetCount;
    u32 selectedTargetIndex;
    FileBuffer buffer;
    ParseBridge *parse;
    BuildRunner *runner;
    utf8 statusMessage[SEMICOLON_LINE_CAP];
} ProjectSession;

ParseBridge *ParseBridge_0();
#define ParseBridge(...) CONSTRUCTOR_DISPATCH(ParseBridge, __VA_ARGS__)
fn ParseBridge_destroy(ParseBridge *self);
bool ParseBridge_indexProject(ParseBridge *self, ProjectSession *session);
bool ParseBridge_reparseActive(ParseBridge *self, const FileBuffer *buffer);
bool ParseBridge_emitGraph(const ParseBridge *self, string graphPath,
                           string projectRoot, string compileCmdsPath);
const ParseFileResult *ParseBridge_activeResult(const ParseBridge *self);
TerminalPen ParseBridge_penForHighlight(const ParseBridge *self, ParseHighlightKind kind);
const ParseTheme *ParseBridge_theme(const ParseBridge *self);
fn ParseBridge_setTheme(ParseBridge *self, ParseTheme theme);
u32 ParseBridge_hardCompileCount(const ParseBridge *self);
u32 ParseBridge_hardBehaviorCount(const ParseBridge *self);
u32 ParseBridge_suggestiveCount(const ParseBridge *self);
u32 ParseBridge_proseGrammarCount(const ParseBridge *self);
u32 ParseBridge_sequenceFaultCount(const ParseBridge *self);
ParseLangId ParseBridge_activeLang(const ParseBridge *self);

BuildRunner *BuildRunner_0();
#define BuildRunner(...) CONSTRUCTOR_DISPATCH(BuildRunner, __VA_ARGS__)
fn BuildRunner_destroy(BuildRunner *self);
bool BuildRunner_discoverB(BuildRunner *self, string projectRoot);
bool BuildRunner_startGraphBuild(BuildRunner *self, string projectRoot,
                                 string graphPath, string targetName);
bool BuildRunner_startGraphRun(BuildRunner *self, string projectRoot,
                               string graphPath, string targetName);
bool BuildRunner_startBox(BuildRunner *self, string projectRoot, string targetName);
bool BuildRunner_poll(BuildRunner *self);
fn BuildRunner_stop(BuildRunner *self);
fn BuildRunner_clear(BuildRunner *self);
fn BuildRunner_appendLine(BuildRunner *self, string line);
u32 BuildRunner_lineCount(const BuildRunner *self);
string BuildRunner_lineAt(const BuildRunner *self, u32 index);
bool BuildRunner_isRunning(const BuildRunner *self);
i32 BuildRunner_lastExitCode(const BuildRunner *self);
bool BuildRunner_hasRun(const BuildRunner *self);
string BuildRunner_lastCommand(const BuildRunner *self);
string BuildRunner_bPath(const BuildRunner *self);

ProjectSession *ProjectSession_1(string rootPath);
#define ProjectSession(...) CONSTRUCTOR_DISPATCH(ProjectSession, __VA_ARGS__)
fn ProjectSession_destroy(ProjectSession *self);
bool ProjectSession_scan(ProjectSession *self);
bool ProjectSession_indexAndSync(ProjectSession *self);
bool ProjectSession_toggleDir(ProjectSession *self, u32 index);
bool ProjectSession_openFile(ProjectSession *self, string path);
bool ProjectSession_openFileIndex(ProjectSession *self, u32 index);
bool ProjectSession_selectTab(ProjectSession *self, u32 tabIndex);
bool ProjectSession_closeTab(ProjectSession *self, u32 tabIndex);
bool ProjectSession_saveActive(ProjectSession *self);
bool ProjectSession_syncSmcGraph(ProjectSession *self);
bool ProjectSession_reloadTargets(ProjectSession *self);
fn ProjectSession_iconForFile(string baseName, bool isDir, bool expanded,
                              u32 *outGlyph, u32 *outColor);

bool FileBuffer_insertChar(FileBuffer *buf, utf8 ch);
bool FileBuffer_backspace(FileBuffer *buf);
bool FileBuffer_newline(FileBuffer *buf);
fn FileBuffer_moveCursor(FileBuffer *buf, i32 dLine, i32 dCol);
u32 FileBuffer_lineCount(const FileBuffer *buf);
bool FileBuffer_lineSlice(const FileBuffer *buf, u32 lineIdx, bytes *outStart, bytes *outLen);

string ProjectSession_rootPath(const ProjectSession *self);
string ProjectSession_projectName(const ProjectSession *self);
string ProjectSession_graphPath(const ProjectSession *self);
string ProjectSession_statusMessage(const ProjectSession *self);
fn ProjectSession_setStatus(ProjectSession *self, string message);
u32 ProjectSession_fileCount(const ProjectSession *self);
const WorkspaceFile *ProjectSession_fileAt(const ProjectSession *self, u32 index);
u32 ProjectSession_selectedFile(const ProjectSession *self);
fn ProjectSession_setSelectedFile(ProjectSession *self, u32 index);
u32 ProjectSession_railScroll(const ProjectSession *self);
fn ProjectSession_setRailScroll(ProjectSession *self, u32 scrollTop);
u32 ProjectSession_tabCount(const ProjectSession *self);
const OpenTab *ProjectSession_tabAt(const ProjectSession *self, u32 index);
u32 ProjectSession_activeTab(const ProjectSession *self);
u32 ProjectSession_targetCount(const ProjectSession *self);
const BuildTargetInfo *ProjectSession_targetAt(const ProjectSession *self, u32 index);
u32 ProjectSession_selectedTarget(const ProjectSession *self);
fn ProjectSession_setSelectedTarget(ProjectSession *self, u32 index);
FileBuffer *ProjectSession_buffer(ProjectSession *self);
ParseBridge *ProjectSession_parse(ProjectSession *self);
BuildRunner *ProjectSession_runner(ProjectSession *self);

#endif
