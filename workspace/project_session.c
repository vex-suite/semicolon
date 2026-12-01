#include "vex.h"
#include "workspace/workspace.h"
#include "nio/semicolon_memory.h"
#include "icon/icon_catalog.h"
#include "re/primitive/vex-string.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: ProjectSession
 * ============================================================================
 * Owns a Semicolon workspace session: project root, `.smc/.b` metadata paths,
 * hierarchical collapsible file tree with Nerd Font icons, open editor tabs,
 * active editable FileBuffer, live 4-pillar ParseBridge, discovered graph.json
 * targets, and the BuildRunner.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * CLASS: ProjectSession (workspace/project_session.c)
 * ============================================================================
 * --CONSTRUCTORS-------------------------
 * public   ProjectSession_1         opens project root and scans root tree
 *
 * --FUNCTIONS----------------------------
 * public   ProjectSession_destroy        releases all workspace resources
 * public   ProjectSession_scan           builds initial root tree + reloads targets
 * public   ProjectSession_indexAndSync   indexes full repo via parse + emits .smc/.b
 * public   ProjectSession_toggleDir      expands or collapses a folder row lazily
 * public   ProjectSession_openFile       loads file into FileBuffer and tab strip
 * public   ProjectSession_openFileIndex  toggles folder or opens file at rail row
 * public   ProjectSession_selectTab      switches active open tab
 * public   ProjectSession_closeTab       closes tab and activates neighbor
 * public   ProjectSession_saveActive     saves active buffer and refreshes graph
 * public   ProjectSession_syncSmcGraph   writes .smc/.b/graph.json + targets
 * public   ProjectSession_reloadTargets  parses targets from .smc/.b/graph.json
 * public   ProjectSession_iconForFile    resolves Nerd Font glyph + RGBA color
 * public   FileBuffer_*                  editable text buffer operations
 * ============================================================================
 */

;;GETTER
string ProjectSession_rootPath(const ProjectSession *self)
{
    if (!self)
        return "";

    return (*self).rootPath;
}

;;GETTER
string ProjectSession_projectName(const ProjectSession *self)
{
    if (!self)
        return "";

    return (*self).projectName;
}

;;GETTER
string ProjectSession_graphPath(const ProjectSession *self)
{
    if (!self)
        return "";

    return (*self).graphPath;
}

;;GETTER
string ProjectSession_statusMessage(const ProjectSession *self)
{
    if (!self)
        return "";

    return (*self).statusMessage;
}

;;GETTER
const WorktreeConfig *ProjectSession_worktree(const ProjectSession *self)
{
    if (!self)
        return nullptr;

    return &(*self).worktree;
}

;;GETTER
u32 ProjectSession_fileCount(const ProjectSession *self)
{
    if (!self)
        return 0u;

    return (*self).fileCount;
}

;;GETTER
const WorkspaceFile *ProjectSession_fileAt(const ProjectSession *self, u32 index)
{
    if (!self || !(*self).files || index >= (*self).fileCount)
        return nullptr;

    return &(*self).files[index];
}

;;GETTER
u32 ProjectSession_selectedFile(const ProjectSession *self)
{
    if (!self)
        return 0u;

    return (*self).selectedFileIndex;
}

;;GETTER
u32 ProjectSession_railScroll(const ProjectSession *self)
{
    if (!self)
        return 0u;

    return (*self).railScrollTop;
}

;;GETTER
u32 ProjectSession_tabCount(const ProjectSession *self)
{
    if (!self)
        return 0u;

    return (*self).tabCount;
}

;;GETTER
const OpenTab *ProjectSession_tabAt(const ProjectSession *self, u32 index)
{
    if (!self || index >= (*self).tabCount)
        return nullptr;

    return &(*self).tabs[index];
}

;;GETTER
u32 ProjectSession_activeTab(const ProjectSession *self)
{
    if (!self)
        return 0u;

    return (*self).activeTabIndex;
}

;;GETTER
u32 ProjectSession_targetCount(const ProjectSession *self)
{
    if (!self)
        return 0u;

    return (*self).targetCount;
}

;;GETTER
const BuildTargetInfo *ProjectSession_targetAt(const ProjectSession *self, u32 index)
{
    if (!self || !(*self).targets || index >= (*self).targetCount)
        return nullptr;

    return &(*self).targets[index];
}

;;GETTER
u32 ProjectSession_selectedTarget(const ProjectSession *self)
{
    if (!self)
        return 0u;

    return (*self).selectedTargetIndex;
}

;;GETTER
FileBuffer *ProjectSession_buffer(ProjectSession *self)
{
    if (!self)
        return nullptr;

    return &(*self).buffer;
}

;;GETTER
ParseBridge *ProjectSession_parse(ProjectSession *self)
{
    if (!self)
        return nullptr;

    return (*self).parse;
}

;;GETTER
BuildRunner *ProjectSession_runner(ProjectSession *self)
{
    if (!self)
        return nullptr;

    return (*self).runner;
}

;;SETTER
fn ProjectSession_setStatus(ProjectSession *self, string message)
{
    if (!self)
        return;

    memset((*self).statusMessage, 0, sizeof((*self).statusMessage));
    if (message)
        snprintf((*self).statusMessage, sizeof((*self).statusMessage), "%s", message);
}

;;SETTER
fn ProjectSession_setSelectedFile(ProjectSession *self, u32 index)
{
    if (!self)
        return;

    if ((*self).fileCount == 0u) {
        (*self).selectedFileIndex = 0u;
        return;
    }

    if (index >= (*self).fileCount)
        index = (*self).fileCount - 1u;

    (*self).selectedFileIndex = index;
}

