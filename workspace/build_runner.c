#include "vex.h"
#include "workspace/workspace.h"
#include "nio/semicolon_memory.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern utf8 **environ;

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: BuildRunner
 * ============================================================================
 * Child-process supervisor for Semicolon. Discovers b (via SEMICOLON_B, PATH,
 * or sibling worktree vex/b/b.sh), executes `b graph build/run` against
 * `.smc/.b/graph.json` or `b box` for packaging via posix_spawn, and streams
 * stdout/stderr into an arena-backed ring buffer (zero static BSS bloat).
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * CLASS: BuildRunner (workspace/build_runner.c)
 * ============================================================================
 * --FIELDS-------------------------------
 * private  utf8 bPath[]        resolved path to b binary or b.sh
 * private  utf8 *lines         owns flat log ring, SEMICOLON_LOG_CAP lines
 * private  u32 lineCount       active lines in ring
 * private  u32 scrollTop       console scroll offset
 * private  i32 childPid        live child PID (0 when idle)
 * private  i32 pipeFd          non-blocking pipe read fd (-1 when idle)
 * private  i32 lastExitCode    last process exit status
 * private  bool running        true while child is running
 * private  bool hasRun         true after first launch
 * private  utf8 lastCommand[]  command summary banner
 *
 * --CONSTRUCTORS-------------------------
 * public   BuildRunner_0       allocates runner and log ring in arena
 *
 * --FUNCTIONS----------------------------
 * public   BuildRunner_destroy           stops child and frees arena ring
 * public   BuildRunner_discoverB         locates b executable or b.sh
 * public   BuildRunner_startGraphBuild   spawns `b graph build --file ...`
 * public   BuildRunner_startGraphRun     spawns `b graph run --file ...`
 * public   BuildRunner_startBox          spawns `b box <target>`
 * public   BuildRunner_poll              drains pipe and reaps child
 * public   BuildRunner_stop              terminates active child
 * public   BuildRunner_clear             clears log ring
 * public   BuildRunner_appendLine        appends one line to log ring
 * private  BuildRunner_spawnArgv         posix_spawn helper with cwd + pipe
 *
 * --GETTERS------------------------------
 * public   BuildRunner_lineCount         number of log lines
 * public   BuildRunner_lineAt            borrowed log line at index
 * public   BuildRunner_isRunning         live process flag
 * public   BuildRunner_lastExitCode      last exit status
 * public   BuildRunner_hasRun            whether a run occurred
 * public   BuildRunner_lastCommand       command summary text
 * public   BuildRunner_bPath             resolved b executable path
 * ============================================================================
 */

;;GETTER
u32 BuildRunner_lineCount(const BuildRunner *self)
{
    if (!self)
        return 0u;

    return (*self).lineCount;
}

;;GETTER
string BuildRunner_lineAt(const BuildRunner *self, u32 index)
{
    if (!self || !(*self).lines || index >= (*self).lineCount)
        return "";

    return (*self).lines + ((bytes) index * SEMICOLON_LINE_CAP);
}

;;GETTER
bool BuildRunner_isRunning(const BuildRunner *self)
{
    if (!self)
        return false;

    return (*self).running;
}

;;GETTER
i32 BuildRunner_lastExitCode(const BuildRunner *self)
{
    if (!self)
        return 0;

    return (*self).lastExitCode;
}

;;GETTER
bool BuildRunner_hasRun(const BuildRunner *self)
{
    if (!self)
        return false;

    return (*self).hasRun;
}

;;GETTER
string BuildRunner_lastCommand(const BuildRunner *self)
{
    if (!self)
        return "";

    return (*self).lastCommand;
}

;;GETTER
string BuildRunner_bPath(const BuildRunner *self)
{
    if (!self)
        return "";

    return (*self).bPath;
}

;;GETTER
static i32 BuildRunner_childPid(const BuildRunner *self)
{
    if (!self)
        return 0;

    return (*self).childPid;
}

;;GETTER
static i32 BuildRunner_pipeFd(const BuildRunner *self)
{
    if (!self)
        return -1;

    return (*self).pipeFd;
}

;;GETTER
static utf8 *BuildRunner_linesMut(BuildRunner *self)
{
    if (!self)
        return nullptr;

    return (*self).lines;
}

;;SETTER
static fn BuildRunner_setLines(BuildRunner *self, utf8 *lines, u32 count, u32 scrollTop)
{
    if (!self)
        return;

    (*self).lines = lines;
    (*self).lineCount = count;
    (*self).scrollTop = scrollTop;
}

