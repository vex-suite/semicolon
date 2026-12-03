#include "vex.h"
#include "workspace/search_everywhere.h"
#include "nio/semicolon_memory.h"
#include "vexspoke/regex/regex.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: SearchEverywhere
 * ============================================================================
 * Unified JetBrains-style Search Everywhere engine and floating TUI palette
 * for Semicolon. Combines a flat recursive arena-backed workspace file index
 * with fuzzy subsequence scoring, ParseProjectIndex symbol search, substring
 * and vexspoke Regex text grep, and built-in IDE action dispatch.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * CLASS: SearchEverywhere (workspace/search_everywhere.c)
 * ============================================================================
 * --CONSTRUCTORS-------------------------
 * public   SearchEverywhere_0          allocates SearchEverywhere state
 *
 * --FUNCTIONS----------------------------
 * public   SearchEverywhere_destroy    releases flat file table and self
 * public   SearchEverywhere_open       opens palette, lazily indexes files
 * public   SearchEverywhere_close      closes palette overlay
 * public   SearchEverywhere_setScope   switches scope tab and re-queries
 * public   SearchEverywhere_cycleScope cycles All->Files->Symbols->Text->Actions
 * public   SearchEverywhere_refreshIndex recursively walks workspace files
 * public   SearchEverywhere_runQuery   scores files, symbols, text, and actions
 * public   SearchEverywhere_insertChar appends query char and re-queries
 * public   SearchEverywhere_backspace  deletes query char and re-queries
 * public   SearchEverywhere_moveSelection moves highlighted hit row
 * public   SearchEverywhere_fuzzyScore case-insensitive subsequence scorer
 * public   SearchEverywhere_paint      paints centered floating overlay palette
 *
 * --GETTERS------------------------------
 * public   SearchEverywhere_isOpen     true when overlay is visible
 * public   SearchEverywhere_scope      active SearchScope
 * public   SearchEverywhere_hitCount   active ranked hit count
 * public   SearchEverywhere_hitAt      borrowed SearchHit at index
 * public   SearchEverywhere_selectedHit currently highlighted SearchHit
 * public   SearchEverywhere_fileCount  total indexed workspace files
 * public   SearchEverywhere_query      current query string
 * public   SearchEverywhere_selected   selected hit index
 * public   SearchEverywhere_scrollTop  top visible hit row
 *
 * --SETTERS------------------------------
 * public   SearchEverywhere_setSelected sets selected hit index clamped
 * ============================================================================
 */

static u8 Search_asciiLower(u8 c)
{
    if (c >= (u8) 'A' && c <= (u8) 'Z')
        return (u8) (c + 32u);

    return c;
}

static bool Search_isBoundary(u8 prev)
{
    return prev == (u8) '/' || prev == (u8) '_' || prev == (u8) '-' ||
           prev == (u8) '.' || prev == (u8) ' ';
}

/**
 * Case-insensitive fuzzy subsequence scorer. Returns > 0 on match, -1 on miss.
 * Rewards consecutive matches, path/word boundaries, and shorter targets.
 * @param query  user query text
 * @param target candidate string
 * @return positive match score, or -1 if query is not a subsequence of target
 */
i32 SearchEverywhere_fuzzyScore(string query, string target)
{
    if (!target)
        return -1;

    if (!query || query[0] == 0)
        return 1;

    bytes qLen = strlen(query);
    bytes tLen = strlen(target);
    if (qLen > tLen)
        return -1;

    bytes qi = 0u;
    i32 score = 0;
    i32 consec = 0;
    bool prevMatched = false;

    for (bytes ti = 0u; ti < tLen && qi < qLen; ti++) {
        u8 qc = Search_asciiLower((u8) query[qi]);
        u8 tc = Search_asciiLower((u8) target[ti]);
        if (qc == tc) {
            i32 pts = 10;
            if (ti == 0u || Search_isBoundary((u8) target[ti - 1u]))
                pts = pts + 18;

            if (target[ti] >= 'A' && target[ti] <= 'Z')
                pts = pts + 6;

            if (prevMatched) {
                consec = consec + 1;
                pts = pts + (consec * 8);
            } else {
                consec = 0;
            }

            score = score + pts;
            prevMatched = true;
            qi = qi + 1u;
        } else {
            prevMatched = false;
            consec = 0;
        }
    }

    if (qi < qLen)
        return -1;

    i32 lenPenalty = (i32) (tLen / 4u);
    score = score - lenPenalty;
    if (score < 1)
        score = 1;

    return score;
}