;;SETTER
fn ProjectSession_setRailScroll(ProjectSession *self, u32 scrollTop)
{
    if (!self)
        return;

    (*self).railScrollTop = scrollTop;
}

;;SETTER
fn ProjectSession_setSelectedTarget(ProjectSession *self, u32 index)
{
    if (!self)
        return;

    if ((*self).targetCount == 0u) {
        (*self).selectedTargetIndex = 0u;
        return;
    }

    if (index >= (*self).targetCount)
        index = (*self).targetCount - 1u;

    (*self).selectedTargetIndex = index;
}

static bool ProjectSession_extMatches(string extList, string ext)
{
    if (!extList || !ext || ext[0] == 0)
        return false;

    bytes extLen = strlen(ext);
    string p = extList;
    while (*p != 0) {
        while (*p == ' ')
            p = p + 1;

        string start = p;
        while (*p != 0 && *p != ' ')
            p = p + 1;

        bytes tokLen = (bytes) (p - start);
        if (tokLen == extLen && strncmp(start, ext, extLen) == 0)
            return true;
    }
    return false;
}

/**
 * Resolves a Nerd Font icon glyph and packed 0xRRGGBBAA color for a file or folder.
 * @param baseName  filename or directory name
 * @param isDir     true for directories
 * @param expanded  true for expanded directories
 * @param outGlyph  destination Unicode codepoint
 * @param outColor  destination packed 0xRRGGBBAA color
 */
fn ProjectSession_iconForFile(string baseName, bool isDir, bool expanded,
                              u32 *outGlyph, u32 *outColor)
{
    if (!outGlyph || !outColor)
        return;

    if (isDir) {
        *outGlyph = expanded ? 0xF07Cu : 0xF07Bu;
        *outColor = 0xC58A52FFu;
        if (baseName) {
            for (bytes i = 0u; i < SEMICOLON_NAMED_ICON_COUNT; i++) {
                if (string_equals(SEMICOLON_NAMED_ICONS[i].name, baseName)) {
                    *outGlyph = SEMICOLON_NAMED_ICONS[i].glyph;
                    *outColor = (SEMICOLON_NAMED_ICONS[i].color << 8u) | 0xFFu;
                    return;
                }
            }
        }
        return;
    }

    *outGlyph = 0xF15Cu;
    *outColor = 0xA0A0AAFFu;
    if (!baseName)
        return;

    for (bytes i = 0u; i < SEMICOLON_NAMED_ICON_COUNT; i++) {
        if (string_equals(SEMICOLON_NAMED_ICONS[i].name, baseName)) {
            *outGlyph = SEMICOLON_NAMED_ICONS[i].glyph;
            *outColor = (SEMICOLON_NAMED_ICONS[i].color << 8u) | 0xFFu;
            return;
        }
    }

    string dot = strrchr(baseName, '.');
    if (!dot || dot[1] == 0)
        return;

    string ext = dot + 1;
    for (bytes i = 0u; i < SEMICOLON_ICON_CATALOG_COUNT; i++) {
        if (ProjectSession_extMatches(SEMICOLON_ICON_CATALOG[i].extensions, ext)) {
            *outGlyph = SEMICOLON_ICON_CATALOG[i].glyph;
            *outColor = (SEMICOLON_ICON_CATALOG[i].color << 8u) | 0xFFu;
            return;
        }
    }
}

static bool FileBuffer_ensureCap(FileBuffer *buf, bytes needed)
{
    if (!buf)
        return false;

    if ((*buf).capacity >= needed && (*buf).data)
        return true;

    bytes nextCap = (*buf).capacity > 0u ? (*buf).capacity * 2u : 4096u;
    while (nextCap < needed)
        nextCap = nextCap * 2u;

    utf8 *grown = (utf8*) Memory_alloc(0u, Semicolon_arena(), nextCap);
    if (!grown)
        return false;

    if ((*buf).data && (*buf).length > 0u)
        memcpy(grown, (*buf).data, (*buf).length + 1u);
    else
        grown[0] = 0u;

    if ((*buf).data)
        MemoryArena_free(Semicolon_arena(), (*buf).data);

    (*buf).data = grown;
    (*buf).capacity = nextCap;
    return true;
}

u32 FileBuffer_lineCount(const FileBuffer *buf)
{
    if (!buf || !(*buf).loaded)
        return 0u;

    u32 lines = 1u;
    if ((*buf).data) {
        for (bytes i = 0u; i < (*buf).length; i++) {
            if ((*buf).data[i] == '\n')
                lines = lines + 1u;
        }
    }
    return lines;
}

bool FileBuffer_lineSlice(const FileBuffer *buf, u32 lineIdx, bytes *outStart, bytes *outLen)
{
    if (!buf || !(*buf).loaded || !outStart || !outLen)
        return false;

    u32 curLine = 0u;
    bytes start = 0u;
    bytes len = (*buf).length;
    string data = (*buf).data ? (*buf).data : "";

    for (bytes i = 0u; i <= len; i++) {
        if (i == len || data[i] == '\n') {
            if (curLine == lineIdx) {
                bytes sliceLen = i - start;
                if (sliceLen > 0u && data[start + sliceLen - 1u] == '\r')
                    sliceLen = sliceLen - 1u;

                *outStart = start;
                *outLen = sliceLen;
                return true;
            }
            curLine = curLine + 1u;
            start = i + 1u;
        }
    }
    return false;
}

static bytes FileBuffer_caretOffset(const FileBuffer *buf)
{
    bytes start = 0u;
    bytes lineLen = 0u;
    if (!FileBuffer_lineSlice(buf, (*buf).cursorLine, &start, &lineLen))
        return (*buf).length;

    bytes col = (bytes) (*buf).cursorCol;
    if (col > lineLen)
        col = lineLen;

    return start + col;
}

