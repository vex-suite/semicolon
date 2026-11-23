#include "vex.h"
#include "tui/v2/filetree.h"
#include "tui/v2/palette.h"
#include "icon/icon_catalog.h"
#include "nio/mem.h"
#include "oop/oop.h"
#include "format/terminal_style.h"
#include "re/primitive/char_sequence.h"

#include <dirent.h>
#include <fnmatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "nio/semicolon_memory.h"

;;FINAL
;;DECONSTRUCT
;;DEFINITION
/** Semicolon v2 project tree and filesystem rail component.
 * Manages directory scanning, selective lazy expansion, .gitignore filtering,
 * icon mapping and Determinant tree view synchronization. */
;;OVERVIEW
/** ========================================================================
 * CLASS: SemicolonRail (suite/projects/semicolon/src/tui/v2/filetree.c)
 * OWNS: file tree nodes, directory entries, gitignore patterns and rail row pool.
 * BORROWS: SemicolonState, Determinant TerminalTreeView and TerminalCanvas.
 * CONVENTIONS: Descriptive cameled identifiers, zero -> operators, Memory_alloc.
 * ======================================================================== */

static bool SemicolonRail_isVisibleDotEntry(const utf8 *entryName, bool isFolder) {
    CharSequence nameSeq = CharSequence_cstr(entryName);
    if (isFolder && CharSequence_equals(nameSeq, CharSequence_cstr(".github")))
        return true;
    if (!isFolder && (CharSequence_equals(nameSeq, CharSequence_cstr(".gitignore"))
                      || CharSequence_equals(nameSeq, CharSequence_cstr(".gitkeep"))))
        return true;
    return false;
}

static u32 SemicolonRail_getFileSortGroup(const utf8 *fileName) {
    const utf8 *extensionPointer = strrchr(fileName, '.');
    if (extensionPointer != nullptr && strcasecmp(extensionPointer, ".c") == 0)
        return 0u;
    if (extensionPointer != nullptr && strcasecmp(extensionPointer, ".h") == 0)
        return 1u;
    return 2u;
}

static i32 SemicolonRail_compareDirEntries(const_any leftPointer, const_any rightPointer) {
    SemicolonDirEntry firstEntry = *(const SemicolonDirEntry*) leftPointer;
    SemicolonDirEntry secondEntry = *(const SemicolonDirEntry*) rightPointer;
    if (firstEntry.isFolder != secondEntry.isFolder)
        return firstEntry.isFolder ? -1 : 1;
    if (!firstEntry.isFolder) {
        u32 firstGroup = SemicolonRail_getFileSortGroup(firstEntry.entryName);
        u32 secondGroup = SemicolonRail_getFileSortGroup(secondEntry.entryName);
        if (firstGroup != secondGroup)
            return firstGroup < secondGroup ? -1 : 1;
    }
    i32 foldedResult = strcasecmp(firstEntry.entryName, secondEntry.entryName);
    return foldedResult != 0 ? foldedResult
        : CharSequence_compare(CharSequence_cstr(firstEntry.entryName),
                               CharSequence_cstr(secondEntry.entryName));
}

const utf8 *SemicolonRail_getFileIcon(const utf8 *fileName, bool isNerdIcons) {
    if (!isNerdIcons)
        return "-";
    for (bytes namedIndex = 0u; namedIndex < SEMICOLON_NAMED_ICON_COUNT; ++namedIndex) {
        if (strcasecmp(fileName, SEMICOLON_NAMED_ICONS[namedIndex].name) == 0)
            return SemicolonUtil_iconUtf8(SEMICOLON_NAMED_ICONS[namedIndex].glyph);
    }
    const utf8 *extensionPointer = strrchr(fileName, '.');
    if (extensionPointer == nullptr)
        return "\uf15c";
    const utf8 *suffixPointer = extensionPointer[0] == '.' ? extensionPointer + 1u : extensionPointer;
    for (bytes catalogIndex = 0u; catalogIndex < SEMICOLON_ICON_CATALOG_COUNT; ++catalogIndex) {
        const utf8 *cursorPointer = SEMICOLON_ICON_CATALOG[catalogIndex].extensions;
        while (*cursorPointer != '\0') {
            while (*cursorPointer == ' ')
                ++cursorPointer;
            bytes spaceIdx = CharSequence_findChar(CharSequence_cstr(cursorPointer), ' ');
            const utf8 *spacePointer = spaceIdx == SIZE_MAX ? nullptr : cursorPointer + spaceIdx;
            bytes tokenLength = spacePointer == nullptr ? strlen(cursorPointer)
                                                         : (bytes) (spacePointer - cursorPointer);
            if (strlen(suffixPointer) == tokenLength && strncasecmp(cursorPointer, suffixPointer, tokenLength) == 0)
                return SemicolonUtil_iconUtf8(SEMICOLON_ICON_CATALOG[catalogIndex].glyph);
            cursorPointer = spacePointer == nullptr ? cursorPointer + tokenLength : spacePointer;
        }
    }
    return "\uf15c";
}