;;SETTER
static fn BuildRunner_setLineCount(BuildRunner *self, u32 count)
{
    if (!self)
        return;

    (*self).lineCount = count;
}

;;SETTER
static fn BuildRunner_setProc(BuildRunner *self, i32 pid, i32 fd, bool running, bool hasRun)
{
    if (!self)
        return;

    (*self).childPid = pid;
    (*self).pipeFd = fd;
    (*self).running = running;
    (*self).hasRun = hasRun;
}

;;SETTER
static fn BuildRunner_setExitCode(BuildRunner *self, i32 code)
{
    if (!self)
        return;

    (*self).lastExitCode = code;
}

;;SETTER
static fn BuildRunner_setBPath(BuildRunner *self, string path)
{
    if (!self)
        return;

    memset((*self).bPath, 0, sizeof((*self).bPath));
    if (path)
        snprintf((*self).bPath, sizeof((*self).bPath), "%s", path);
}

;;SETTER
static fn BuildRunner_setLastCommand(BuildRunner *self, string cmd)
{
    if (!self)
        return;

    memset((*self).lastCommand, 0, sizeof((*self).lastCommand));
    if (cmd)
        snprintf((*self).lastCommand, sizeof((*self).lastCommand), "%s", cmd);
}

;;CONSTRUCTOR
BuildRunner *BuildRunner_0()
{
    BuildRunner *self = (BuildRunner*) Memory_alloc(0u, Semicolon_arena(), sizeof(BuildRunner));
    if (!self)
        return nullptr;

    memset(self, 0, sizeof(BuildRunner));
    bytes ringBytes = (bytes) SEMICOLON_LOG_CAP * (bytes) SEMICOLON_LINE_CAP;
    utf8 *lines = (utf8*) Memory_alloc(0u, Semicolon_arena(), ringBytes);
    if (!lines) {
        MemoryArena_free(Semicolon_arena(), self);
        return nullptr;
    }

    memset(lines, 0, ringBytes);
    BuildRunner_setLines(self, lines, 0u, 0u);
    BuildRunner_setProc(self, 0, -1, false, false);
    BuildRunner_setBPath(self, "b");
    return self;
}

;;DECONSTRUCT
fn BuildRunner_destroy(BuildRunner *self)
{
    if (!self)
        return;

    BuildRunner_stop(self);
    utf8 *lines = BuildRunner_linesMut(self);
    if (lines)
        MemoryArena_free(Semicolon_arena(), lines);

    MemoryArena_free(Semicolon_arena(), self);
}

/**
 * Appends one line to the console log ring, shifting oldest lines when full.
 * @param self BuildRunner instance
 * @param line NUL-terminated text line
 */
fn BuildRunner_appendLine(BuildRunner *self, string line)
{
    if (!self || !line)
        return;

    utf8 *ring = BuildRunner_linesMut(self);
    if (!ring)
        return;

    u32 count = BuildRunner_lineCount(self);
    if (count >= SEMICOLON_LOG_CAP) {
        bytes stride = (bytes) SEMICOLON_LINE_CAP;
        memmove(ring, ring + stride, (bytes) (SEMICOLON_LOG_CAP - 1u) * stride);
        count = SEMICOLON_LOG_CAP - 1u;
    }

    utf8 *dst = ring + ((bytes) count * SEMICOLON_LINE_CAP);
    snprintf(dst, SEMICOLON_LINE_CAP, "%s", line);
    BuildRunner_setLineCount(self, count + 1u);
}

/**
 * Clears all logged lines from the console ring.
 * @param self BuildRunner instance
 */
fn BuildRunner_clear(BuildRunner *self)
{
    if (!self)
        return;

    BuildRunner_setLineCount(self, 0u);
}

/**
 * Locates the b executable via SEMICOLON_B, worktree sibling vex/b/b.sh, or PATH.
 * @param self        BuildRunner instance
 * @param projectRoot active project root directory
 * @return true when a usable b path was found
 */