bool FileBuffer_insertChar(FileBuffer *buf, utf8 ch)
{
    if (!buf || !(*buf).loaded)
        return false;

    if (!FileBuffer_ensureCap(buf, (*buf).length + 2u))
        return false;

    bytes pos = FileBuffer_caretOffset(buf);
    memmove((*buf).data + pos + 1u, (*buf).data + pos, (*buf).length - pos + 1u);
    (*buf).data[pos] = ch;
    (*buf).length = (*buf).length + 1u;
    (*buf).cursorCol = (*buf).cursorCol + 1u;
    (*buf).dirty = true;
    return true;
}

bool FileBuffer_newline(FileBuffer *buf)
{
    if (!buf || !(*buf).loaded)
        return false;

    if (!FileBuffer_insertChar(buf, '\n'))
        return false;

    (*buf).cursorLine = (*buf).cursorLine + 1u;
    (*buf).cursorCol = 0u;
    return true;
}

bool FileBuffer_backspace(FileBuffer *buf)
{
    if (!buf || !(*buf).loaded || (*buf).length == 0u)
        return false;

    bytes pos = FileBuffer_caretOffset(buf);
    if (pos == 0u)
        return false;

    bool mergedLine = ((*buf).data[pos - 1u] == '\n');
    u32 prevLineLen = 0u;
    if (mergedLine && (*buf).cursorLine > 0u) {
        bytes s = 0u;
        bytes l = 0u;
        if (FileBuffer_lineSlice(buf, (*buf).cursorLine - 1u, &s, &l))
            prevLineLen = (u32) l;
    }

    memmove((*buf).data + pos - 1u, (*buf).data + pos, (*buf).length - pos + 1u);
    (*buf).length = (*buf).length - 1u;
    (*buf).dirty = true;

    if (mergedLine && (*buf).cursorLine > 0u) {
        (*buf).cursorLine = (*buf).cursorLine - 1u;
        (*buf).cursorCol = prevLineLen;
    } else if ((*buf).cursorCol > 0u) {
        (*buf).cursorCol = (*buf).cursorCol - 1u;
    }
    return true;
}

fn FileBuffer_moveCursor(FileBuffer *buf, i32 dLine, i32 dCol)
{
    if (!buf || !(*buf).loaded)
        return;

    u32 total = FileBuffer_lineCount(buf);
    if (total == 0u)
        return;

    i32 nextLine = (i32) (*buf).cursorLine + dLine;
    if (nextLine < 0)
        nextLine = 0;

    if ((u32) nextLine >= total)
        nextLine = (i32) (total - 1u);

    (*buf).cursorLine = (u32) nextLine;

    bytes s = 0u;
    bytes l = 0u;
    (discard) FileBuffer_lineSlice(buf, (*buf).cursorLine, &s, &l);

    i32 nextCol = (i32) (*buf).cursorCol + dCol;
    if (nextCol < 0)
        nextCol = 0;

    if ((bytes) nextCol > l)
        nextCol = (i32) l;

    (*buf).cursorCol = (u32) nextCol;
}

static fn WorktreeConfig_parseArray(string json, string key, utf8 *destBase,
                                    bytes entryStride, u32 *outCount)
{
    *outCount = 0u;
    if (!json || !key || !destBase)
        return;

    utf8 pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    string hit = strstr(json, pat);
    if (!hit)
        return;

    string arrStart = strchr(hit + strlen(pat), '[');
    if (!arrStart)
        return;

    string arrEnd = strchr(arrStart + 1, ']');
    if (!arrEnd)
        return;

    string p = arrStart + 1;
    while (p < arrEnd && *outCount < WORKTREE_MAX_ROOTS) {
        string q1 = strchr(p, '"');
        if (!q1 || q1 >= arrEnd)
            break;

        string q2 = strchr(q1 + 1, '"');
        if (!q2 || q2 >= arrEnd)
            break;

        bytes len = (bytes) (q2 - (q1 + 1));
        while (len > 0u && q1[len] == '/')
            len = len - 1u;

        if (len > 0u) {
            if (len >= entryStride)
                len = entryStride - 1u;

            utf8 *slot = destBase + ((bytes) (*outCount) * entryStride);
            memcpy(slot, q1 + 1, len);
            slot[len] = 0u;
            *outCount = *outCount + 1u;
        }
        p = q2 + 1;
    }
}

static bool WorktreeConfig_pathMatchesRoot(string relPath, string root)
{
    if (!relPath || !root || root[0] == 0)
        return false;

    bytes rLen = strlen(root);
    if (strncmp(relPath, root, rLen) != 0)
        return false;

    return relPath[rLen] == 0 || relPath[rLen] == '/';
}

/**
 * Loads <projectRoot>/.smc/worktree.json into cfg if present.
 * @param cfg         destination WorktreeConfig
 * @param projectRoot absolute project root path
 * @return true when .smc/worktree.json was found and parsed
 */