u32 SemicolonRail_getIconColor(u32 glyphCodepoint) {
    if (glyphCodepoint == 0xf07bu || glyphCodepoint == 0xf07cu)
        return SEMICOLON_V2_FOLDER;
    for (bytes namedIndex = 0u; namedIndex < SEMICOLON_NAMED_ICON_COUNT; ++namedIndex) {
        if (SEMICOLON_NAMED_ICONS[namedIndex].glyph == glyphCodepoint)
            return (SEMICOLON_NAMED_ICONS[namedIndex].color << 8u) | 0xFFu;
    }
    for (bytes uiIndex = 0u; uiIndex < SEMICOLON_UI_ICON_COUNT; ++uiIndex) {
        if (SEMICOLON_UI_ICONS[uiIndex].glyph == glyphCodepoint)
            return (SEMICOLON_UI_ICONS[uiIndex].color << 8u) | 0xFFu;
    }
    for (bytes catalogIndex = 0u; catalogIndex < SEMICOLON_ICON_CATALOG_COUNT; ++catalogIndex) {
        if (SEMICOLON_ICON_CATALOG[catalogIndex].glyph == glyphCodepoint)
            return (SEMICOLON_ICON_CATALOG[catalogIndex].color << 8u) | 0xFFu;
    }
    switch (glyphCodepoint) {
        case 0xf07bu: case 0xf07cu: return SEMICOLON_V2_FOLDER;
        case 0xe738u: return 0xF08A32FFu;
        case 0xe74eu: return 0xF0D746FFu;
        case 0xe648u: return 0x75C84DFFu;
        case 0xe73cu: return 0x28C5B0FFu;
        case 0xe628u: case 0xe7bau: return 0x3399FFFFu;
        case 0xe68au: return 0x769BCEFFu;
        case 0xe61eu: case 0xf1dcu: return 0xA88AF2FFu;
        case 0xe61du: return 0xC678DDFFu;
        case 0xe69eu: return 0xAB78E3FFu;
        case 0xe60bu: return 0xC792EAFFu;
        case 0xe73eu: return 0x5CA9FFFFu;
        case 0xe627u: return 0x56B6C2FFu;
        case 0xe7a8u: return 0xDEA584FFu;
        case 0xe755u: case 0xe736u: return 0xE99545FFu;
        case 0xe749u: return 0xB18BDDFFu;
        case 0xf489u: return 0x79B86AFFu;
        case 0xe615u: return 0x9993B5FFu;
        case 0xf425u: return 0xC58A52FFu;
        default: return 0xA0A0AAFFu;
    }
}

static fn SemicolonRail_clearGitignore(SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return;
    SemicolonIgnorePattern *patterns = SemicolonState_ignorePatternsMut(semicolonState);
    bytes count = SemicolonState_ignorePatternCount(semicolonState);
    for (bytes patternIndex = 0u; patternIndex < count; ++patternIndex) {
        if (patterns[patternIndex].patternText != nullptr)
            Memory_free(patterns[patternIndex].patternText);
    }
    SemicolonState_setIgnorePatternCount(semicolonState, 0u);
}

static bool SemicolonRail_addGitignorePattern(SemicolonState *semicolonState, const utf8 *lineText) {
    while (*lineText == ' ' || *lineText == '\t')
        ++lineText;
    bytes lineLength = strlen(lineText);
    while (lineLength != 0u && (lineText[lineLength - 1u] == ' ' || lineText[lineLength - 1u] == '\t'))
        --lineLength;
    if (lineLength == 0u || lineText[0] == '#')
        return true;
    bool isNegated = lineText[0] == '!';
    if (isNegated) {
        ++lineText;
        --lineLength;
    }
    if (lineLength == 0u)
        return true;
    bool isDirectoryOnly = lineText[lineLength - 1u] == '/';
    if (isDirectoryOnly)
        --lineLength;
    bytes startIndex = lineText[0] == '/' ? 1u : 0u;
    bool isAnchored = startIndex != 0u;
    bool hasSlash = memchr(lineText + startIndex, '/', lineLength - startIndex) != nullptr;
    if (lineLength <= startIndex)
        return true;

    bytes count = SemicolonState_ignorePatternCount(semicolonState);
    bytes capacity = SemicolonState_ignorePatternCapacity(semicolonState);
    SemicolonIgnorePattern *patterns = SemicolonState_ignorePatternsMut(semicolonState);
    if (count == capacity) {
        bytes nextCapacity = capacity == 0u ? 32u : capacity * 2u;
        SemicolonIgnorePattern *grownArray = (SemicolonIgnorePattern*) MemoryArena_alloc(
            Semicolon_arena(), TYPE_BYTE_ARRAY, nextCapacity * sizeof(SemicolonIgnorePattern));
        if (grownArray == nullptr)
            return false;
        if (count > 0u) {
            memcpy(grownArray, patterns, count * sizeof(SemicolonIgnorePattern));
            Memory_free(patterns);
        }
        SemicolonState_setIgnorePatterns(semicolonState, grownArray);
        SemicolonState_setIgnorePatternCapacity(semicolonState, nextCapacity);
        patterns = grownArray;
    }

    utf8 *allocatedPattern = (utf8*) MemoryArena_alloc(Semicolon_arena(), TYPE_BYTE_ARRAY, lineLength - startIndex + 1u);
    if (allocatedPattern == nullptr)
        return false;
    memcpy(allocatedPattern, lineText + startIndex, lineLength - startIndex);
    allocatedPattern[lineLength - startIndex] = '\0';

    patterns[count] = (SemicolonIgnorePattern) {
        .patternText = allocatedPattern,
        .isNegated = isNegated,
        .isDirectoryOnly = isDirectoryOnly,
        .isAnchored = isAnchored,
        .hasSlash = hasSlash
    };
    SemicolonState_setIgnorePatternCount(semicolonState, count + 1u);
    return true;
}

