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
    SemicolonTest_check(ParseBridge_activeVersion(pb) == PARSE_VER_C23, "active buffer auto-detected as C23");
    SemicolonTest_check(ParseBridge_activeHasMain(pb), "main.c detected as runnable entry point");
    SemicolonTest_check(ParseBridge_activeResult(pb).pointer != nullptr, "active ParseFileResult populated");

    ParseFileResult res = ParseBridge_activeResult(pb);
    SemicolonTest_check(ParseFileResult_countSpansOfKind(res, HL_KIND_TYPE) >= 1u, "param type highlighted");
    SemicolonTest_check(ParseFileResult_countSpansOfKind(res, HL_KIND_PARAMETER) >= 1u, "param name highlighted");
    SemicolonTest_check(ParseFileResult_countSpansOfKind(res, HL_KIND_PUNCTUATION) >= 2u, "punctuation highlighted");
    SemicolonTest_check(ParseFileResult_countSpansOfKind(res, HL_KIND_OPERATOR) >= 1u, "operators highlighted");

    SemicolonEvent hoverEv;
    memset(&hoverEv, 0, sizeof(hoverEv));
    hoverEv.kind = SEMICOLON_KEY_MOUSE;
    hoverEv.mouse.kind = TERMINAL_POINTER_MOVE;
    hoverEv.mouse.x = 30u;
    hoverEv.mouse.y = 5u;
    SemicolonTest_check(SemicolonApp_handleEvent(app, &hoverEv), "hovering vertical divider column lights handle");

    SemicolonEvent pressDiv;
    memset(&pressDiv, 0, sizeof(pressDiv));
    pressDiv.kind = SEMICOLON_KEY_MOUSE;
    pressDiv.mouse.kind = TERMINAL_POINTER_PRESS;
    pressDiv.mouse.button = TERMINAL_BUTTON_LEFT;
    pressDiv.mouse.x = 30u;
    pressDiv.mouse.y = 5u;
    SemicolonTest_check(SemicolonApp_handleEvent(app, &pressDiv), "pressing vertical divider column starts drag");

    SemicolonEvent dragDiv;
    memset(&dragDiv, 0, sizeof(dragDiv));
    dragDiv.kind = SEMICOLON_KEY_MOUSE;
    dragDiv.mouse.kind = TERMINAL_POINTER_DRAG;
    dragDiv.mouse.x = 24u;
    dragDiv.mouse.y = 5u;
    SemicolonTest_check(SemicolonApp_handleEvent(app, &dragDiv), "dragging vertical divider resizes rail");

    SemicolonEvent relDiv;
    memset(&relDiv, 0, sizeof(relDiv));
    relDiv.kind = SEMICOLON_KEY_MOUSE;
    relDiv.mouse.kind = TERMINAL_POINTER_RELEASE;
    relDiv.mouse.x = 24u;
    relDiv.mouse.y = 5u;
    (discard) SemicolonApp_handleEvent(app, &relDiv);

    (discard) ProjectSession_openFile(session, "app/helper.h");
    SemicolonTest_check(!ParseBridge_activeHasMain(pb), "helper.h is not a runnable entry point");
    SemicolonTest_check(ProjectSession_tabCount(session) == 2u, "opened second tab for middle-click test");
    SemicolonEvent midClick;
    memset(&midClick, 0, sizeof(midClick));
    midClick.kind = SEMICOLON_KEY_MOUSE;
    midClick.mouse.kind = TERMINAL_POINTER_PRESS;
    midClick.mouse.button = TERMINAL_BUTTON_MIDDLE;
    midClick.mouse.x = 28u;
    midClick.mouse.y = 0u;
    SemicolonTest_check(SemicolonApp_handleEvent(app, &midClick), "middle-click on tab handled");
    SemicolonTest_check(ProjectSession_tabCount(session) == 1u, "middle-click closed tab");

    SemicolonEvent diagKey;
    memset(&diagKey, 0, sizeof(diagKey));
    diagKey.kind = SEMICOLON_KEY_F4;
    SemicolonTest_check(SemicolonApp_handleEvent(app, &diagKey), "F4 toggles diagnostics drawer");
    SemicolonTest_check(SemicolonApp_diagDrawerOpen(app), "diagnostics drawer is open");
    SemicolonTest_check(SemicolonApp_render(app), "EditorPage with diagnostics drawer rendered");
    diagKey.kind = SEMICOLON_KEY_ESC;
    (discard) SemicolonApp_handleEvent(app, &diagKey);
    SemicolonTest_check(!SemicolonApp_diagDrawerOpen(app), "Esc closes diagnostics drawer");

    SemicolonEvent searchKey;
    memset(&searchKey, 0, sizeof(searchKey));
    searchKey.kind = SEMICOLON_KEY_CTRL_P;
    SemicolonTest_check(SemicolonApp_handleEvent(app, &searchKey), "Ctrl+P opens Search Everywhere");
    SearchEverywhere *se = SemicolonApp_search(app);
    SemicolonTest_check(SearchEverywhere_isOpen(se), "Search Everywhere overlay is open");
    SemicolonTest_check(SearchEverywhere_fileCount(se) >= 2u, "Search Everywhere indexed nested files");
    SemicolonTest_check(SearchEverywhere_insertChar(se, session, 'h'), "query char h");
    SemicolonTest_check(SearchEverywhere_insertChar(se, session, 'l'), "query char l");
    SemicolonTest_check(SearchEverywhere_insertChar(se, session, 'p'), "query char p");
    SemicolonTest_check(SearchEverywhere_hitCount(se) >= 1u, "fuzzy query hlp matched helper.h / helper_val");
    SemicolonTest_check(SemicolonApp_render(app), "Search Everywhere overlay rendered");

    SearchEverywhere_setScope(se, session, SEARCH_SCOPE_TEXT);
    SearchEverywhere_open(se, session, SEARCH_SCOPE_TEXT);
    SemicolonTest_check(SearchEverywhere_insertChar(se, session, '/'), "regex prefix /");
    SemicolonTest_check(SearchEverywhere_insertChar(se, session, 'c'), "regex char c");
    SemicolonTest_check(SearchEverywhere_insertChar(se, session, 'o'), "regex char o");
    SemicolonTest_check(SearchEverywhere_insertChar(se, session, 'm'), "regex char m");
    SemicolonTest_check(SearchEverywhere_insertChar(se, session, 'p'), "regex char p");
    SemicolonTest_check(SearchEverywhere_hitCount(se) >= 1u, "vexspoke Regex text search matched compute");
    SearchEverywhere_close(se);

    const WorktreeConfig *wt = ProjectSession_worktree(session);
    SemicolonTest_check(wt != nullptr && (*wt).loaded, ".smc/worktree.json loaded");
    SemicolonTest_check(WorktreeConfig_classifyPath(wt, "app/main.c") == WORKTREE_ROOT_SOURCE,
                        "app/ classified as sourceRoot");
    SemicolonTest_check(WorktreeConfig_classifyPath(wt, "tests/unit.c") == WORKTREE_ROOT_TEST,
                        "tests/ classified as testRoot");
    SemicolonTest_check(WorktreeConfig_classifyPath(wt, "assets/hero.gltf") == WORKTREE_ROOT_RESOURCE,
                        "assets/ classified as resourceRoot");
    SemicolonTest_check(WorktreeConfig_isExcluded(wt, "ignored_dir", "ignored_dir"),
                        "ignored_dir excluded by worktree.json");
    SemicolonTest_check(ProjectSession_mediaKindForPath("demo.mp4") == WORKSPACE_MEDIA_VIDEO,
                        "mp4 routes to VideoPanel");
    SemicolonTest_check(ProjectSession_mediaKindForPath("mesh.gltf") == WORKSPACE_MEDIA_SCENE3D,
                        "gltf routes to ScenePanel");
    SemicolonTest_check(ProjectSession_mediaKindForPath("icon.svg") == WORKSPACE_MEDIA_SVG,
                        "svg routes to SvgPanel");
    SemicolonTest_check(ProjectSession_mediaKindForPath("fox.png") == WORKSPACE_MEDIA_IMAGE,
                        "png routes to Image viewer");
    SemicolonTest_check(ProjectSession_mediaKindForPath("README.md") == WORKSPACE_MEDIA_MARKDOWN,
                        "md routes to MarkdownPanel");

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