bool WorktreeConfig_load(WorktreeConfig *cfg, string projectRoot)
{
    if (!cfg || !projectRoot)
        return false;

    memset(cfg, 0, sizeof(WorktreeConfig));
    snprintf((*cfg).configPath, sizeof((*cfg).configPath), "%s/.smc/worktree.json", projectRoot);

    FILE *f = fopen((*cfg).configPath, "rb");
    if (!f)
        return false;

    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return false;
    }

    i64 sz = ftell(f);
    if (sz <= 0 || sz > 262144) {
        fclose(f);
        return false;
    }

    rewind(f);
    utf8 *buf = (utf8*) Memory_alloc(0u, Semicolon_arena(), (bytes) sz + 1u);
    if (!buf) {
        fclose(f);
        return false;
    }

    bytes got = fread(buf, 1u, (bytes) sz, f);
    fclose(f);
    buf[got] = 0u;

    WorktreeConfig_parseArray(buf, "sourceRoots", &(*cfg).sourceRoots[0][0],
                              SEMICOLON_PATH_CAP, &(*cfg).sourceRootCount);
    WorktreeConfig_parseArray(buf, "testRoots", &(*cfg).testRoots[0][0],
                              SEMICOLON_PATH_CAP, &(*cfg).testRootCount);
    WorktreeConfig_parseArray(buf, "resourceRoots", &(*cfg).resourceRoots[0][0],
                              SEMICOLON_PATH_CAP, &(*cfg).resourceRootCount);
    WorktreeConfig_parseArray(buf, "excludeDirs", &(*cfg).excludeDirs[0][0],
                              SEMICOLON_NAME_CAP, &(*cfg).excludeDirCount);

    MemoryArena_free(Semicolon_arena(), buf);
    (*cfg).loaded = true;
    return true;
}

/**
 * Classifies a project-relative path against .smc/worktree.json roots.
 * @param cfg     loaded WorktreeConfig (may be nullptr)
 * @param relPath project-relative path
 * @return WorktreeRootKind classification
 */
WorktreeRootKind WorktreeConfig_classifyPath(const WorktreeConfig *cfg, string relPath)
{
    if (!cfg || !(*cfg).loaded || !relPath || relPath[0] == 0)
        return WORKTREE_ROOT_NONE;

    for (u32 i = 0u; i < (*cfg).testRootCount; i++) {
        if (WorktreeConfig_pathMatchesRoot(relPath, (*cfg).testRoots[i]))
            return WORKTREE_ROOT_TEST;
    }
    for (u32 i = 0u; i < (*cfg).resourceRootCount; i++) {
        if (WorktreeConfig_pathMatchesRoot(relPath, (*cfg).resourceRoots[i]))
            return WORKTREE_ROOT_RESOURCE;
    }
    for (u32 i = 0u; i < (*cfg).sourceRootCount; i++) {
        if (WorktreeConfig_pathMatchesRoot(relPath, (*cfg).sourceRoots[i]))
            return WORKTREE_ROOT_SOURCE;
    }
    return WORKTREE_ROOT_NONE;
}

/**
 * Checks whether a directory name or relative path is excluded by worktree.json.
 * @param cfg     WorktreeConfig (may be nullptr)
 * @param name    directory basename
 * @param relPath project-relative path
 * @return true when excluded
 */
bool WorktreeConfig_isExcluded(const WorktreeConfig *cfg, string name, string relPath)
{
    if (!cfg || !(*cfg).loaded)
        return false;

    for (u32 i = 0u; i < (*cfg).excludeDirCount; i++) {
        string ex = (*cfg).excludeDirs[i];
        if ((name && strcmp(name, ex) == 0) ||
            (relPath && WorktreeConfig_pathMatchesRoot(relPath, ex))) {
            return true;
        }
    }
    return false;
}

/**
 * Routes a file path to its viewer kind for Darling GUI / TUI tabs.
 * @param path filename or relative path
 * @return WorkspaceMediaKind
 */
WorkspaceMediaKind ProjectSession_mediaKindForPath(string path)
{
    if (!path)
        return WORKSPACE_MEDIA_CODE;

    string dot = strrchr(path, '.');
    if (!dot || dot[1] == 0)
        return WORKSPACE_MEDIA_CODE;

    string ext = dot + 1;
    if (ProjectSession_extMatches("md markdown mdx", ext))
        return WORKSPACE_MEDIA_MARKDOWN;

    if (ProjectSession_extMatches("svg", ext))
        return WORKSPACE_MEDIA_SVG;

    if (ProjectSession_extMatches("png jpg jpeg webp gif bmp ico tga", ext))
        return WORKSPACE_MEDIA_IMAGE;

    if (ProjectSession_extMatches("mp4 mov mkv webm avi m4v", ext))
        return WORKSPACE_MEDIA_VIDEO;

    if (ProjectSession_extMatches("obj gltf glb stl fbx ply", ext))
        return WORKSPACE_MEDIA_SCENE3D;

    return WORKSPACE_MEDIA_CODE;
}

static bool ProjectSession_shouldSkipEntry(string name, bool isDir)
{
    if (!name || string_equals(name, ".") || string_equals(name, "..") ||
        string_equals(name, ".DS_Store")) {
        return true;
    }

    if (isDir) {
        if (string_equals(name, ".git") || string_equals(name, ".b") ||
            string_equals(name, ".smc") || string_equals(name, ".build") ||
            string_equals(name, "build") || string_equals(name, "target") ||
            string_equals(name, "node_modules") || string_equals(name, "cmake-build-debug")) {
            return true;
        }
    }
    return false;
}

static i32 ProjectSession_compareFiles(const_any a, const_any b)
{
    const WorkspaceFile *fa = (const WorkspaceFile*) a;
    const WorkspaceFile *fb = (const WorkspaceFile*) b;
    if ((*fa).isDir != (*fb).isDir)
        return (*fa).isDir ? -1 : 1;

    return strcmp((*fa).baseName, (*fb).baseName);
}