;;GETTER
static timestamp Timespec_tvSec(const struct timespec *mtime) {
    return (*mtime).tv_sec;
}

;;SETTER
static fn Timespec_setTvSec(struct timespec *mtime, timestamp sec) {
    (*mtime).tv_sec = sec;
}

;;GETTER
static const struct timespec *SemicolonState_ignoreFileModifiedTime(const SemicolonState *semicolonState) {
    return &(*semicolonState).ignoreFileModifiedTime;
}

;;GETTER
static struct timespec *SemicolonState_ignoreFileModifiedTimeMut(SemicolonState *semicolonState) {
    return &(*semicolonState).ignoreFileModifiedTime;
}

fn SemicolonRail_reloadGitignore(SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return;
    const utf8 *rootDir = SemicolonState_getRailRootDirectory(semicolonState);
    if (rootDir[0] == '\0')
        return;
    utf8 gitignorePath[SEMICOLON_V2_MAX_PATH];
    (discard) snprintf(gitignorePath, sizeof gitignorePath, "%s/.gitignore", rootDir);

    struct stat fileStat;
    bool fileExists = stat(gitignorePath, &fileStat) == 0 && S_ISREG(fileStat.st_mode);
    if (fileExists && SemicolonState_isIgnoreStatValid(semicolonState)
        && fileStat.st_mtime == Timespec_tvSec(SemicolonState_ignoreFileModifiedTime(semicolonState)))
        return;

    SemicolonRail_clearGitignore(semicolonState);
    SemicolonState_setIgnoreStatValid(semicolonState, fileExists);
    if (!fileExists)
        return;

    Timespec_setTvSec(SemicolonState_ignoreFileModifiedTimeMut(semicolonState), fileStat.st_mtime);
    FILE *filePointer = fopen(gitignorePath, "rb");
    if (filePointer == nullptr)
        return;

    utf8 lineBuffer[1024];
    while (fgets(lineBuffer, sizeof lineBuffer, filePointer) != nullptr) {
        bytes lineLength = strlen(lineBuffer);
        while (lineLength != 0u && (lineBuffer[lineLength - 1u] == '\n' || lineBuffer[lineLength - 1u] == '\r'))
            lineBuffer[--lineLength] = '\0';
        if (!SemicolonRail_addGitignorePattern(semicolonState, lineBuffer))
            break;
    }
    (discard) fclose(filePointer);
}

static bool SemicolonRail_patternMatches(const SemicolonIgnorePattern *patternPointer, const utf8 *relativePath) {
    SemicolonIgnorePattern pat = *patternPointer;
    if (pat.isDirectoryOnly) {
        const utf8 *slashPointer = relativePath;
        for (;;) {
            bytes slashIdx = CharSequence_findChar(CharSequence_cstr(slashPointer), '/');
            if (slashIdx == SIZE_MAX)
                break;
            slashPointer += slashIdx;
            bytes prefixLength = (bytes) (slashPointer - relativePath);
            utf8 prefixBuffer[1024];
            if (prefixLength < sizeof prefixBuffer) {
                memcpy(prefixBuffer, relativePath, prefixLength);
                prefixBuffer[prefixLength] = '\0';
                if (fnmatch(pat.patternText, prefixBuffer, FNM_PATHNAME) == 0)
                    return true;
            }
            ++slashPointer;
        }
    }
    if (pat.isAnchored || pat.hasSlash)
        return fnmatch(pat.patternText, relativePath, FNM_PATHNAME) == 0;
    const utf8 *cursorPointer = relativePath;
    while (*cursorPointer != '\0') {
        bytes slashIdx = CharSequence_findChar(CharSequence_cstr(cursorPointer), '/');
        const utf8 *slashPointer = slashIdx == SIZE_MAX ? nullptr : cursorPointer + slashIdx;
        bytes tokenLength = slashPointer == nullptr ? strlen(cursorPointer)
                                                    : (bytes) (slashPointer - cursorPointer);
        utf8 componentBuffer[256];
        if (tokenLength < sizeof componentBuffer) {
            memcpy(componentBuffer, cursorPointer, tokenLength);
            componentBuffer[tokenLength] = '\0';
            if (fnmatch(pat.patternText, componentBuffer, FNM_PATHNAME) == 0)
                return true;
        }
        if (slashPointer == nullptr)
            break;
        cursorPointer = slashPointer + 1u;
    }
    return fnmatch(pat.patternText, relativePath, FNM_PATHNAME) == 0;
}

