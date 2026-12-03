#include "vex.h"
#include "workspace/workspace.h"
#include "nio/semicolon_memory.h"

#include <stdio.h>
#include <string.h>

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: ParseBridge
 * ============================================================================
 * Live 4-pillar bridge between Semicolon and most-vexing-parse (vex/parse).
 * Registers all 13 built-in language adapters, indexes project files into
 * ParseProjectIndex (Pillar 1), re-parses the active editor buffer on edit
 * to track VarSequence faults (Pillar 2), 4-tier GrammarReport diagnostics
 * (Pillar 3), and HighlightStream spans (Pillar 4), and emits .smc/.b/graph.json
 * plus compile_commands.json directly from the resolved index.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * CLASS: ParseBridge (workspace/parse_bridge.c)
 * ============================================================================
 * --FIELDS-------------------------------
 * private  ParseEngine *engine           owns ParseEngine, 1:1
 * private  u32 activeFileId              ParseProjectIndex id of active file
 * private  ParseLangId activeLang        detected language of active file
 * private  u32 hardCompileCount          Tier 1 hard-compile diagnostic count
 * private  u32 hardBehaviorCount         Tier 2 hard-behavior diagnostic count
 * private  u32 suggestiveCount           Tier 3 suggestive diagnostic count
 * private  u32 proseGrammarCount         Tier 4 prose/grammar diagnostic count
 * private  u32 sequenceFaultCount        Pillar 2 VarSequence fault count
 *
 * --CONSTRUCTORS-------------------------
 * public   ParseBridge_0                 constructs bridge with 13 adapters
 *
 * --FUNCTIONS----------------------------
 * public   ParseBridge_destroy           destroys ParseEngine and bridge
 * public   ParseBridge_indexProject      scans all project files into index
 * public   ParseBridge_reparseActive     re-parses active FileBuffer live
 * public   ParseBridge_emitGraph         writes .smc/.b/graph.json and compile_commands
 * public   ParseBridge_activeResult      borrowed ParseFileResult for active file
 * private  ParseBridge_readDiskFile      reads file into Semicolon_arena()
 * private  ParseBridge_refreshCounts     tallies 4-tier + sequence counts
 *
 * --GETTERS------------------------------
 * public   ParseBridge_hardCompileCount  Tier 1 count
 * public   ParseBridge_hardBehaviorCount Tier 2 count
 * public   ParseBridge_suggestiveCount   Tier 3 count
 * public   ParseBridge_proseGrammarCount Tier 4 count
 * public   ParseBridge_sequenceFaultCount VarSequence fault count
 * public   ParseBridge_activeLang        active buffer ParseLangId
 * ============================================================================
 */

;;GETTER
static ParseEngine ParseBridge_engine(const ParseBridge *self)
{
    if (!self)
        return ParseEngine_zero();

    return (*self).engine;
}

;;GETTER
static u32 ParseBridge_activeFileId(const ParseBridge *self)
{
    if (!self)
        return 0u;

    return (*self).activeFileId;
}

;;GETTER
ParseLangId ParseBridge_activeLang(const ParseBridge *self)
{
    if (!self)
        return PARSE_LANG_UNKNOWN;

    return (*self).activeLang;
}

;;GETTER
ParseLangVersion ParseBridge_activeVersion(const ParseBridge *self)
{
    ParseFileResult res = ParseBridge_activeResult(self);
    if (!res.pointer)
        return PARSE_VER_AUTO;

    return ParseFileResult_version(res);
}

;;GETTER
bool ParseBridge_activeHasMain(const ParseBridge *self)
{
    ParseFileResult res = ParseBridge_activeResult(self);
    if (!res.pointer)
        return false;

    return ParseFileResult_hasEntryPoint(res);
}

;;GETTER
ParseProjectIndex ParseBridge_index(const ParseBridge *self)
{
    ParseEngine engine = ParseBridge_engine(self);
    if (!engine.pointer)
        return ParseProjectIndex_zero();

    return ParseEngine_index(engine);
}

;;GETTER
u32 ParseBridge_hardCompileCount(const ParseBridge *self)
{
    if (!self)
        return 0u;

    return (*self).hardCompileCount;
}

;;GETTER
u32 ParseBridge_hardBehaviorCount(const ParseBridge *self)
{
    if (!self)
        return 0u;

    return (*self).hardBehaviorCount;
}

;;GETTER
u32 ParseBridge_suggestiveCount(const ParseBridge *self)
{
    if (!self)
        return 0u;

    return (*self).suggestiveCount;
}

;;GETTER
u32 ParseBridge_proseGrammarCount(const ParseBridge *self)
{
    if (!self)
        return 0u;

    return (*self).proseGrammarCount;
}

;;GETTER
u32 ParseBridge_sequenceFaultCount(const ParseBridge *self)
{
    if (!self)
        return 0u;

    return (*self).sequenceFaultCount;
}

;;SETTER
static fn ParseBridge_setEngine(ParseBridge *self, ParseEngine engine)
{
    if (!self)
        return;

    (*self).engine = engine;
}