static u32 ProjectSession_readDirChildren(ProjectSession *self, string relDir, u32 depth,
                                          WorkspaceFile *outBuf, u32 maxCount)
{
    utf8 fullDir[SEMICOLON_PATH_CAP];
    if (relDir && relDir[0] != 0)
        snprintf(fullDir, sizeof(fullDir), "%s/%s", (*self).rootPath, relDir);
    else
        snprintf(fullDir, sizeof(fullDir), "%s", (*self).rootPath);

    DIR *dir = opendir(fullDir);
    if (!dir)
        return 0u;

    u32 count = 0u;
    struct dirent *ent = readdir(dir);
    while (ent != nullptr && count < maxCount) {
        string name = (*ent).d_name;
        utf8 childRel[SEMICOLON_PATH_CAP];
        utf8 childAbs[SEMICOLON_PATH_CAP];
        if (relDir && relDir[0] != 0)
            snprintf(childRel, sizeof(childRel), "%s/%s", relDir, name);
        else
            snprintf(childRel, sizeof(childRel), "%s", name);

        snprintf(childAbs, sizeof(childAbs), "%s/%s", (*self).rootPath, childRel);

        struct stat st;
        if (lstat(childAbs, &st) == 0) {
            bool isDir = S_ISDIR(st.st_mode);
            bool isReg = S_ISREG(st.st_mode);
            bool excluded = isDir && WorktreeConfig_isExcluded(&(*self).worktree, name, childRel);
            if ((isDir || isReg) && !ProjectSession_shouldSkipEntry(name, isDir) && !excluded) {
                WorkspaceFile *wf = &outBuf[count];
                memset(wf, 0, sizeof(WorkspaceFile));
                snprintf((*wf).relPath, sizeof((*wf).relPath), "%s", childRel);
                snprintf((*wf).absPath, sizeof((*wf).absPath), "%s", childAbs);
                snprintf((*wf).baseName, sizeof((*wf).baseName), "%s", name);
                (*wf).isDir = isDir;
                (*wf).expanded = false;
                (*wf).depth = depth;
                (*wf).rootKind = WorktreeConfig_classifyPath(&(*self).worktree, childRel);
                (*wf).media = isDir ? WORKSPACE_MEDIA_CODE : ProjectSession_mediaKindForPath(childRel);
                (*wf).lang = isDir ? PARSE_LANG_UNKNOWN : ParseLangId_fromPath(childRel);
                ProjectSession_iconForFile(name, isDir, false, &(*wf).iconGlyph, &(*wf).iconColor);
                if (isDir) {
                    if ((*wf).rootKind == WORKTREE_ROOT_SOURCE)
                        (*wf).iconColor = 0x5CA9FFFFu;
                    else if ((*wf).rootKind == WORKTREE_ROOT_TEST)
                        (*wf).iconColor = 0x79B86AFFu;
                    else if ((*wf).rootKind == WORKTREE_ROOT_RESOURCE)
                        (*wf).iconColor = 0xC678DDFFu;
                }
                count = count + 1u;
            }
        }
        ent = readdir(dir);
    }
    closedir(dir);

    if (count > 1u)
        qsort(outBuf, count, sizeof(WorkspaceFile), ProjectSession_compareFiles);

    return count;
}

/**
 * Lists direct visible children of a project-relative directory for lazy tree
 * expansion in GUI/TUI file browsers.
 * @param self     ProjectSession instance
 * @param relDir   project-relative directory path (nullptr or "" for root)
 * @param depth    nesting depth assigned to returned entries
 * @param outBuf   caller-provided output array of WorkspaceFile records
 * @param maxCount maximum entries to write into outBuf
 * @return number of sorted directory/file entries written
 */
u32 ProjectSession_listDir(ProjectSession *self, string relDir, u32 depth,
                           WorkspaceFile *outBuf, u32 maxCount)
{
    if (!self || !outBuf || maxCount == 0u)
        return 0u;

    return ProjectSession_readDirChildren(self, relDir, depth, outBuf, maxCount);
}

/**
 * Expands or collapses a folder row in the hierarchical file rail.
 * @param self  ProjectSession instance
 * @param index row index in the rail
 * @return true when toggled
 */
bool ProjectSession_toggleDir(ProjectSession *self, u32 index)
{
    if (!self || index >= (*self).fileCount)
        return false;

    WorkspaceFile *node = &(*self).files[index];
    if (!(*node).isDir)
        return false;

    if ((*node).expanded) {
        u32 baseDepth = (*node).depth;
        u32 removeEnd = index + 1u;
        while (removeEnd < (*self).fileCount && (*self).files[removeEnd].depth > baseDepth)
            removeEnd = removeEnd + 1u;

        u32 removed = removeEnd - (index + 1u);
        if (removed > 0u) {
            u32 tail = (*self).fileCount - removeEnd;
            if (tail > 0u) {
                memmove(&(*self).files[index + 1u], &(*self).files[removeEnd],
                        (bytes) tail * sizeof(WorkspaceFile));
            }
            (*self).fileCount = (*self).fileCount - removed;
        }
        (*node).expanded = false;
        ProjectSession_iconForFile((*node).baseName, true, false,
                                   &(*node).iconGlyph, &(*node).iconColor);
        return true;
    }

    u32 room = SEMICOLON_MAX_FILES - (*self).fileCount;
    if (room == 0u)
        return false;

    u32 batchMax = room < 128u ? room : 128u;
    WorkspaceFile *children = (WorkspaceFile*) Memory_alloc(0u, Semicolon_arena(),
                                                            (bytes) batchMax * sizeof(WorkspaceFile));
    if (!children)
        return false;

    u32 childCount = ProjectSession_readDirChildren(self, (*node).relPath, (*node).depth + 1u,
                                                    children, batchMax);
    if (childCount > 0u) {
        u32 tail = (*self).fileCount - (index + 1u);
        if (tail > 0u) {
            memmove(&(*self).files[index + 1u + childCount], &(*self).files[index + 1u],
                    (bytes) tail * sizeof(WorkspaceFile));
        }
        memcpy(&(*self).files[index + 1u], children, (bytes) childCount * sizeof(WorkspaceFile));
        (*self).fileCount = (*self).fileCount + childCount;
    }
    MemoryArena_free(Semicolon_arena(), children);

    (*self).files[index].expanded = true;
    ProjectSession_iconForFile((*self).files[index].baseName, true, true,
                               &(*self).files[index].iconGlyph, &(*self).files[index].iconColor);
    return true;
}