static bool SemicolonRail_isEntryIgnored(SemicolonState *semicolonState, const SemicolonRailEntry *entryPointer) {
    if (semicolonState == nullptr || entryPointer == nullptr)
        return false;
    SemicolonRailEntry entry = *entryPointer;
    const utf8 *rootDir = SemicolonState_getRailRootDirectory(semicolonState);
    bytes rootLength = strlen(rootDir);
    if (!CharSequence_startsWith(CharSequence_cstr(entry.entryPath), CharSequence_cstr(rootDir))
        || entry.entryPath[rootLength] != '/')
        return false;
    const utf8 *relativePath = entry.entryPath + rootLength + 1u;
    bool isIgnored = false;
    SemicolonIgnorePattern *patterns = SemicolonState_ignorePatternsMut(semicolonState);
    bytes count = SemicolonState_ignorePatternCount(semicolonState);
    for (bytes patternIndex = 0u; patternIndex < count; ++patternIndex) {
        SemicolonIgnorePattern pattern = patterns[patternIndex];
        if (!SemicolonRail_patternMatches(&pattern, relativePath))
            continue;
        if (pattern.isDirectoryOnly && !entry.isFolder
            && CharSequence_findChar(CharSequence_cstr(relativePath), '/') == SIZE_MAX)
            continue;
        isIgnored = !pattern.isNegated;
    }
    return isIgnored;
}

static SemicolonRailEntry *SemicolonRail_entryForId(SemicolonState *semicolonState, TerminalTreeNodeId nodeId) {
    if (semicolonState == nullptr || nodeId == TERMINAL_TREE_NO_NODE
        || (bytes) nodeId > SemicolonState_railEntryCount(semicolonState))
        return nullptr;
    return &SemicolonState_railEntriesMut(semicolonState)[(bytes) nodeId - 1u];
}

static bool SemicolonRail_reserveEntry(SemicolonState *semicolonState) {
    bytes count = SemicolonState_railEntryCount(semicolonState);
    bytes capacity = SemicolonState_railEntryCapacity(semicolonState);
    if (count < capacity)
        return true;
    bytes nextCapacity = capacity == 0u ? 64u : capacity * 2u;
    SemicolonRailEntry *grownArray = (SemicolonRailEntry*) MemoryArena_alloc(
        Semicolon_arena(), TYPE_BYTE_ARRAY, nextCapacity * sizeof(SemicolonRailEntry));
    if (grownArray == nullptr)
        return false;
    SemicolonRailEntry *oldEntries = SemicolonState_railEntriesMut(semicolonState);
    if (count > 0u) {
        memcpy(grownArray, oldEntries, count * sizeof(SemicolonRailEntry));
        Memory_free(oldEntries);
    }
    SemicolonState_setRailEntries(semicolonState, grownArray);
    SemicolonState_setRailEntryCapacity(semicolonState, nextCapacity);
    return true;
}

static TerminalTreeNodeId SemicolonRail_addNode(SemicolonState *semicolonState, TerminalTreeNodeId parentNodeId,
                                                const utf8 *entryName, const utf8 *entryPath, bool isFolder) {
    TerminalTreeView *treeView = SemicolonState_getTreeView(semicolonState);
    if (semicolonState == nullptr || treeView == nullptr || !SemicolonRail_reserveEntry(semicolonState))
        return TERMINAL_TREE_NO_NODE;
    TerminalTreeNodeId nodeId = TerminalTreeView_addChild(treeView, parentNodeId, "", isFolder);
    if (nodeId == TERMINAL_TREE_NO_NODE)
        return TERMINAL_TREE_NO_NODE;

    bytes count = SemicolonState_railEntryCount(semicolonState);
    SemicolonRailEntry *entry = &SemicolonState_railEntriesMut(semicolonState)[count];
    (discard) snprintf(SemicolonRailEntry_labelMut(entry), 256u, "%s", entryName);
    (discard) snprintf(SemicolonRailEntry_pathMut(entry), SEMICOLON_V2_MAX_PATH, "%s", entryPath);
    SemicolonRailEntry_setParentNodeId(entry, parentNodeId);
    SemicolonRailEntry_setIsFolder(entry, isFolder);
    SemicolonRailEntry_setIsLoaded(entry, false);
    SemicolonState_setRailEntryCount(semicolonState, count + 1u);

    (discard) TerminalTreeView_setLabel(treeView, nodeId, SemicolonRailEntry_labelMut(entry));
    return nodeId;
}