static bool Search_containsNoCase(string haystack, bytes hLen, string needle, bytes nLen)
{
    if (!haystack || !needle || nLen == 0u || nLen > hLen)
        return false;

    u8 first = Search_asciiLower((u8) needle[0]);
    for (bytes i = 0u; i + nLen <= hLen; i++) {
        if (Search_asciiLower((u8) haystack[i]) != first)
            continue;

        bool ok = true;
        for (bytes j = 1u; j < nLen; j++) {
            if (Search_asciiLower((u8) haystack[i + j]) != Search_asciiLower((u8) needle[j])) {
                ok = false;
                break;
            }
        }
        if (ok)
            return true;
    }
    return false;
}

;;GETTER
bool SearchEverywhere_isOpen(const SearchEverywhere *self)
{
    if (!self)
        return false;

    return (*self).open;
}

;;GETTER
SearchScope SearchEverywhere_scope(const SearchEverywhere *self)
{
    if (!self)
        return SEARCH_SCOPE_ALL;

    return (*self).scope;
}

;;GETTER
u32 SearchEverywhere_hitCount(const SearchEverywhere *self)
{
    if (!self)
        return 0u;

    return (*self).hitCount;
}

;;GETTER
const SearchHit *SearchEverywhere_hitAt(const SearchEverywhere *self, u32 index)
{
    if (!self || index >= (*self).hitCount)
        return nullptr;

    return &(*self).hits[index];
}

;;GETTER
const SearchHit *SearchEverywhere_selectedHit(const SearchEverywhere *self)
{
    if (!self || (*self).hitCount == 0u || (*self).selected >= (*self).hitCount)
        return nullptr;

    return &(*self).hits[(*self).selected];
}

;;GETTER
u32 SearchEverywhere_fileCount(const SearchEverywhere *self)
{
    if (!self)
        return 0u;

    return (*self).fileCount;
}

;;GETTER
string SearchEverywhere_query(const SearchEverywhere *self)
{
    if (!self)
        return "";

    return (*self).query;
}

;;GETTER
u32 SearchEverywhere_selected(const SearchEverywhere *self)
{
    if (!self)
        return 0u;

    return (*self).selected;
}

;;GETTER
u32 SearchEverywhere_scrollTop(const SearchEverywhere *self)
{
    if (!self)
        return 0u;

    return (*self).scrollTop;
}

;;SETTER
fn SearchEverywhere_setSelected(SearchEverywhere *self, u32 idx)
{
    if (!self)
        return;

    if ((*self).hitCount == 0u) {
        (*self).selected = 0u;
        (*self).scrollTop = 0u;
        return;
    }

    if (idx >= (*self).hitCount)
        idx = (*self).hitCount - 1u;

    (*self).selected = idx;
    if ((*self).selected < (*self).scrollTop)
        (*self).scrollTop = (*self).selected;

    if ((*self).selected >= (*self).scrollTop + 10u)
        (*self).scrollTop = (*self).selected - 9u;
}

;;CONSTRUCTOR
SearchEverywhere *SearchEverywhere_0()
{
    SearchEverywhere *self = (SearchEverywhere*) Memory_alloc(
        0u, Semicolon_arena(), sizeof(SearchEverywhere));
    if (!self)
        return nullptr;

    memset(self, 0, sizeof(SearchEverywhere));
    (*self).scope = SEARCH_SCOPE_ALL;
    return self;
}