static bool ProjectSession_extractJsonField(string objStart, string objEnd,
                                            string key, utf8 *dst, bytes cap)
{
    memset(dst, 0, cap);
    utf8 pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    string hit = strstr(objStart, pattern);
    if (!hit || hit >= objEnd)
        return false;

    string colon = strchr(hit + strlen(pattern), ':');
    if (!colon || colon >= objEnd)
        return false;

    string q1 = strchr(colon + 1, '"');
    if (!q1 || q1 >= objEnd)
        return false;

    string q2 = strchr(q1 + 1, '"');
    if (!q2 || q2 >= objEnd)
        return false;

    bytes len = (bytes) (q2 - (q1 + 1));
    if (len >= cap)
        len = cap - 1u;

    memcpy(dst, q1 + 1, len);
    dst[len] = 0u;
    return true;
}

bool ProjectSession_reloadTargets(ProjectSession *self)
{
    if (!self)
        return false;

    (*self).targetCount = 0u;
    FILE *f = fopen((*self).graphPath, "rb");
    if (!f)
        return false;

    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return false;
    }

    i64 sz = ftell(f);
    if (sz <= 0 || sz > 2097152) {
        fclose(f);
        return false;
    }

    rewind(f);
    utf8 *json = (utf8*) Memory_alloc(0u, Semicolon_arena(), (bytes) sz + 1u);
    if (!json) {
        fclose(f);
        return false;
    }

    bytes got = fread(json, 1u, (bytes) sz, f);
    fclose(f);
    json[got] = 0u;

    string cursor = json;
    while ((*self).targetCount < SEMICOLON_MAX_TARGETS) {
        string nameHit = strstr(cursor, "\"name\"");
        if (!nameHit)
            break;

        string nextHit = strstr(nameHit + 6, "\"name\"");
        string blockEnd = nextHit ? nextHit : (json + got);

        BuildTargetInfo *ti = &(*self).targets[(*self).targetCount];
        memset(ti, 0, sizeof(BuildTargetInfo));
        if (ProjectSession_extractJsonField(nameHit, blockEnd, "name", (*ti).name, sizeof((*ti).name))) {
            (discard) ProjectSession_extractJsonField(nameHit, blockEnd, "kind", (*ti).kind, sizeof((*ti).kind));
            (discard) ProjectSession_extractJsonField(nameHit, blockEnd, "adapter", (*ti).adapter, sizeof((*ti).adapter));
            (discard) ProjectSession_extractJsonField(nameHit, blockEnd, "output", (*ti).output, sizeof((*ti).output));
            (*self).targetCount = (*self).targetCount + 1u;
        }
        cursor = nameHit + 6;
    }

    MemoryArena_free(Semicolon_arena(), json);
    if ((*self).selectedTargetIndex >= (*self).targetCount)
        (*self).selectedTargetIndex = 0u;

    return true;
}

bool ProjectSession_syncSmcGraph(ProjectSession *self)
{
    if (!self)
        return false;

    (discard) mkdir((*self).smcDir, 0755);
    (discard) mkdir((*self).bDir, 0755);

    bool ok = ParseBridge_emitGraph((*self).parse, (*self).graphPath,
                                    (*self).rootPath, (*self).compileCmdsPath);
    if (ok) {
        (discard) ProjectSession_reloadTargets(self);
        ProjectSession_setStatus(self, "synced .smc/.b/graph.json");
    } else {
        ProjectSession_setStatus(self, "failed to emit .smc/.b/graph.json");
    }
    return ok;
}

;;CONSTRUCTOR
ProjectSession *ProjectSession_1(string rootPath)
{
    ProjectSession *self = (ProjectSession*) Memory_alloc(0u, Semicolon_arena(), sizeof(ProjectSession));
    if (!self)
        return nullptr;

    memset(self, 0, sizeof(ProjectSession));

    utf8 resolved[SEMICOLON_PATH_CAP];
    if (rootPath && rootPath[0] != 0 && realpath(rootPath, resolved) != nullptr)
        snprintf((*self).rootPath, sizeof((*self).rootPath), "%s", resolved);
    else if (rootPath && rootPath[0] != 0)
        snprintf((*self).rootPath, sizeof((*self).rootPath), "%s", rootPath);
    else if (getcwd(resolved, sizeof(resolved)) != nullptr)
        snprintf((*self).rootPath, sizeof((*self).rootPath), "%s", resolved);
    else
        snprintf((*self).rootPath, sizeof((*self).rootPath), ".");

    string slash = strrchr((*self).rootPath, '/');
    string base = (slash && slash[1] != 0) ? (slash + 1) : (*self).rootPath;
    snprintf((*self).projectName, sizeof((*self).projectName), "%s", base);
    snprintf((*self).smcDir, sizeof((*self).smcDir), "%s/.smc", (*self).rootPath);
    snprintf((*self).bDir, sizeof((*self).bDir), "%s/.smc/.b", (*self).rootPath);
    snprintf((*self).graphPath, sizeof((*self).graphPath), "%s/.smc/.b/graph.json", (*self).rootPath);
    snprintf((*self).compileCmdsPath, sizeof((*self).compileCmdsPath), "%s/.smc/compile_commands.json", (*self).rootPath);

    (*self).files = (WorkspaceFile*) Memory_alloc(0u, Semicolon_arena(),
                                                  SEMICOLON_MAX_FILES * sizeof(WorkspaceFile));
    (*self).targets = (BuildTargetInfo*) Memory_alloc(0u, Semicolon_arena(),
                                                      SEMICOLON_MAX_TARGETS * sizeof(BuildTargetInfo));
    (discard) WorktreeConfig_load(&(*self).worktree, (*self).rootPath);
    (*self).parse = ParseBridge();
    if ((*self).parse)
        (discard) ParseBridge_loadProjectConfig((*self).parse, (*self).rootPath);
    (*self).runner = BuildRunner();

    if (!(*self).files || !(*self).targets || !(*self).parse || !(*self).runner) {
        ProjectSession_destroy(self);
        return nullptr;
    }

    (discard) BuildRunner_discoverB((*self).runner, (*self).rootPath);
    return self;
}