bool SemicolonRail_readChildren(SemicolonState *semicolonState, TerminalTreeNodeId parentNodeId) {
    SemicolonRailEntry *parentEntry = SemicolonRail_entryForId(semicolonState, parentNodeId);
    if (parentEntry == nullptr || SemicolonRailEntry_isLoaded(parentEntry))
        return true;
    SemicolonRailEntry_setIsLoaded(parentEntry, true);

    const utf8 *parentPath = SemicolonRailEntry_pathMut(parentEntry);
    DIR *dirHandle = opendir(parentPath);
    if (dirHandle == nullptr)
        return false;

    SemicolonDirEntry foundEntries[512];
    bytes foundCount = 0u;
    struct dirent *dirItem = nullptr;
    while ((dirItem = readdir(dirHandle)) != nullptr && foundCount < 512u) {
        struct dirent dirEntry = *dirItem;
        CharSequence entryNameSeq = CharSequence_cstr(dirEntry.d_name);
        if (CharSequence_equals(entryNameSeq, CharSequence_cstr("."))
            || CharSequence_equals(entryNameSeq, CharSequence_cstr("..")))
            continue;
        utf8 childPath[SEMICOLON_V2_MAX_PATH];
        (discard) snprintf(childPath, sizeof childPath, "%s/%s", parentPath, dirEntry.d_name);
        struct stat fileInfo;
        if (stat(childPath, &fileInfo) != 0)
            continue;
        bool isFolder = S_ISDIR(fileInfo.st_mode);
        if (dirEntry.d_name[0] == '.' && !SemicolonRail_isVisibleDotEntry(dirEntry.d_name, isFolder))
            continue;
        if (!isFolder && !S_ISREG(fileInfo.st_mode))
            continue;

        (discard) snprintf(foundEntries[foundCount].entryName, sizeof foundEntries[foundCount].entryName,
                        "%s", dirEntry.d_name);
        foundEntries[foundCount].isFolder = isFolder;
        foundCount++;
    }
    (discard) closedir(dirHandle);

    if (foundCount > 1u)
        qsort(foundEntries, foundCount, sizeof(SemicolonDirEntry), SemicolonRail_compareDirEntries);

    utf8 currentParentPath[SEMICOLON_V2_MAX_PATH];
    (discard) snprintf(currentParentPath, sizeof currentParentPath, "%s", parentPath);

    for (bytes entryIndex = 0u; entryIndex < foundCount; ++entryIndex) {
        utf8 childPath[SEMICOLON_V2_MAX_PATH];
        (discard) snprintf(childPath, sizeof childPath, "%s/%s", currentParentPath, foundEntries[entryIndex].entryName);
        (discard) SemicolonRail_addNode(semicolonState, parentNodeId, foundEntries[entryIndex].entryName,
                                     childPath, foundEntries[entryIndex].isFolder);
    }
    return true;
}

static TerminalTreeNodeId SemicolonRail_findChild(SemicolonState *semicolonState, TerminalTreeNodeId parentNodeId,
                                                  const utf8 *childName) {
    SemicolonRailEntry *entries = SemicolonState_railEntriesMut(semicolonState);
    bytes count = SemicolonState_railEntryCount(semicolonState);
    for (bytes entryIndex = 0u; entryIndex < count; ++entryIndex) {
        if (entries[entryIndex].parentNodeId == parentNodeId
            && CharSequence_equals(CharSequence_cstr(entries[entryIndex].entryLabel), CharSequence_cstr(childName)))
            return (TerminalTreeNodeId) (entryIndex + 1u);
    }
    return TERMINAL_TREE_NO_NODE;
}

bool SemicolonRail_scanDirectory(SemicolonState *semicolonState, const utf8 *rootDirectory) {
    if (semicolonState == nullptr || rootDirectory == nullptr || *rootDirectory == '\0')
        return false;
    (discard) snprintf(SemicolonState_railRootDirMut(semicolonState), SEMICOLON_V2_MAX_PATH, "%s", rootDirectory);

    TerminalTreeView *oldTree = SemicolonState_getTreeView(semicolonState);
    if (oldTree != nullptr)
        TerminalTreeView_free(oldTree);

    TerminalTreeView *newTree = TerminalTreeView();
    SemicolonState_setTreeView(semicolonState, newTree);
    if (newTree == nullptr)
        return false;

    const utf8 *slashPointer = strrchr(rootDirectory, '/');
    const utf8 *baseName = slashPointer == nullptr ? rootDirectory : slashPointer + 1u;
    if (*baseName == '\0')
        baseName = "/";

    TerminalTreeNodeId rootNodeId = SemicolonRail_addNode(
        semicolonState, TERMINAL_TREE_NO_NODE, baseName, rootDirectory, true);
    SemicolonState_setRailRootNodeId(semicolonState, rootNodeId);
    if (rootNodeId == TERMINAL_TREE_NO_NODE)
        return false;

    (discard) SemicolonRail_readChildren(semicolonState, rootNodeId);
    (discard) TerminalTreeView_setExpanded(newTree, rootNodeId, true);
    return true;
}

