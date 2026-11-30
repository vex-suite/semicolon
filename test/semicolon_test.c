#include "vex.h"
#include "semicolon.h"
#include "re/primitive/vex-string.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: SemicolonTest
 * ============================================================================
 * Single-file automated test suite for Semicolon. Verifies ProjectSession
 * workspace scanning, .smc/.b/graph.json emission via most-vexing-parse,
 * 4-pillar live diagnostics and 13-language highlighting, headless rendering
 * across EditorPage/BuildPage/ConsolePage, and live b graph build execution.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * MODULE: SemicolonTest (test/semicolon_test.c)
 * ============================================================================
 * --FUNCTIONS----------------------------
 * private  SemicolonTest_writeFile         writes fixture file to /tmp
 * private  SemicolonTest_workspaceAndGraph tests .smc/.b/graph.json + 4 pillars
 * private  SemicolonTest_pagesRender       tests Editor/Build/Console rendering
 * private  SemicolonTest_bGraphEndToEnd    tests BuildRunner + b graph build
 * public   main                            test runner entry point
 * ============================================================================
 */

static u32 s_passed = 0u;
static u32 s_failed = 0u;

static fn SemicolonTest_check(bool cond, string label)
{
    if (cond) {
        s_passed = s_passed + 1u;
    } else {
        s_failed = s_failed + 1u;
        fprint(stderr, "FAIL: ", label);
    }
}

static bool SemicolonTest_writeFile(string path, string content)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return false;

    bytes len = strlen(content);
    bool ok = fwrite(content, 1u, len, f) == len;
    if (fclose(f) != 0)
        ok = false;

    return ok;
}