bool BuildRunner_discoverB(BuildRunner *self, string projectRoot)
{
    if (!self)
        return false;

    string envB = getenv("SEMICOLON_B");
    if (envB && envB[0] != 0 && access(envB, X_OK) == 0) {
        BuildRunner_setBPath(self, envB);
        return true;
    }

    utf8 probe[SEMICOLON_PATH_CAP];
    if (projectRoot && projectRoot[0] != 0) {
        snprintf(probe, sizeof(probe), "%s/vex/b/b.sh", projectRoot);
        if (access(probe, X_OK) == 0) {
            BuildRunner_setBPath(self, probe);
            return true;
        }
        snprintf(probe, sizeof(probe), "%s/../b/b.sh", projectRoot);
        if (access(probe, X_OK) == 0) {
            BuildRunner_setBPath(self, probe);
            return true;
        }
    }

    string home = getenv("HOME");
    if (home && home[0] != 0) {
        snprintf(probe, sizeof(probe), "%s/~v/worktree/vex/b/b.sh", home);
        if (access(probe, X_OK) == 0) {
            BuildRunner_setBPath(self, probe);
            return true;
        }
        snprintf(probe, sizeof(probe), "%s/.local/bin/b", home);
        if (access(probe, X_OK) == 0) {
            BuildRunner_setBPath(self, probe);
            return true;
        }
    }

    BuildRunner_setBPath(self, "b");
    return true;
}

static bool BuildRunner_spawnArgv(BuildRunner *self, string projectRoot,
                                  utf8 *const *argv, string summary)
{
    if (!self || !argv || !argv[0])
        return false;

    BuildRunner_stop(self);
    BuildRunner_clear(self);
    BuildRunner_setLastCommand(self, summary);
    BuildRunner_appendLine(self, summary);

    i32 pipeFds[2];
    if (pipe(pipeFds) != 0) {
        BuildRunner_appendLine(self, "error: failed to create output pipe");
        return false;
    }

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&actions, pipeFds[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, pipeFds[1], STDERR_FILENO);
    posix_spawn_file_actions_addclose(&actions, pipeFds[0]);
    posix_spawn_file_actions_addclose(&actions, pipeFds[1]);

    utf8 prevCwd[SEMICOLON_PATH_CAP];
    bool restoredCwd = false;
    if (projectRoot && projectRoot[0] != 0) {
        if (getcwd(prevCwd, sizeof(prevCwd)) != nullptr)
            restoredCwd = (chdir(projectRoot) == 0);
    }

    pid_t pid = 0;
    i32 rc = posix_spawnp(&pid, argv[0], &actions, nullptr, (utf8 *const *) argv, environ);
    posix_spawn_file_actions_destroy(&actions);

    if (restoredCwd)
        (discard) chdir(prevCwd);

    close(pipeFds[1]);
    if (rc != 0) {
        close(pipeFds[0]);
        BuildRunner_appendLine(self, "error: posix_spawnp failed for b");
        BuildRunner_setExitCode(self, 127);
        BuildRunner_setProc(self, 0, -1, false, true);
        return false;
    }

    i32 flags = fcntl(pipeFds[0], F_GETFL, 0);
    if (flags >= 0)
        (discard) fcntl(pipeFds[0], F_SETFL, flags | O_NONBLOCK);

    BuildRunner_setProc(self, (i32) pid, pipeFds[0], true, true);
    BuildRunner_setExitCode(self, 0);
    return true;
}

/**
 * Spawns `b graph build --file <graphPath> [targetName]`.
 * @param self        BuildRunner instance
 * @param projectRoot working directory for b
 * @param graphPath   path to .smc/.b/graph.json
 * @param targetName  optional target name (nullptr or empty builds all)
 * @return true when process spawned
 */
bool BuildRunner_startGraphBuild(BuildRunner *self, string projectRoot,
                                 string graphPath, string targetName)
{
    if (!self || !graphPath)
        return false;

    string bBin = BuildRunner_bPath(self);
    utf8 summary[SEMICOLON_PATH_CAP];
    if (targetName && targetName[0] != 0) {
        snprintf(summary, sizeof(summary), "$ %s graph build --file %s %s",
                 bBin, graphPath, targetName);
        utf8 *argv[7];
        argv[0] = (utf8*) bBin;
        argv[1] = (utf8*) "graph";
        argv[2] = (utf8*) "build";
        argv[3] = (utf8*) "--file";
        argv[4] = (utf8*) graphPath;
        argv[5] = (utf8*) targetName;
        argv[6] = nullptr;
        return BuildRunner_spawnArgv(self, projectRoot, argv, summary);
    }

    snprintf(summary, sizeof(summary), "$ %s graph build --file %s --all", bBin, graphPath);
    utf8 *argv[7];
    argv[0] = (utf8*) bBin;
    argv[1] = (utf8*) "graph";
    argv[2] = (utf8*) "build";
    argv[3] = (utf8*) "--file";
    argv[4] = (utf8*) graphPath;
    argv[5] = (utf8*) "--all";
    argv[6] = nullptr;
    return BuildRunner_spawnArgv(self, projectRoot, argv, summary);
}