bool SemicolonRail_revealPath(SemicolonState *semicolonState, const utf8 *filePath) {
    if (semicolonState == nullptr || filePath == nullptr)
        return false;
    TerminalTreeView *treeView = SemicolonState_getTreeView(semicolonState);
    TerminalTreeNodeId rootNodeId = SemicolonState_railRootNodeId(semicolonState);
    if (treeView == nullptr || rootNodeId == TERMINAL_TREE_NO_NODE)
        return false;
    const utf8 *rootDir = SemicolonState_getRailRootDirectory(semicolonState);
    bytes rootLength = strlen(rootDir);
    if (rootLength == 0u
        || !CharSequence_startsWith(CharSequence_cstr(filePath), CharSequence_cstr(rootDir))
        || filePath[rootLength] != '/')
        return false;

    TerminalTreeNodeId currentNodeId = rootNodeId;
    const utf8 *cursorPointer = filePath + rootLength + 1u;
    while (*cursorPointer != '\0') {
        utf8 componentBuffer[256];
        bytes tokenLength = 0u;
        while (cursorPointer[tokenLength] != '\0' && cursorPointer[tokenLength] != '/'
               && tokenLength + 1u < sizeof componentBuffer)
            ++tokenLength;
        memcpy(componentBuffer, cursorPointer, tokenLength);
        componentBuffer[tokenLength] = '\0';
        cursorPointer += tokenLength;
        if (*cursorPointer == '/')
            ++cursorPointer;

        (discard) SemicolonRail_readChildren(semicolonState, currentNodeId);
        TerminalTreeNodeId childNodeId = SemicolonRail_findChild(semicolonState, currentNodeId, componentBuffer);
        if (childNodeId == TERMINAL_TREE_NO_NODE)
            return false;
        currentNodeId = childNodeId;
        if (*cursorPointer != '\0')
            (discard) TerminalTreeView_setExpanded(treeView, currentNodeId, true);
    }
    (discard) TerminalTreeView_setSelected(treeView, currentNodeId);
    return true;
}

bytes SemicolonRail_visibleRows(bytes terminalHeight) {
    return terminalHeight > 2u ? terminalHeight - 2u : 0u;
}

static bytes SemicolonRail_calculateIndent(TerminalTreeRow treeRow) {
    bytes deepestLevel = 6u;
    bytes depthLevel = treeRow.depth + 1u;
    return (depthLevel > deepestLevel ? deepestLevel : depthLevel) * 2u;
}

fn SemicolonRail_syncVisibleRows(SemicolonState *semicolonState, bytes visibleRowCount) {
    if (semicolonState == nullptr)
        return;
    TerminalTreeView *treeView = SemicolonState_getTreeView(semicolonState);
    if (treeView == nullptr)
        return;
    SemicolonRail_reloadGitignore(semicolonState);

    (discard) TerminalTreeView_setViewportRows(treeView, visibleRowCount + 1u);
    bytes firstRowIndex = TerminalTreeView_scrollRow(treeView);
    bytes totalVisibleCount = TerminalTreeView_visibleCount(treeView);
    bytes railRowCount = SemicolonState_railRowCount(semicolonState);
    bool isNerdIcons = SemicolonState_rawIsNerdIcons(semicolonState);
    bytes railPanelWidth = SemicolonState_rawRailWidth(semicolonState);

    for (bytes rowIndex = 0u; rowIndex < railRowCount; ++rowIndex) {
        TerminalText *rowTextView = SemicolonState_railRowTextAt(semicolonState, rowIndex);
        if (rowTextView == nullptr)
            continue;
        if (firstRowIndex + rowIndex + 1u >= totalVisibleCount) {
            (discard) TerminalText_setText(rowTextView, "", 0u);
            (discard) TerminalText_setBackgroundColor(rowTextView, TERMINAL_COLOR_DEFAULT);
            continue;
        }

        TerminalTreeRow record = TerminalTreeView_rowAt(treeView, firstRowIndex + rowIndex + 1u);
        bytes indentSpaces = SemicolonRail_calculateIndent(record);
        utf8 formattedBuffer[512];
        bytes writtenBytes = 0u;
        for (bytes spaceIndex = 0u; spaceIndex < indentSpaces && writtenBytes + 2u < sizeof formattedBuffer; ++spaceIndex)
            formattedBuffer[writtenBytes++] = ' ';
        formattedBuffer[writtenBytes] = '\0';

        if (record.folder) {
            (discard) snprintf(formattedBuffer + writtenBytes, sizeof formattedBuffer - writtenBytes,
                            "%s %s %s", record.expanded ? "⌄" : "›",
                            isNerdIcons ? (record.expanded ? "\uf07c" : "\uf07b") : "[]",
                            record.label);
        } else {
            (discard) snprintf(formattedBuffer + writtenBytes, sizeof formattedBuffer - writtenBytes,
                            "  %s %s", SemicolonRail_getFileIcon(record.label, isNerdIcons),
                            record.label);
        }

        bytes availableCells = railPanelWidth > 2u ? railPanelWidth - 2u : 0u;
        bytes rowLength = strlen(formattedBuffer);
        if (SemicolonUtil_cellsOf(formattedBuffer, rowLength) > availableCells) {
            bytes keepCells = availableCells > 1u ? availableCells - 1u : 0u;
            rowLength = SemicolonUtil_bytesForCells(formattedBuffer, rowLength, keepCells);
            if (rowLength + 3u < sizeof formattedBuffer) {
                memcpy(formattedBuffer + rowLength, "…", 3u);
                rowLength += 3u;
                formattedBuffer[rowLength] = '\0';
            }
        }

        bytes currentCells = SemicolonUtil_cellsOf(formattedBuffer, rowLength);
        while (currentCells < railPanelWidth && rowLength + 1u < sizeof formattedBuffer) {
            formattedBuffer[rowLength++] = ' ';
            ++currentCells;
        }
        formattedBuffer[rowLength] = '\0';

        utf8 *rowBuf = SemicolonState_railRowBufferAt(semicolonState, rowIndex);
        memcpy(rowBuf, formattedBuffer, rowLength + 1u);
        (discard) TerminalText_setText(rowTextView, rowBuf, rowLength);
        (discard) TerminalText_setForegroundColor(rowTextView, SEMICOLON_V2_TEXT);
        (discard) TerminalText_setBackgroundColor(rowTextView, record.selected ? SEMICOLON_V2_SELECTION
                                                                            : TERMINAL_COLOR_DEFAULT);
    }
}