;;SETTER
static fn ParseBridge_setActive(ParseBridge *self, u32 fileId, ParseLangId lang)
{
    if (!self)
        return;

    (*self).activeFileId = fileId;
    (*self).activeLang = lang;
}

;;SETTER
static fn ParseBridge_setCounts(ParseBridge *self, u32 t1, u32 t2, u32 t3, u32 t4, u32 seq)
{
    if (!self)
        return;

    (*self).hardCompileCount = t1;
    (*self).hardBehaviorCount = t2;
    (*self).suggestiveCount = t3;
    (*self).proseGrammarCount = t4;
    (*self).sequenceFaultCount = seq;
}

static utf8 *ParseBridge_readDiskFile(string path, bytes *outLen)
{
    if (!path || !outLen)
        return nullptr;

    *outLen = 0u;
    FILE *f = fopen(path, "rb");
    if (!f)
        return nullptr;

    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return nullptr;
    }

    i64 sz = ftell(f);
    if (sz < 0 || sz > 4194304) {
        fclose(f);
        return nullptr;
    }

    rewind(f);
    utf8 *buf = (utf8*) Memory_alloc(0u, Semicolon_arena(), (bytes) sz + 1u);
    if (!buf) {
        fclose(f);
        return nullptr;
    }

    bytes got = fread(buf, 1u, (bytes) sz, f);
    fclose(f);
    buf[got] = 0u;
    *outLen = got;
    return buf;
}

static fn ParseBridge_refreshCounts(ParseBridge *self, ParseFileResult res)
{
    if (!self || !res.pointer) {
        ParseBridge_setCounts(self, 0u, 0u, 0u, 0u, 0u);
        return;
    }

    GrammarReport gram = ParseFileResult_grammar(res);
    VarSequence seq = ParseFileResult_sequence(res);
    u32 t1 = GrammarReport_countOfTier(gram, GRAMMAR_TIER_HARD_COMPILE);
    u32 t2 = GrammarReport_countOfTier(gram, GRAMMAR_TIER_HARD_BEHAVIOR);
    u32 t3 = GrammarReport_countOfTier(gram, GRAMMAR_TIER_SUGGESTIVE);
    u32 t4 = GrammarReport_countOfTier(gram, GRAMMAR_TIER_PROSE_GRAMMAR);
    u32 sf = VarSequence_diagCount(seq);
    ParseBridge_setCounts(self, t1, t2, t3, t4, sf);
}

;;CONSTRUCTOR
ParseBridge *ParseBridge_0()
{
    ParseBridge *self = (ParseBridge*) Memory_alloc(0u, Semicolon_arena(), sizeof(ParseBridge));
    if (!self)
        return nullptr;

    memset(self, 0, sizeof(ParseBridge));
    ParseEngine engine = ParseEngine();
    if (!engine.pointer) {
        MemoryArena_free(Semicolon_arena(), self);
        return nullptr;
    }

    ParseEngine_registerBuiltinAdapters(engine);
    ParseBridge_setEngine(self, engine);
    (*self).theme = ParseTheme_default();
    return self;
}

;;DECONSTRUCT
fn ParseBridge_destroy(ParseBridge *self)
{
    if (!self)
        return;

    ParseEngine engine = ParseBridge_engine(self);
    if (engine.pointer)
        ParseEngine_destroy(engine);

    MemoryArena_free(Semicolon_arena(), self);
}

/**
 * Rebuilds the ParseProjectIndex over every file currently listed in session.
 * @param self    ParseBridge instance
 * @param session owning ProjectSession
 * @return true on success
 */
bool ParseBridge_indexProject(ParseBridge *self, ProjectSession *session)
{
    if (!self || !session)
        return false;

    ParseEngine oldEngine = ParseBridge_engine(self);
    if (oldEngine.pointer)
        ParseEngine_destroy(oldEngine);

    ParseEngine engine = ParseEngine();
    if (!engine.pointer) {
        ParseBridge_setEngine(self, ParseEngine_zero());
        return false;
    }

    ParseEngine_registerBuiltinAdapters(engine);
    ParseBridge_setEngine(self, engine);
    (discard) ParseBridge_loadProjectConfig(self, ProjectSession_rootPath(session));

    u32 rootDirId = ParseEngine_addDirectory(engine, ".", 0u);
    u32 count = ProjectSession_fileCount(session);
    for (u32 i = 0u; i < count; i++) {
        const WorkspaceFile *wf = ProjectSession_fileAt(session, i);
        if (!wf)
            continue;

        ParseLangId lang = ParseLangId_fromPath((*wf).relPath);
        if (lang == PARSE_LANG_UNKNOWN)
            continue;

        bytes len = 0u;
        utf8 *src = ParseBridge_readDiskFile((*wf).absPath, &len);
        if (!src)
            continue;

        utf8 dirPath[SEMICOLON_PATH_CAP];
        memset(dirPath, 0, sizeof(dirPath));
        string slash = strrchr((*wf).relPath, '/');
        u32 dirId = rootDirId;
        if (slash && slash > (*wf).relPath) {
            bytes dlen = (bytes) (slash - (*wf).relPath);
            if (dlen >= SEMICOLON_PATH_CAP)
                dlen = SEMICOLON_PATH_CAP - 1u;

            memcpy(dirPath, (*wf).relPath, dlen);
            dirPath[dlen] = 0u;
            dirId = ParseEngine_addDirectory(engine, dirPath, rootDirId);
        }

        (discard) ParseEngine_parseFile(engine, dirId, (*wf).relPath, lang, src, len);
        MemoryArena_free(Semicolon_arena(), src);
    }

    (discard) ParseEngine_resolveProject(engine);
    return true;
}