;;DECONSTRUCT
fn ProjectSession_destroy(ProjectSession *self)
{
    if (!self)
        return;

    if ((*self).parse)
        ParseBridge_destroy((*self).parse);

    if ((*self).runner)
        BuildRunner_destroy((*self).runner);

    if ((*self).buffer.data)
        MemoryArena_free(Semicolon_arena(), (*self).buffer.data);

    if ((*self).files)
        MemoryArena_free(Semicolon_arena(), (*self).files);

    if ((*self).targets)
        MemoryArena_free(Semicolon_arena(), (*self).targets);

    MemoryArena_free(Semicolon_arena(), self);
}

/**
 * Fast startup scan: seeds the collapsible root directory node, expands it
 * one level, and reloads any existing .smc/.b/graph.json targets.
 * @param self ProjectSession instance
 * @return true on success
 */
bool ProjectSession_scan(ProjectSession *self)
{
    if (!self)
        return false;

    (*self).fileCount = 1u;
    WorkspaceFile *root = &(*self).files[0];
    memset(root, 0, sizeof(WorkspaceFile));
    snprintf((*root).relPath, sizeof((*root).relPath), "%s", "");
    snprintf((*root).absPath, sizeof((*root).absPath), "%s", (*self).rootPath);
    snprintf((*root).baseName, sizeof((*root).baseName), "%s", (*self).projectName);
    (*root).isDir = true;
    (*root).expanded = false;
    (*root).depth = 0u;
    ProjectSession_iconForFile((*root).baseName, true, false, &(*root).iconGlyph, &(*root).iconColor);

    (discard) ProjectSession_toggleDir(self, 0u);
    (discard) ProjectSession_reloadTargets(self);
    return true;
}

static fn ProjectSession_walkForIndex(ProjectSession *self, string relDir, u32 depth,
                                      WorkspaceFile *flat, u32 *ioCount)
{
    if (!self || depth > 4u || *ioCount >= SEMICOLON_MAX_FILES)
        return;

    utf8 fullDir[SEMICOLON_PATH_CAP];
    if (relDir && relDir[0] != 0)
        snprintf(fullDir, sizeof(fullDir), "%s/%s", (*self).rootPath, relDir);
    else
        snprintf(fullDir, sizeof(fullDir), "%s", (*self).rootPath);

    DIR *dir = opendir(fullDir);
    if (!dir)
        return;

    struct dirent *ent = readdir(dir);
    while (ent != nullptr && *ioCount < SEMICOLON_MAX_FILES) {
        string name = (*ent).d_name;
        utf8 childRel[SEMICOLON_PATH_CAP];
        utf8 childAbs[SEMICOLON_PATH_CAP];
        if (relDir && relDir[0] != 0)
            snprintf(childRel, sizeof(childRel), "%s/%s", relDir, name);
        else
            snprintf(childRel, sizeof(childRel), "%s", name);

        snprintf(childAbs, sizeof(childAbs), "%s/%s", (*self).rootPath, childRel);

        struct stat st;
        if (lstat(childAbs, &st) == 0) {
            bool isDir = S_ISDIR(st.st_mode);
            if (isDir && !ProjectSession_shouldSkipEntry(name, true) &&
                !WorktreeConfig_isExcluded(&(*self).worktree, name, childRel)) {
                ProjectSession_walkForIndex(self, childRel, depth + 1u, flat, ioCount);
            } else if (S_ISREG(st.st_mode)) {
                ParseLangId lang = ParseLangId_fromPath(childRel);
                if (lang != PARSE_LANG_UNKNOWN) {
                    WorkspaceFile *wf = &flat[*ioCount];
                    memset(wf, 0, sizeof(WorkspaceFile));
                    snprintf((*wf).relPath, sizeof((*wf).relPath), "%s", childRel);
                    snprintf((*wf).absPath, sizeof((*wf).absPath), "%s", childAbs);
                    snprintf((*wf).baseName, sizeof((*wf).baseName), "%s", name);
                    (*wf).lang = lang;
                    *ioCount = *ioCount + 1u;
                }
            }
        }
        ent = readdir(dir);
    }
    closedir(dir);
}

/**
 * Full project index + .smc/.b/graph.json emission (called on Build/Run/Sync).
 * @param self ProjectSession instance
 * @return true on success
 */
bool ProjectSession_indexAndSync(ProjectSession *self)
{
    if (!self)
        return false;

    WorkspaceFile *savedFiles = (*self).files;
    u32 savedCount = (*self).fileCount;

    WorkspaceFile *flat = (WorkspaceFile*) Memory_alloc(0u, Semicolon_arena(),
                                                        SEMICOLON_MAX_FILES * sizeof(WorkspaceFile));
    if (!flat)
        return false;

    u32 flatCount = 0u;
    ProjectSession_walkForIndex(self, "", 0u, flat, &flatCount);

    (*self).files = flat;
    (*self).fileCount = flatCount;
    (discard) ParseBridge_indexProject((*self).parse, self);
    (*self).files = savedFiles;
    (*self).fileCount = savedCount;
    MemoryArena_free(Semicolon_arena(), flat);

    bool ok = ProjectSession_syncSmcGraph(self);
    if ((*self).buffer.loaded)
        (discard) ParseBridge_reparseActive((*self).parse, &(*self).buffer);

    return ok;
}