static fn SemicolonTest_darlingGuiHeadless(string rootDir)
{
    SemicolonGuiApp *gui = SemicolonGuiApp(rootDir, "app/main.c");
    SemicolonTest_check(gui != nullptr, "SemicolonGuiApp constructed");
    if (!gui)
        return;

    Frame frame = SemicolonGuiApp_frame(gui);
    SemicolonTest_check(frame.pointer != nullptr, "Darling Frame created");
    SemicolonTest_check(Frame_decorated(frame) == FRAME_DECORATED_NAKED,
                        "Frame is configured FRAME_DECORATED_NAKED");
    SemicolonTest_check(Frame_backdropBlur(frame) > 0.0f, "Frame backdrop blur is enabled");

    CollapseListPanel tree = SemicolonGuiApp_fileTree(gui);
    SemicolonTest_check(tree.pointer != nullptr, "CollapseListPanel file explorer created");
    SemicolonTest_check(CollapseListPanel_nodeCount(tree) >= 3u,
                        "CollapseListPanel populated root and revealed app/main.c");
    SemicolonTest_check(CollapseListPanel_selectedId(tree) > 0u,
                        "CollapseListPanel selected active opened file");

    CodeField cf = SemicolonGuiApp_codeField(gui);
    SemicolonTest_check(cf.pointer != nullptr, "CodeField created");
    SemicolonTest_check(TextInput_caretLine(CodeField_editor(cf)) == 1u,
                        "CodeField opens at line 1 instead of EOF");
    SemicolonTest_check(TextInput_caretCol(CodeField_editor(cf)) == 1u,
                        "CodeField opens at column 1");

    GraphicsImage board;
    memset(&board, 0, sizeof(GraphicsImage));
    SemicolonTest_check(SemicolonGuiApp_renderHeadless(gui, 1280u, 800u, &board),
                        "SemicolonGuiApp rendered C code view headlessly");
    SemicolonTest_check(SemicolonGuiApp_renderHeadless(gui, 960u, 540u, &board),
                        "SemicolonGuiApp rendered shrunk resize cleanly");
    SemicolonTest_check(SemicolonGuiApp_openPath(gui, "README.md", true),
                        "SemicolonGuiApp opened Markdown file");
    SemicolonTest_check(SemicolonGuiApp_renderHeadless(gui, 1280u, 800u, &board),
                        "SemicolonGuiApp rendered Markdown preview headlessly");
    SemicolonTest_check(SemicolonGuiApp_openPath(gui, "assets/icon.svg", true),
                        "SemicolonGuiApp opened SVG file");
    SemicolonTest_check(SemicolonGuiApp_renderHeadless(gui, 1280u, 800u, &board),
                        "SemicolonGuiApp rendered SVG preview headlessly");

    SemicolonGuiApp_destroy(gui);

    SemicolonGuiApp *welcome = SemicolonGuiApp("/", nullptr);
    SemicolonTest_check(welcome != nullptr, "SemicolonGuiApp welcome mode constructed");
    if (welcome) {
        SemicolonTest_check(SemicolonGuiApp_renderHeadless(welcome, 1280u, 800u, &board),
                            "SemicolonGuiApp rendered Welcome screen headlessly");
        SemicolonGuiApp_destroy(welcome);
    }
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

    utf8 smcDir[320];
    snprintf(smcDir, sizeof(smcDir), "%s/.smc", rootDir);
    (discard) mkdir(smcDir, 0755);

    utf8 wtPath[384];
    snprintf(wtPath, sizeof(wtPath), "%s/worktree.json", smcDir);
    (discard) SemicolonTest_writeFile(wtPath,
        "{\n"
        "  \"sourceRoots\": [\"app\"],\n"
        "  \"testRoots\": [\"tests\"],\n"
        "  \"resourceRoots\": [\"assets\"],\n"
        "  \"excludeDirs\": [\"ignored_dir\"],\n"
        "  \"languages\": { \"c\": \"c23\", \"java\": \"java25\" }\n"
        "}\n");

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

    utf8 assetsDir[320];
    snprintf(assetsDir, sizeof(assetsDir), "%s/assets", rootDir);
    (discard) mkdir(assetsDir, 0755);

    utf8 mdPath[384];
    utf8 svgPath[384];
    snprintf(mdPath, sizeof(mdPath), "%s/README.md", rootDir);
    snprintf(svgPath, sizeof(svgPath), "%s/icon.svg", assetsDir);
    (discard) SemicolonTest_writeFile(mdPath, "# Semicolon\n\n- Naked blurred Darling GUI\n");
    (discard) SemicolonTest_writeFile(svgPath,
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"0 0 24 24\">"
        "<circle cx=\"12\" cy=\"12\" r=\"9\" fill=\"#5CA9FF\"/></svg>");

    SemicolonTest_workspaceAndGraph(rootDir);
    SemicolonTest_darlingGuiHeadless(rootDir);
    Semicolon_arenaShutdown();

    print("semicolon_test: passed=", s_passed, " failed=", s_failed);
    return s_failed == 0u ? 0 : 1;
}