/**
 * Re-parses the currently open FileBuffer live on every edit or file switch.
 * @param self   ParseBridge instance
 * @param buffer active FileBuffer
 * @return true when parsed
 */
bool ParseBridge_reparseActive(ParseBridge *self, const FileBuffer *buffer)
{
    if (!self || !buffer || !(*buffer).loaded)
        return false;

    ParseEngine engine = ParseBridge_engine(self);
    if (!engine.pointer)
        return false;

    ParseLangId lang = ParseLangId_fromPath((*buffer).relPath);
    if (lang == PARSE_LANG_UNKNOWN) {
        ParseBridge_setActive(self, 0u, PARSE_LANG_UNKNOWN);
        ParseBridge_setCounts(self, 0u, 0u, 0u, 0u, 0u);
        return false;
    }

    u32 dirId = ParseEngine_addDirectory(engine, ".", 0u);
    string slash = strrchr((*buffer).relPath, '/');
    if (slash && slash > (*buffer).relPath) {
        utf8 dirPath[SEMICOLON_PATH_CAP];
        bytes dlen = (bytes) (slash - (*buffer).relPath);
        if (dlen >= SEMICOLON_PATH_CAP)
            dlen = SEMICOLON_PATH_CAP - 1u;

        memcpy(dirPath, (*buffer).relPath, dlen);
        dirPath[dlen] = 0u;
        dirId = ParseEngine_addDirectory(engine, dirPath, dirId);
    }

    string text = (*buffer).data ? (*buffer).data : "";
    ParseFileResult res = ParseEngine_parseFile(engine, dirId, (*buffer).relPath,
                                                 lang, text, (*buffer).length);
    if (!res.pointer)
        return false;

    ParseBridge_setActive(self, ParseFileResult_fileId(res), lang);
    ParseBridge_refreshCounts(self, res);
    return true;
}

/**
 * Emits .smc/.b/graph.json and compile_commands.json from the live index.
 * @param self            ParseBridge instance
 * @param graphPath       destination graph.json path
 * @param projectRoot     absolute project root
 * @param compileCmdsPath destination compile_commands.json path
 * @return true when graph emission succeeded
 */
bool ParseBridge_emitGraph(const ParseBridge *self, string graphPath,
                           string projectRoot, string compileCmdsPath)
{
    if (!self || !graphPath)
        return false;

    ParseEngine engine = ParseBridge_engine(self);
    if (!engine.pointer)
        return false;

    ParseProjectIndex idx = ParseEngine_index(engine);
    if (!idx.pointer)
        return false;

    bool ok = ParseGraph_emitBGraph(idx, graphPath);
    if (ok && projectRoot && compileCmdsPath)
        (discard) ParseGraph_emitCompileCommands(idx, projectRoot, compileCmdsPath);

    return ok;
}

/**
 * Returns the borrowed ParseFileResult for the active open buffer.
 * @param self ParseBridge instance
 * @return borrowed ParseFileResult or nullptr
 */
bool ParseBridge_loadProjectConfig(ParseBridge *self, string projectRoot)
{
    if (!self || !projectRoot)
        return false;

    utf8 cfgPath[SEMICOLON_PATH_CAP];
    snprintf(cfgPath, sizeof(cfgPath), "%s/.smc/worktree.json", projectRoot);
    if (ParseEngine_loadProjectConfig(ParseBridge_engine(self), cfgPath))
        return true;

    snprintf(cfgPath, sizeof(cfgPath), "%s/.smc/project.json", projectRoot);
    return ParseEngine_loadProjectConfig(ParseBridge_engine(self), cfgPath);
}

ParseFileResult ParseBridge_activeResult(const ParseBridge *self)
{
    if (!self)
        return ParseFileResult_zero();

    u32 fid = ParseBridge_activeFileId(self);
    if (fid == 0u)
        return ParseFileResult_zero();

    return ParseEngine_resultForFile(ParseBridge_engine(self), fid);
}

;;GETTER
const ParseTheme *ParseBridge_theme(const ParseBridge *self)
{
    if (!self)
        return nullptr;

    return &(*self).theme;
}

;;SETTER
fn ParseBridge_setTheme(ParseBridge *self, ParseTheme theme)
{
    if (!self)
        return;

    (*self).theme = theme;
}