fn SemicolonRail_paintColors(SemicolonState *semicolonState, TerminalCanvas *terminalCanvas) {
    if (semicolonState == nullptr || terminalCanvas == nullptr)
        return;
    TerminalTreeView *treeView = SemicolonState_getTreeView(semicolonState);
    if (treeView == nullptr)
        return;
    bytes canvasWidth = TerminalCanvas_getWidth(terminalCanvas);
    bytes canvasHeight = TerminalCanvas_getHeight(terminalCanvas);
    bytes railPanelWidth = SemicolonState_rawRailWidth(semicolonState);
    bytes railEndColumn = railPanelWidth < canvasWidth ? railPanelWidth : canvasWidth;
    bool isRailVisible = SemicolonState_rawRailVisible(semicolonState);
    bool isNerdIcons = SemicolonState_rawIsNerdIcons(semicolonState);
    u32 *fgPlane = TerminalCanvas_fgMut(terminalCanvas);

    if (isRailVisible && railEndColumn > 0u && TerminalTreeView_visibleCount(treeView) > 0u) {
        TerminalTreeRow rootRecord = TerminalTreeView_rowAt(treeView, 0u);
        utf8 rootTitle[256];
        utf8 rootClipped[256];
        (discard) snprintf(rootTitle, sizeof rootTitle, " %s %s %s",
                        rootRecord.expanded ? "⌄" : "›",
                        isNerdIcons ? (rootRecord.expanded ? "\uf07c" : "\uf07b") : "[]",
                        rootRecord.label);
        SemicolonUtil_copyCellsEllipsis(rootTitle, railEndColumn / 2u, rootClipped, sizeof rootClipped);
        bytes titleCells = SemicolonUtil_cellsOf(rootClipped, strlen(rootClipped));
        TerminalCanvas_text(terminalCanvas, 0u, 0u, rootClipped, strlen(rootClipped),
                            TerminalPen_3(TERMINAL_STYLE_NONE, SEMICOLON_V2_TEXT, TERMINAL_COLOR_DEFAULT));

        if (isNerdIcons && railEndColumn > 3u && fgPlane != nullptr) {
            u32 glyphCodepoint = TerminalCanvas_glyphAt(terminalCanvas, 3u, 0u);
            fgPlane[3u] = SemicolonRail_getIconColor(glyphCodepoint);
        }

        const utf8 *locationPath = SemicolonState_getRailLocationPath(semicolonState);
        if (locationPath[0] != '\0' && railEndColumn > titleCells + 1u) {
            utf8 locationClipped[SEMICOLON_V2_MAX_PATH];
            SemicolonUtil_copyCellsEllipsis(locationPath, railEndColumn - titleCells - 1u,
                                           locationClipped, sizeof locationClipped);
            TerminalCanvas_text(terminalCanvas, titleCells + 1u, 0u, locationClipped, strlen(locationClipped),
                                TerminalPen_3(TERMINAL_STYLE_NONE, TERMINAL_RGB(0x88, 0x88, 0x88),
                                              TERMINAL_COLOR_DEFAULT));
        }
    }

    bytes firstRowIndex = TerminalTreeView_scrollRow(treeView);
    bytes totalVisibleCount = TerminalTreeView_visibleCount(treeView);
    bytes railRowCount = SemicolonState_railRowCount(semicolonState);

    for (bytes rowIndex = 0u; rowIndex < railRowCount && rowIndex + 2u < canvasHeight
                               && firstRowIndex + rowIndex + 1u < totalVisibleCount; ++rowIndex) {
        TerminalTreeRow record = TerminalTreeView_rowAt(treeView, firstRowIndex + rowIndex + 1u);
        bytes iconXCoordinate = SemicolonRail_calculateIndent(record) + 2u;
        bytes yCoordinate = rowIndex + 1u;
        SemicolonRailEntry *entry = SemicolonRail_entryForId(semicolonState, record.id);

        if (isNerdIcons && iconXCoordinate < railEndColumn && fgPlane != nullptr) {
            u32 glyphCodepoint = TerminalCanvas_glyphAt(terminalCanvas, iconXCoordinate, yCoordinate);
            fgPlane[yCoordinate * canvasWidth + iconXCoordinate] =
                SemicolonRail_getIconColor(glyphCodepoint);
        }

        if (SemicolonRail_isEntryIgnored(semicolonState, entry) && fgPlane != nullptr) {
            bytes nameXCoordinate = iconXCoordinate + 2u;
            for (bytes xIndex = nameXCoordinate; xIndex < railEndColumn; ++xIndex)
                fgPlane[yCoordinate * canvasWidth + xIndex] = SEMICOLON_V2_IGNORED;
        }
    }

    if (isNerdIcons && fgPlane != nullptr) {
        for (bytes xCoordinate = railPanelWidth; xCoordinate < canvasWidth; ++xCoordinate) {
            u32 glyphCodepoint = TerminalCanvas_glyphAt(terminalCanvas, xCoordinate, 0u);
            if (glyphCodepoint >= 0xE000u && glyphCodepoint <= 0xF8FFu)
                fgPlane[xCoordinate] = SemicolonRail_getIconColor(glyphCodepoint);
        }
    }
}

