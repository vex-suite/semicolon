#ifndef SEMICOLON_SEARCH_EVERYWHERE_H
#define SEMICOLON_SEARCH_EVERYWHERE_H

#include "vex.h"
#include "workspace/workspace.h"

#define SEARCH_QUERY_CAP       128u
#define SEARCH_MAX_HITS        48u
#define SEARCH_SNIPPET_CAP     160u
#define SEARCH_MAX_INDEX_FILES 16384u

;;CLASSNAME("SearchScope")

/**
 * Active Search Everywhere scope tab.
 *
 * SEARCH_SCOPE_ALL     - unified files, symbols, text, and actions
 * SEARCH_SCOPE_FILES   - fuzzy workspace file paths
 * SEARCH_SCOPE_SYMBOLS - ParseProjectIndex declarations (fn/struct/class/enum)
 * SEARCH_SCOPE_TEXT    - substring or /regex text grep across workspace files
 * SEARCH_SCOPE_ACTIONS - IDE commands and page navigation
 */
typedef enum SearchScope {
    SEARCH_SCOPE_ALL     = 0,
    SEARCH_SCOPE_FILES   = 1,
    SEARCH_SCOPE_SYMBOLS = 2,
    SEARCH_SCOPE_TEXT    = 3,
    SEARCH_SCOPE_ACTIONS = 4
} SearchScope;

;;CLASSNAME("SearchHitKind")

/**
 * Category of one Search Everywhere result row.
 */
typedef enum SearchHitKind {
    SEARCH_HIT_FILE   = 0,
    SEARCH_HIT_SYMBOL = 1,
    SEARCH_HIT_TEXT   = 2,
    SEARCH_HIT_ACTION = 3
} SearchHitKind;

;;CLASSNAME("SearchActionId")

/**
 * Built-in IDE command identifiers executable from Search Everywhere.
 */
typedef enum SearchActionId {
    SEARCH_ACTION_NONE        = 0,
    SEARCH_ACTION_TOGGLE_DIAG = 1,
    SEARCH_ACTION_BUILD       = 2,
    SEARCH_ACTION_RUN         = 3,
    SEARCH_ACTION_TOGGLE_RAIL = 4,
    SEARCH_ACTION_SAVE        = 5,
    SEARCH_ACTION_PAGE_EDITOR = 6,
    SEARCH_ACTION_PAGE_BUILD  = 7,
    SEARCH_ACTION_PAGE_CONS   = 8,
    SEARCH_ACTION_REINDEX     = 9,
    SEARCH_ACTION_REFRESH     = 10,
    SEARCH_ACTION_QUIT        = 11
} SearchActionId;

;;CLASSNAME("SearchFileEntry")

/**
 * Flat arena-backed workspace file entry for instant fuzzy file and text search.
 *
 * utf8 relPath[]   - workspace-relative path
 * utf8 absPath[]   - absolute path on disk
 * utf8 baseName[]  - filename component
 * u32 iconGlyph    - Nerd Font glyph codepoint
 * u32 iconColor    - packed 0xRRGGBBAA color
 * ParseLangId lang - detected language id
 */
typedef struct SearchFileEntry {
    utf8 relPath[SEMICOLON_PATH_CAP];
    utf8 absPath[SEMICOLON_PATH_CAP];
    utf8 baseName[SEMICOLON_NAME_CAP];
    u32 iconGlyph;
    u32 iconColor;
    ParseLangId lang;
} SearchFileEntry;

;;CLASSNAME("SearchHit")

/**
 * One ranked Search Everywhere result item.
 *
 * SearchHitKind kind         - file, symbol, text, or action
 * SearchActionId actionId    - non-zero when kind == SEARCH_HIT_ACTION
 * i32 score                  - ranking score (higher is better)
 * u32 line                   - 1-based target line (0 when file/action)
 * u32 iconGlyph              - Nerd Font glyph
 * u32 iconColor              - packed 0xRRGGBBAA color
 * utf8 badge[]               - short tag (fn, struct, txt, cmd)
 * utf8 title[]               - primary display label
 * utf8 detail[]              - secondary path or snippet text
 * utf8 absPath[]             - target file path on disk
 */