;;DECONSTRUCT
fn SearchEverywhere_destroy(SearchEverywhere *self)
{
    if (!self)
        return;

    if ((*self).files)
        MemoryArena_free(Semicolon_arena(), (*self).files);

    MemoryArena_free(Semicolon_arena(), self);
}

static bool SearchEverywhere_shouldSkipDir(string name)
{
    if (!name || strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
        return true;

    if (strcmp(name, ".git") == 0 || strcmp(name, ".b") == 0 ||
        strcmp(name, ".smc") == 0 || strcmp(name, ".build") == 0 ||
        strcmp(name, "build") == 0 || strcmp(name, "target") == 0 ||
        strcmp(name, "node_modules") == 0 || strcmp(name, "CMakeFiles") == 0 ||
        strncmp(name, "cmake-build", 11u) == 0) {
        return true;
    }
    return false;
}

static bool SearchEverywhere_pushFile(SearchEverywhere *self, string relPath,
                                      string absPath, string baseName)
{
    if ((*self).fileCount >= SEARCH_MAX_INDEX_FILES)
        return false;

    if ((*self).fileCount >= (*self).fileCap) {
        u32 nextCap = (*self).fileCap == 0u ? 256u : ((*self).fileCap * 2u);
        if (nextCap > SEARCH_MAX_INDEX_FILES)
            nextCap = SEARCH_MAX_INDEX_FILES;

        SearchFileEntry *grown = (SearchFileEntry*) Memory_alloc(
            0u, Semicolon_arena(), (bytes) nextCap * sizeof(SearchFileEntry));
        if (!grown)
            return false;

        if ((*self).files && (*self).fileCount > 0u) {
            memcpy(grown, (*self).files,
                   (bytes) (*self).fileCount * sizeof(SearchFileEntry));
        }
        if ((*self).files)
            MemoryArena_free(Semicolon_arena(), (*self).files);

        (*self).files = grown;
        (*self).fileCap = nextCap;
    }

    SearchFileEntry *ent = &(*self).files[(*self).fileCount];
    memset(ent, 0, sizeof(SearchFileEntry));
    snprintf((*ent).relPath, sizeof((*ent).relPath), "%s", relPath);
    snprintf((*ent).absPath, sizeof((*ent).absPath), "%s", absPath);
    snprintf((*ent).baseName, sizeof((*ent).baseName), "%s", baseName);
    (*ent).lang = ParseLangId_fromPath(relPath);
    ProjectSession_iconForFile(baseName, false, false, &(*ent).iconGlyph, &(*ent).iconColor);
    (*self).fileCount = (*self).fileCount + 1u;
    return true;
}

static fn SearchEverywhere_walkDir(SearchEverywhere *self, const WorktreeConfig *wt,
                                   string rootPath, string relDir, u32 depth)
{
    if (depth > 8u || (*self).fileCount >= SEARCH_MAX_INDEX_FILES)
        return;

    utf8 fullDir[SEMICOLON_PATH_CAP];
    if (relDir && relDir[0] != 0)
        snprintf(fullDir, sizeof(fullDir), "%s/%s", rootPath, relDir);
    else
        snprintf(fullDir, sizeof(fullDir), "%s", rootPath);

    DIR *dir = opendir(fullDir);
    if (!dir)
        return;

    struct dirent *de = readdir(dir);
    while (de != nullptr && (*self).fileCount < SEARCH_MAX_INDEX_FILES) {
        string name = (*de).d_name;
        if (strcmp(name, ".") != 0 && strcmp(name, "..") != 0 &&
            strcmp(name, ".DS_Store") != 0) {
            utf8 childRel[SEMICOLON_PATH_CAP];
            utf8 childAbs[SEMICOLON_PATH_CAP];
            if (relDir && relDir[0] != 0)
                snprintf(childRel, sizeof(childRel), "%s/%s", relDir, name);
            else
                snprintf(childRel, sizeof(childRel), "%s", name);

            snprintf(childAbs, sizeof(childAbs), "%s/%s", rootPath, childRel);

            struct stat st;
            if (lstat(childAbs, &st) == 0) {
                if (S_ISDIR(st.st_mode)) {
                    if (!SearchEverywhere_shouldSkipDir(name) &&
                        !WorktreeConfig_isExcluded(wt, name, childRel)) {
                        SearchEverywhere_walkDir(self, wt, rootPath, childRel, depth + 1u);
                    }
                } else if (S_ISREG(st.st_mode)) {
                    (discard) SearchEverywhere_pushFile(self, childRel, childAbs, name);
                }
            }
        }
        de = readdir(dir);
    }
    closedir(dir);
}

/**
 * Recursively scans the workspace root into a flat searchable file array.
 * @param self    SearchEverywhere instance
 * @param session owning ProjectSession
 * @return true on success
 */
bool SearchEverywhere_refreshIndex(SearchEverywhere *self, ProjectSession *session)
{
    if (!self || !session)
        return false;

    (*self).fileCount = 0u;
    SearchEverywhere_walkDir(self, ProjectSession_worktree(session),
                             ProjectSession_rootPath(session), "", 0u);
    (*self).indexed = true;
    return true;
}

static fn SearchEverywhere_insertHit(SearchEverywhere *self, const SearchHit *cand)
{
    if (!self || !cand)
        return;

    u32 pos = (*self).hitCount;
    while (pos > 0u && (*self).hits[pos - 1u].score < (*cand).score)
        pos = pos - 1u;

    if (pos >= SEARCH_MAX_HITS)
        return;

    u32 newCount = (*self).hitCount < SEARCH_MAX_HITS ? ((*self).hitCount + 1u) : SEARCH_MAX_HITS;
    for (u32 i = newCount - 1u; i > pos; i--)
        (*self).hits[i] = (*self).hits[i - 1u];

    (*self).hits[pos] = *cand;
    (*self).hitCount = newCount;
}

static fn SearchEverywhere_queryFiles(SearchEverywhere *self, string q)
{
    for (u32 i = 0u; i < (*self).fileCount; i++) {
        const SearchFileEntry *fe = &(*self).files[i];
        i32 baseScore = SearchEverywhere_fuzzyScore(q, (*fe).baseName);
        i32 pathScore = SearchEverywhere_fuzzyScore(q, (*fe).relPath);
        i32 best = -1;
        if (baseScore > 0)
            best = baseScore + 45;

        if (pathScore > best)
            best = pathScore;

        if (best <= 0)
            continue;

        SearchHit h;
        memset(&h, 0, sizeof(h));
        h.kind = SEARCH_HIT_FILE;
        h.score = best;
        h.iconGlyph = (*fe).iconGlyph;
        h.iconColor = (*fe).iconColor;
        snprintf(h.badge, sizeof(h.badge), "file");
        snprintf(h.title, sizeof(h.title), "%s", (*fe).baseName);
        snprintf(h.detail, sizeof(h.detail), "%s", (*fe).relPath);
        snprintf(h.absPath, sizeof(h.absPath), "%s", (*fe).absPath);
        SearchEverywhere_insertHit(self, &h);
    }
}

static fn SearchEverywhere_querySymbols(SearchEverywhere *self, ProjectSession *session, string q)
{
    ParseBridge *pb = ProjectSession_parse(session);
    ParseProjectIndex idx = ParseBridge_index(pb);
    if (!idx.pointer)
        return;

    string rootPath = ProjectSession_rootPath(session);
    u32 mCount = ParseProjectIndex_metaCount(idx);
    u32 fCount = ParseProjectIndex_fileCount(idx);
    for (u32 i = 0u; i < mCount; i++) {
        const ParseMetaEntry *me = ParseProjectIndex_metaAt(idx, i);
        if (!me || (*me).name[0] == 0)
            continue;

        if ((*me).kind == META_KIND_IMPORT || (*me).kind == META_KIND_PARAMETER ||
            (*me).kind == META_KIND_LOCAL_VAR) {
            continue;
        }

        i32 score = SearchEverywhere_fuzzyScore(q, (*me).name);
        if (score <= 0)
            continue;

        string relPath = "";
        for (u32 fi = 0u; fi < fCount; fi++) {
            const ParseFileEntry *pfe = ParseProjectIndex_fileAt(idx, fi);
            if (pfe && (*pfe).id == (*me).fileId) {
                relPath = (*pfe).path;
                break;
            }
        }

        SearchHit h;
        memset(&h, 0, sizeof(h));
        h.kind = SEARCH_HIT_SYMBOL;
        h.score = score + 30;
        h.line = (*me).loc.line > 0u ? (*me).loc.line : 1u;
        h.iconGlyph = 0x0192u;
        h.iconColor = 0x61AFEFFFu;
        snprintf(h.badge, sizeof(h.badge), "%s", ParseMetaKind_name((*me).kind));
        snprintf(h.title, sizeof(h.title), "%s", (*me).name);
        if (relPath[0] != 0) {
            snprintf(h.detail, sizeof(h.detail), "%s:%u", relPath, h.line);
            if (relPath[0] == '/')
                snprintf(h.absPath, sizeof(h.absPath), "%s", relPath);
            else
                snprintf(h.absPath, sizeof(h.absPath), "%s/%s", rootPath, relPath);
        }
        SearchEverywhere_insertHit(self, &h);
    }
}

static fn SearchEverywhere_scanBufferText(SearchEverywhere *self, string text, bytes len,
                                          string relPath, string absPath,
                                          string q, Regex re, u32 *ioMatches)
{
    bytes qLen = strlen(q);
    u32 lineNum = 1u;
    bytes lineStart = 0u;
    for (bytes i = 0u; i <= len && *ioMatches < 24u; i++) {
        if (i == len || text[i] == '\n') {
            bytes lineLen = i - lineStart;
            if (lineLen > 0u && text[lineStart + lineLen - 1u] == '\r')
                lineLen = lineLen - 1u;

            bool hit = false;
            if (re.pointer) {
                RegexSpan sp;
                hit = Regex_find(re, text + lineStart, lineLen, &sp);
            } else {
                hit = Search_containsNoCase(text + lineStart, lineLen, q, qLen);
            }

            if (hit) {
                bytes trimStart = lineStart;
                while (trimStart < lineStart + lineLen &&
                       (text[trimStart] == ' ' || text[trimStart] == '\t')) {
                    trimStart = trimStart + 1u;
                }
                bytes snipLen = (lineStart + lineLen) - trimStart;
                if (snipLen >= SEARCH_SNIPPET_CAP)
                    snipLen = SEARCH_SNIPPET_CAP - 1u;

                SearchHit h;
                memset(&h, 0, sizeof(h));
                h.kind = SEARCH_HIT_TEXT;
                h.score = 120 - (i32) (*ioMatches);
                h.line = lineNum;
                h.iconGlyph = 0xF002u;
                h.iconColor = 0xE5C07BFFu;
                snprintf(h.badge, sizeof(h.badge), "txt");
                snprintf(h.title, sizeof(h.title), "%s:%u", relPath, lineNum);
                memcpy(h.detail, text + trimStart, snipLen);
                h.detail[snipLen] = 0u;
                snprintf(h.absPath, sizeof(h.absPath), "%s", absPath);
                SearchEverywhere_insertHit(self, &h);
                *ioMatches = *ioMatches + 1u;
            }
            lineNum = lineNum + 1u;
            lineStart = i + 1u;
        }
    }
}

static fn SearchEverywhere_queryText(SearchEverywhere *self, ProjectSession *session, string q)
{
    bytes qLen = strlen(q);
    if (qLen < 2u)
        return;

    Regex re = Regex_zero();
    string needle = q;
    if (q[0] == '/' && qLen > 1u) {
        needle = q + 1;
        re = Regex(needle, REGEX_CASE_INSENSITIVE);
        if (!re.pointer)
            return;
    }

    u32 matches = 0u;
    FileBuffer *buf = ProjectSession_buffer(session);
    string activeAbs = (buf && (*buf).loaded) ? (*buf).absPath : "";
    if (buf && (*buf).loaded && (*buf).data) {
        SearchEverywhere_scanBufferText(self, (*buf).data, (*buf).length,
                                        (*buf).relPath, (*buf).absPath,
                                        needle, re, &matches);
    }

    u32 scannedFiles = 0u;
    for (u32 i = 0u; i < (*self).fileCount && matches < 24u && scannedFiles < 320u; i++) {
        const SearchFileEntry *fe = &(*self).files[i];
        if (activeAbs[0] != 0 && strcmp((*fe).absPath, activeAbs) == 0)
            continue;

        if ((*fe).lang == PARSE_LANG_UNKNOWN)
            continue;

        FILE *f = fopen((*fe).absPath, "rb");
        if (!f)
            continue;

        if (fseek(f, 0, SEEK_END) != 0) {
            fclose(f);
            continue;
        }
        i64 sz = ftell(f);
        if (sz <= 0 || sz > 262144) {
            fclose(f);
            continue;
        }
        rewind(f);
        utf8 *tmp = (utf8*) Memory_alloc(0u, Semicolon_arena(), (bytes) sz + 1u);
        if (!tmp) {
            fclose(f);
            continue;
        }
        bytes got = fread(tmp, 1u, (bytes) sz, f);
        fclose(f);
        tmp[got] = 0u;

        SearchEverywhere_scanBufferText(self, tmp, got, (*fe).relPath, (*fe).absPath,
                                        needle, re, &matches);
        MemoryArena_free(Semicolon_arena(), tmp);
        scannedFiles = scannedFiles + 1u;
    }

    if (re.pointer)
        Regex_free(re);
}

static fn SearchEverywhere_queryActions(SearchEverywhere *self, string q)
{
    static const string NAMES[] = {
        "Toggle Diagnostics Drawer",
        "Build Project",
        "Run Entry Point",
        "Toggle File Tree",
        "Save Active File",
        "Switch to Editor Page",
        "Switch to Build Page",
        "Switch to Console Page",
        "Re-index Workspace Symbols",
        "Refresh Search File Index",
        "Quit Semicolon"
    };
    static const string KEYS[] = {
        "F4 / Ctrl+D",
        "Ctrl+B",
        "Ctrl+R",
        "Ctrl+L",
        "Ctrl+S",
        "F1",
        "F2",
        "F3",
        "ParseProjectIndex",
        "Rescan files",
        "Ctrl+Q"
    };
    static const SearchActionId IDS[] = {
        SEARCH_ACTION_TOGGLE_DIAG,
        SEARCH_ACTION_BUILD,
        SEARCH_ACTION_RUN,
        SEARCH_ACTION_TOGGLE_RAIL,
        SEARCH_ACTION_SAVE,
        SEARCH_ACTION_PAGE_EDITOR,
        SEARCH_ACTION_PAGE_BUILD,
        SEARCH_ACTION_PAGE_CONS,
        SEARCH_ACTION_REINDEX,
        SEARCH_ACTION_REFRESH,
        SEARCH_ACTION_QUIT
    };

    u32 count = (u32) (sizeof(IDS) / sizeof(IDS[0]));
    for (u32 i = 0u; i < count; i++) {
        i32 score = SearchEverywhere_fuzzyScore(q, NAMES[i]);
        if (score <= 0)
            continue;

        SearchHit h;
        memset(&h, 0, sizeof(h));
        h.kind = SEARCH_HIT_ACTION;
        h.actionId = IDS[i];
        h.score = score + 10;
        h.iconGlyph = 0xF0E7u;
        h.iconColor = 0xC678DDFFu;
        snprintf(h.badge, sizeof(h.badge), "cmd");
        snprintf(h.title, sizeof(h.title), "%s", NAMES[i]);
        snprintf(h.detail, sizeof(h.detail), "%s", KEYS[i]);
        SearchEverywhere_insertHit(self, &h);
    }
}

/**
 * Re-runs Search Everywhere ranking across the active scope.
 * @param self    SearchEverywhere instance
 * @param session owning ProjectSession
 */
fn SearchEverywhere_runQuery(SearchEverywhere *self, ProjectSession *session)
{
    if (!self || !session)
        return;

    (*self).hitCount = 0u;
    (*self).selected = 0u;
    (*self).scrollTop = 0u;

    string q = (*self).query;
    SearchScope sc = (*self).scope;

    if (sc == SEARCH_SCOPE_ALL || sc == SEARCH_SCOPE_FILES)
        SearchEverywhere_queryFiles(self, q);

    if (sc == SEARCH_SCOPE_ALL || sc == SEARCH_SCOPE_SYMBOLS)
        SearchEverywhere_querySymbols(self, session, q);

    if (sc == SEARCH_SCOPE_TEXT || (sc == SEARCH_SCOPE_ALL && (*self).queryLen >= 3u))
        SearchEverywhere_queryText(self, session, q);

    if (sc == SEARCH_SCOPE_ALL || sc == SEARCH_SCOPE_ACTIONS)
        SearchEverywhere_queryActions(self, q);
}

fn SearchEverywhere_open(SearchEverywhere *self, ProjectSession *session, SearchScope scope)
{
    if (!self || !session)
        return;

    if (!(*self).indexed)
        (discard) SearchEverywhere_refreshIndex(self, session);

    (*self).open = true;
    (*self).scope = scope;
    (*self).query[0] = 0u;
    (*self).queryLen = 0u;
    SearchEverywhere_runQuery(self, session);
}

fn SearchEverywhere_close(SearchEverywhere *self)
{
    if (!self)
        return;

    (*self).open = false;
}

fn SearchEverywhere_setScope(SearchEverywhere *self, ProjectSession *session, SearchScope scope)
{
    if (!self || !session)
        return;

    (*self).scope = scope;
    SearchEverywhere_runQuery(self, session);
}

fn SearchEverywhere_cycleScope(SearchEverywhere *self, ProjectSession *session)
{
    if (!self || !session)
        return;

    u32 next = ((u32) (*self).scope + 1u) % 5u;
    SearchEverywhere_setScope(self, session, (SearchScope) next);
}

bool SearchEverywhere_insertChar(SearchEverywhere *self, ProjectSession *session, utf8 ch)
{
    if (!self || !session || (*self).queryLen + 1u >= SEARCH_QUERY_CAP)
        return false;

    (*self).query[(*self).queryLen] = ch;
    (*self).queryLen = (*self).queryLen + 1u;
    (*self).query[(*self).queryLen] = 0u;
    SearchEverywhere_runQuery(self, session);
    return true;
}

bool SearchEverywhere_backspace(SearchEverywhere *self, ProjectSession *session)
{
    if (!self || !session || (*self).queryLen == 0u)
        return false;

    (*self).queryLen = (*self).queryLen - 1u;
    (*self).query[(*self).queryLen] = 0u;
    SearchEverywhere_runQuery(self, session);
    return true;
}

fn SearchEverywhere_moveSelection(SearchEverywhere *self, i32 delta)
{
    if (!self || (*self).hitCount == 0u)
        return;

    i32 next = (i32) (*self).selected + delta;
    if (next < 0)
        next = 0;

    if ((u32) next >= (*self).hitCount)
        next = (i32) ((*self).hitCount - 1u);

    SearchEverywhere_setSelected(self, (u32) next);
}


