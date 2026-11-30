# semicolon

R6 terminal IDE and dogfooding shell for Vexgraph: modular `pages/` architecture over `determinant`, live 13-language 4-pillar analysis via `most-vexing-parse` (`vex/parse`), and `.smc/.b` incremental builds via `b`.

```bash
cmake --build build --target semicolon_main_main semicolon_test
./build/semicolon_test
./build/semicolon_main_main --root /path/to/project
./build/semicolon_main_main --root /path/to/project --dump 100x30
```

## About

Semicolon composes Vexgraph's lower libraries without reimplementing them:

- **`determinant` (`vex/determinant`)**: 4-plane `TerminalCanvas`, `TerminalSurface` diff presenter, and `TerminalInput` SGR/X10 mouse decoder.
- **`most-vexing-parse` (`vex/parse`)**: Live 4-pillar parsing across all 13 built-in languages (`metadata/`, `sequence/`, 4-tier `grammar/`, `highlight/`) and `ParseGraph_emitBGraph`.
- **`b` (`vex/b`)**: Language-agnostic incremental compilation and packaging (`b graph build`, `b graph run`, `b box`) reading `.smc/.b/graph.json`.

## Architecture

| Directory | Files | Ownership |
| :--- | :--- | :--- |
| `main/` | `main.c` | Thin plugboard (~90 lines): CLI args (`--root`, `--file`, `--dump WxH`), constructs `SemicolonApp`, runs or dumps, tears down |
| `host/` | `host.h`, `tty_host.c` | Back/front 4-plane cell grids in `Semicolon_arena()`, `TerminalSurface` ANSI synchronized presenter, raw TTY + headless mode, key/mouse polling |
| `workspace/` | `workspace.h`, `project_session.c`, `parse_bridge.c`, `build_runner.c` | `.smc/.b` workspace paths, recursive file scan, `FileBuffer`, 13-language 4-pillar `ParseBridge`, `BuildRunner` (`posix_spawn` + arena log ring) |
| `pages/` | `pages.h`, `shell_app.c`, `editor_page.c`, `build_page.c`, `console_page.c` | Shell chrome/rail/status bar + 3 dedicated pages: Editor (syntax + 4-tier diagnostic gutter), Build (`.smc/.b` target list + Build/Run/Box), Console (streaming log ring) |
| `nio/` | `semicolon_memory.h`, `semicolon_memory.c` | Single `MemoryArena` backed by `re`'s `MemoryPool` |
| `test/` | `semicolon_test.c` | Single-file automated test suite verifying `.smc/.b/graph.json`, 4-pillar indexing, headless page rendering, and end-to-end `b graph build` |

## Controls

- `F1` / `F2` / `F3`: Switch between Editor, Build (`.smc/.b`), and Console pages.
- `Tab`: Toggle focus between the left file rail and Editor.
- `Ctrl-L`: Toggle file rail visibility.
- `Ctrl-S`: Save active file and re-sync `.smc/.b/graph.json`.
- `Ctrl-B` / `Ctrl-R`: Build or run the selected target via `b` (blocked when Tier 1 compile errors exist).
- `Ctrl-Q`: Quit cleanly.

## Scope and Limitations

- **`.smc/.b` build territory**: Semicolon writes `.smc/.b/graph.json` and `.smc/compile_commands.json` automatically from `ParseProjectIndex`; `b graph` auto-discovers `.smc/.b/graph.json` and keeps `objects/`, `meta/`, and `out/` inside `.smc/.b/`.
- **Non-interactive build console**: Child stdin is `/dev/null`; interactive PTY debugging is not implemented yet.
- **macOS arm64 verified**: Built and tested with `clang -std=gnu23 -Wall -Wextra` on Apple Silicon macOS.