static fn ProjectSession_registerTab(ProjectSession *self, string absPath, string relPath)
{
    for (u32 i = 0u; i < (*self).tabCount; i++) {
        if (string_equals((*self).tabs[i].absPath, absPath)) {
            (*self).activeTabIndex = i;
            return;
        }
    }

    u32 slot = (*self).tabCount;
    if (slot >= SEMICOLON_MAX_TABS)
        slot = SEMICOLON_MAX_TABS - 1u;
    else
        (*self).tabCount = (*self).tabCount + 1u;

    OpenTab *tab = &(*self).tabs[slot];
    memset(tab, 0, sizeof(OpenTab));
    snprintf((*tab).absPath, sizeof((*tab).absPath), "%s", absPath);
    snprintf((*tab).relPath, sizeof((*tab).relPath), "%s", relPath);
    string slash = strrchr(relPath, '/');
    string base = (slash && slash[1] != 0) ? (slash + 1) : relPath;
    snprintf((*tab).baseName, sizeof((*tab).baseName), "%s", base);
    (*tab).media = ProjectSession_mediaKindForPath(relPath);
    ProjectSession_iconForFile(base, false, false, &(*tab).iconGlyph, &(*tab).iconColor);
    (*self).activeTabIndex = slot;
}

bool ProjectSession_openFile(ProjectSession *self, string path)
{
    if (!self || !path || path[0] == 0)
        return false;

    utf8 absPath[SEMICOLON_PATH_CAP];
    if (path[0] == '/')
        snprintf(absPath, sizeof(absPath), "%s", path);
    else
        snprintf(absPath, sizeof(absPath), "%s/%s", (*self).rootPath, path);

    FILE *f = fopen(absPath, "rb");
    if (!f)
        return false;

    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return false;
    }

    i64 sz = ftell(f);
    if (sz < 0 || sz > 4194304) {
        fclose(f);
        return false;
    }

    rewind(f);
    FileBuffer *buf = &(*self).buffer;
    if (!FileBuffer_ensureCap(buf, (bytes) sz + 1u)) {
        fclose(f);
        return false;
    }

    bytes got = fread((*buf).data, 1u, (bytes) sz, f);
    fclose(f);
    (*buf).data[got] = 0u;
    (*buf).length = got;
    (*buf).cursorLine = 0u;
    (*buf).cursorCol = 0u;
    (*buf).scrollTop = 0u;
    (*buf).dirty = false;
    (*buf).loaded = true;

    snprintf((*buf).absPath, sizeof((*buf).absPath), "%s", absPath);
    bytes rootLen = strlen((*self).rootPath);
    if (strncmp(absPath, (*self).rootPath, rootLen) == 0 && absPath[rootLen] == '/')
        snprintf((*buf).relPath, sizeof((*buf).relPath), "%s", absPath + rootLen + 1u);
    else
        snprintf((*buf).relPath, sizeof((*buf).relPath), "%s", path);

    ProjectSession_registerTab(self, (*buf).absPath, (*buf).relPath);
    (discard) ParseBridge_reparseActive((*self).parse, buf);
    ProjectSession_setStatus(self, (*buf).relPath);
    return true;
}

bool ProjectSession_openFileIndex(ProjectSession *self, u32 index)
{
    if (!self || index >= (*self).fileCount)
        return false;

    ProjectSession_setSelectedFile(self, index);
    if ((*self).files[index].isDir)
        return ProjectSession_toggleDir(self, index);

    return ProjectSession_openFile(self, (*self).files[index].absPath);
}

bool ProjectSession_selectTab(ProjectSession *self, u32 tabIndex)
{
    if (!self || tabIndex >= (*self).tabCount)
        return false;

    (*self).activeTabIndex = tabIndex;
    return ProjectSession_openFile(self, (*self).tabs[tabIndex].absPath);
}

bool ProjectSession_closeTab(ProjectSession *self, u32 tabIndex)
{
    if (!self || tabIndex >= (*self).tabCount)
        return false;

    u32 tail = (*self).tabCount - tabIndex - 1u;
    if (tail > 0u) {
        memmove(&(*self).tabs[tabIndex], &(*self).tabs[tabIndex + 1u],
                (bytes) tail * sizeof(OpenTab));
    }
    (*self).tabCount = (*self).tabCount - 1u;

    if ((*self).tabCount == 0u) {
        (*self).buffer.loaded = false;
        (*self).activeTabIndex = 0u;
        return true;
    }

    if ((*self).activeTabIndex >= (*self).tabCount)
        (*self).activeTabIndex = (*self).tabCount - 1u;

    return ProjectSession_openFile(self, (*self).tabs[(*self).activeTabIndex].absPath);
}

bool ProjectSession_saveActive(ProjectSession *self)
{
    if (!self || !(*self).buffer.loaded)
        return false;

    FILE *f = fopen((*self).buffer.absPath, "wb");
    if (!f) {
        ProjectSession_setStatus(self, "save failed");
        return false;
    }

    bool ok = true;
    if ((*self).buffer.length > 0u) {
        bytes wrote = fwrite((*self).buffer.data, 1u, (*self).buffer.length, f);
        ok = (wrote == (*self).buffer.length);
    }
    if (fclose(f) != 0)
        ok = false;

    if (ok) {
        (*self).buffer.dirty = false;
        (discard) ParseBridge_reparseActive((*self).parse, &(*self).buffer);
        ProjectSession_setStatus(self, "saved");
    }
    return ok;
}