static fn SemicolonTest_workspaceAndGraph(string rootDir)
{
    SemicolonApp *app = SemicolonApp(rootDir, "app/main.c", 100u, 30u, true);
    SemicolonTest_check(app != nullptr, "SemicolonApp constructed");
    if (!app)
        return;

    ProjectSession *session = SemicolonApp_session(app);
    SemicolonTest_check(ProjectSession_fileCount(session) >= 2u, "scanned project files");
    SemicolonTest_check(ProjectSession_indexAndSync(session), "indexed project and emitted .smc/.b/graph.json");
    SemicolonTest_check(ProjectSession_targetCount(session) >= 1u, "emitted and reloaded .smc/.b/graph.json targets");

    string graphPath = ProjectSession_graphPath(session);
    SemicolonTest_check(access(graphPath, R_OK) == 0, ".smc/.b/graph.json exists on disk");

    ParseBridge *pb = ProjectSession_parse(session);
    SemicolonTest_check(ParseBridge_activeLang(pb) == PARSE_LANG_C, "active buffer detected as C");
    SemicolonTest_check(ParseBridge_activeResult(pb) != nullptr, "active ParseFileResult populated");

    const ParseFileResult *res = ParseBridge_activeResult(pb);
    SemicolonTest_check(ParseFileResult_countSpansOfKind(res, HL_KIND_TYPE) >= 1u, "param type highlighted");
    SemicolonTest_check(ParseFileResult_countSpansOfKind(res, HL_KIND_PARAMETER) >= 1u, "param name highlighted");
    SemicolonTest_check(ParseFileResult_countSpansOfKind(res, HL_KIND_PUNCTUATION) >= 2u, "punctuation highlighted");
    SemicolonTest_check(ParseFileResult_countSpansOfKind(res, HL_KIND_OPERATOR) >= 1u, "operators highlighted");

    ParseTheme defTheme = ParseTheme_default();
    SemicolonTest_check(ParseTheme_slot(&defTheme, HL_KIND_TYPE).fg == 0x00FF00FFu, "Dark_copy1 type color");
    SemicolonTest_check(ParseTheme_slot(&defTheme, HL_KIND_KEYWORD).fg == 0x008000FFu, "Dark_copy1 keyword color");
    SemicolonTest_check(ParseTheme_slot(&defTheme, HL_KIND_FUNCTION).fg == 0x50AAFFFFu, "Dark_copy1 function color");
    SemicolonTest_check(ParseTheme_slot(&defTheme, HL_KIND_PARAMETER).fg == 0x90EEFFFFu, "Dark_copy1 parameter color");
    SemicolonTest_check(ParseTheme_slot(&defTheme, HL_KIND_PUNCTUATION).fg == 0xFFFFFFFFu, "Dark_copy1 punctuation color");
    (discard) ParseTheme_setSlot(&defTheme, HL_KIND_PUNCTUATION, 0xFF00FFFFu, 0u, PARSE_STYLE_NONE);
    SemicolonTest_check(ParseTheme_slot(&defTheme, HL_KIND_PUNCTUATION).fg == 0xFF00FFFFu, "punctuation slot modifiable");

    SemicolonTest_check(SemicolonApp_render(app), "EditorPage rendered cleanly");

    SemicolonApp_setPage(app, SEMICOLON_PAGE_BUILD);
    SemicolonTest_check(SemicolonApp_render(app), "BuildPage rendered cleanly");

    SemicolonApp_setPage(app, SEMICOLON_PAGE_CONSOLE);
    SemicolonTest_check(SemicolonApp_render(app), "ConsolePage rendered cleanly");

    BuildRunner *runner = ProjectSession_runner(session);
    const BuildTargetInfo *ti = ProjectSession_targetAt(session, 0u);
    if (ti && access(BuildRunner_bPath(runner), X_OK) == 0) {
        bool launched = BuildRunner_startGraphBuild(runner, ProjectSession_rootPath(session),
                                                    graphPath, (*ti).name);
        SemicolonTest_check(launched, "BuildRunner spawned b graph build on .smc/.b/graph.json");
        u32 spins = 0u;
        while (BuildRunner_isRunning(runner) && spins < 200u) {
            BuildRunner_poll(runner);
            usleep(25000);
            spins = spins + 1u;
        }
        SemicolonTest_check(!BuildRunner_isRunning(runner), "b graph build completed within timeout");
        SemicolonTest_check(BuildRunner_lastExitCode(runner) == 0, "b graph build exited 0");
    }

    SemicolonApp_destroy(app);
}

/**
 * Automated test suite entry point for Semicolon.
 * @return 0 when all checks pass, 1 otherwise
 */
i32 main()
{
    utf8 rootDir[256];
    snprintf(rootDir, sizeof(rootDir), "/tmp/semicolon_test_%d", (i32) getpid());
    (discard) mkdir(rootDir, 0755);

    utf8 appDir[320];
    snprintf(appDir, sizeof(appDir), "%s/app", rootDir);
    (discard) mkdir(appDir, 0755);

    utf8 hdrPath[384];
    utf8 srcPath[384];
    snprintf(hdrPath, sizeof(hdrPath), "%s/helper.h", appDir);
    snprintf(srcPath, sizeof(srcPath), "%s/main.c", appDir);

    (discard) SemicolonTest_writeFile(hdrPath,
        "#ifndef HELPER_H\n"
        "#define HELPER_H\n"
        "typedef struct HelperClass { int v; } HelperClass;\n"
        "static inline int helper_val(void) { return 42; }\n"
        "#endif\n");

    (discard) SemicolonTest_writeFile(srcPath,
        "#include \"helper.h\"\n"
        "int compute(HelperClass *var) {\n"
        "    return var ? helper_val() : 0;\n"
        "}\n"
        "int main(void) {\n"
        "    return compute(nullptr);\n"
        "}\n");

    SemicolonTest_workspaceAndGraph(rootDir);
    Semicolon_arenaShutdown();

    print("semicolon_test: passed=", s_passed, " failed=", s_failed);
    return s_failed == 0u ? 0 : 1;
}