typedef struct SearchHit {
    SearchHitKind kind;
    SearchActionId actionId;
    i32 score;
    u32 line;
    u32 iconGlyph;
    u32 iconColor;
    utf8 badge[16];
    utf8 title[SEMICOLON_NAME_CAP];
    utf8 detail[SEARCH_SNIPPET_CAP];
    utf8 absPath[SEMICOLON_PATH_CAP];
} SearchHit;

;;CLASSNAME("SearchEverywhere")

/**
 * JetBrains-style Search Everywhere overlay engine owning the flat recursive
 * workspace file table, active query buffer, scope tab, and ranked hit list.
 *
 * bool open               - true when palette overlay is visible
 * SearchScope scope       - active scope tab (All/Files/Symbols/Text/Actions)
 * utf8 query[]            - live user query string
 * bytes queryLen          - active query byte length
 * SearchFileEntry *files  - owns flat recursive file table in Semicolon_arena()
 * u32 fileCount           - active indexed file count
 * u32 fileCap             - allocated file table capacity
 * bool indexed            - true once recursive scan has run
 * SearchHit hits[]        - top ranked search hits
 * u32 hitCount            - active hit count (0..SEARCH_MAX_HITS)
 * u32 selected            - highlighted hit index
 * u32 scrollTop           - first visible hit index
 */
typedef struct SearchEverywhere {
    bool open;
    SearchScope scope;
    utf8 query[SEARCH_QUERY_CAP];
    bytes queryLen;
    SearchFileEntry *files;
    u32 fileCount;
    u32 fileCap;
    bool indexed;
    SearchHit hits[SEARCH_MAX_HITS];
    u32 hitCount;
    u32 selected;
    u32 scrollTop;
} SearchEverywhere;

SearchEverywhere *SearchEverywhere_0();
#define SearchEverywhere(...) CONSTRUCTOR_DISPATCH(SearchEverywhere, __VA_ARGS__)
fn SearchEverywhere_destroy(SearchEverywhere *self);

fn SearchEverywhere_open(SearchEverywhere *self, ProjectSession *session, SearchScope scope);
fn SearchEverywhere_close(SearchEverywhere *self);
bool SearchEverywhere_isOpen(const SearchEverywhere *self);
SearchScope SearchEverywhere_scope(const SearchEverywhere *self);
fn SearchEverywhere_setScope(SearchEverywhere *self, ProjectSession *session, SearchScope scope);
fn SearchEverywhere_cycleScope(SearchEverywhere *self, ProjectSession *session);
bool SearchEverywhere_refreshIndex(SearchEverywhere *self, ProjectSession *session);
fn SearchEverywhere_runQuery(SearchEverywhere *self, ProjectSession *session);
bool SearchEverywhere_insertChar(SearchEverywhere *self, ProjectSession *session, utf8 ch);
bool SearchEverywhere_backspace(SearchEverywhere *self, ProjectSession *session);
fn SearchEverywhere_moveSelection(SearchEverywhere *self, i32 delta);
const SearchHit *SearchEverywhere_selectedHit(const SearchEverywhere *self);
u32 SearchEverywhere_hitCount(const SearchEverywhere *self);
const SearchHit *SearchEverywhere_hitAt(const SearchEverywhere *self, u32 index);
u32 SearchEverywhere_fileCount(const SearchEverywhere *self);
string SearchEverywhere_query(const SearchEverywhere *self);
u32 SearchEverywhere_selected(const SearchEverywhere *self);
fn SearchEverywhere_setSelected(SearchEverywhere *self, u32 idx);
u32 SearchEverywhere_scrollTop(const SearchEverywhere *self);
i32 SearchEverywhere_fuzzyScore(string query, string target);

#endif