/**
 * Spawns `b graph run --file <graphPath> <targetName>`.
 * @param self        BuildRunner instance
 * @param projectRoot working directory for b
 * @param graphPath   path to .smc/.b/graph.json
 * @param targetName  executable target name
 * @return true when process spawned
 */
bool BuildRunner_startGraphRun(BuildRunner *self, string projectRoot,
                               string graphPath, string targetName)
{
    if (!self || !graphPath || !targetName || targetName[0] == 0)
        return false;

    string bBin = BuildRunner_bPath(self);
    utf8 summary[SEMICOLON_PATH_CAP];
    snprintf(summary, sizeof(summary), "$ %s graph run --file %s %s",
             bBin, graphPath, targetName);

    utf8 *argv[7];
    argv[0] = (utf8*) bBin;
    argv[1] = (utf8*) "graph";
    argv[2] = (utf8*) "run";
    argv[3] = (utf8*) "--file";
    argv[4] = (utf8*) graphPath;
    argv[5] = (utf8*) targetName;
    argv[6] = nullptr;
    return BuildRunner_spawnArgv(self, projectRoot, argv, summary);
}

/**
 * Spawns `b box <targetName>` to package the selected target.
 * @param self        BuildRunner instance
 * @param projectRoot working directory for b
 * @param targetName  target or unit name to box
 * @return true when process spawned
 */
bool BuildRunner_startBox(BuildRunner *self, string projectRoot, string targetName)
{
    if (!self || !targetName || targetName[0] == 0)
        return false;

    string bBin = BuildRunner_bPath(self);
    utf8 summary[SEMICOLON_PATH_CAP];
    snprintf(summary, sizeof(summary), "$ %s box %s", bBin, targetName);

    utf8 *argv[4];
    argv[0] = (utf8*) bBin;
    argv[1] = (utf8*) "box";
    argv[2] = (utf8*) targetName;
    argv[3] = nullptr;
    return BuildRunner_spawnArgv(self, projectRoot, argv, summary);
}

/**
 * Drains available bytes from the child pipe and reaps the child when exited.
 * @param self BuildRunner instance
 * @return true when new output arrived or the process exited
 */
bool BuildRunner_poll(BuildRunner *self)
{
    if (!self || !BuildRunner_isRunning(self))
        return false;

    bool changed = false;
    i32 fd = BuildRunner_pipeFd(self);
    if (fd >= 0) {
        utf8 chunk[2048];
        for (;;) {
            i64 got = read(fd, chunk, sizeof(chunk) - 1u);
            if (got <= 0)
                break;

            changed = true;
            chunk[got] = 0u;
            utf8 *cursor = chunk;
            while (*cursor != 0) {
                utf8 *nl = strchr(cursor, '\n');
                if (nl)
                    *nl = 0u;

                bytes len = strlen(cursor);
                if (len > 0u && cursor[len - 1u] == '\r')
                    cursor[len - 1u] = 0u;

                BuildRunner_appendLine(self, cursor);
                if (!nl)
                    break;

                cursor = nl + 1;
            }
        }
    }

    i32 pid = BuildRunner_childPid(self);
    if (pid > 0) {
        i32 status = 0;
        pid_t rc = waitpid((pid_t) pid, &status, WNOHANG);
        if (rc == (pid_t) pid) {
            changed = true;
            i32 code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
            BuildRunner_setExitCode(self, code);
            if (fd >= 0)
                close(fd);

            BuildRunner_setProc(self, 0, -1, false, true);
            utf8 doneLine[128];
            snprintf(doneLine, sizeof(doneLine), "[exit %d]", code);
            BuildRunner_appendLine(self, doneLine);
        }
    }
    return changed;
}

/**
 * Terminates any running child process and closes its output pipe.
 * @param self BuildRunner instance
 */
fn BuildRunner_stop(BuildRunner *self)
{
    if (!self)
        return;

    i32 pid = BuildRunner_childPid(self);
    i32 fd = BuildRunner_pipeFd(self);
    if (pid > 0) {
        (discard) kill((pid_t) pid, SIGTERM);
        i32 status = 0;
        (discard) waitpid((pid_t) pid, &status, 0);
    }
    if (fd >= 0)
        close(fd);

    BuildRunner_setProc(self, 0, -1, false, BuildRunner_hasRun(self));
}