fn SemicolonRail_handlePointerClick(SemicolonState *semicolonState, bytes rowCoordinate) {
    if (semicolonState == nullptr)
        return;
    TerminalTreeView *treeView = SemicolonState_getTreeView(semicolonState);
    if (treeView == nullptr)
        return;

    TerminalTreeNodeId clickedNodeId = (rowCoordinate == 0u)
        ? SemicolonState_railRootNodeId(semicolonState)
        : TerminalTreeView_nodeAtOffset(treeView, rowCoordinate);
    if (clickedNodeId == TERMINAL_TREE_NO_NODE)
        return;

    if (TerminalTreeView_isFolder(treeView, clickedNodeId)) {
        bool isNowExpanded = !TerminalTreeView_isExpanded(treeView, clickedNodeId);
        if (isNowExpanded)
            (discard) SemicolonRail_readChildren(semicolonState, clickedNodeId);
        (discard) TerminalTreeView_setExpanded(treeView, clickedNodeId, isNowExpanded);
    } else {
        (discard) TerminalTreeView_setSelected(treeView, clickedNodeId);
        SemicolonRailEntry *entry = SemicolonRail_entryForId(semicolonState, clickedNodeId);
        if (entry != nullptr) {
            (discard) SemicolonState_openFile(semicolonState, SemicolonRailEntry_pathMut(entry));
        }
    }
}

TerminalPanel *createRailPanel(SemicolonState *semicolonState) {
    TerminalPanel *railPanel = TerminalPanel();
    if (railPanel == nullptr)
        return nullptr;
    if (!TerminalPanel_setLayout(railPanel, TERMINAL_PANEL_FLEX)) {
        TerminalPanel_free(railPanel);
        return nullptr;
    }

    for (bytes rowIndex = 0u; rowIndex < SEMICOLON_V2_MAX_ROWS; ++rowIndex) {
        TerminalText *rowTextView = TerminalText("");
        if (rowTextView == nullptr || !TerminalPanel_addText(
                railPanel, rowTextView, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_TOP, 1u)).generation) {
            if (rowTextView != nullptr)
                TerminalText_free(rowTextView);
            TerminalPanel_free(railPanel);
            return nullptr;
        }
        (discard) TerminalText_setForegroundColor(rowTextView, SEMICOLON_V2_TEXT);
        SemicolonState_setRailRowTextAt(semicolonState, rowIndex, rowTextView);
    }
    SemicolonState_setRailRowCount(semicolonState, SEMICOLON_V2_MAX_ROWS);
    SemicolonState_setRailPanel(semicolonState, railPanel);
    return railPanel;
}
