# semicolon

R6 lightweight IDE and dogfooding shell for Vexgraph: project explorer, tabbed editor, C23 lexical highlighting, Markdown preview, and an integrated `b` run console.

```bash
./semicolon --root /path/to/project
sh install-command.sh   # links `smc` and `semicolon` into ~/.local/bin
./semicolon icons       # print supported filename icon catalog
```

## About

Semicolon connects Vexgraph's focused libraries into one project workspace without reimplementing them. It composes `re` and `vexspoke` (R2), `determinant` (R3 terminal panels, surface diffing, Markdown view, scroll glide), and `language` (R3 `C23Lexer` / `C23Highlights`), while invoking `b` as an external child process to build and run targets.

## Features

- **Project explorer**: Collapsible 50-cell resizable file rail (persisted custom width, left-edge grip when collapsed), pinned project header, `.gitignore`-aware orange coloring, Nerd Font icons, and pointer-targeted scrolling via Determinant's `TerminalScrollGlide`.
- **Tabbed editor (`src/main/tui-main.c`)**: Switchable closable tabs, click-to-place caret, 64-snapshot undo/redo (`Ctrl-Z`/`Ctrl-Y`), idle auto-save after 1 second (`Ctrl-C` saves and quits), and live C23 lexical highlighting for `.c`/`.h` files via `src/editor/semicolon_syntax.{h,c}`.
- **Markdown preview**: Toggleable Code/Preview modes with customizable accent (`SEMICOLON_ACCENT=#RRGGBB` or `--accent`), severity-colored callouts, aligned tables, and one-click fenced-block/link copying via `re`'s native clipboard bridge.
- **Integrated Run console**: Detects runnable files (`.c`/`.m` with `main`, plus supported scripts), routes workspace `tests/` C files through `tools/b run <absolute-source>` and external files through standalone `b`, and streams output into a dedicated 10,000-line scrollable console tab showing the exact exit code or signal.
- **v2 layout preview**: Run `smc2` to inspect the modular Determinant panel/anchor layout (`FileTree`, `CodeCanvas`, `BottomPart`, `MainPanel`) without replacing `smc`.

## Integration status

| Layer | Working in Semicolon | Planned |
| :--- | :--- | :--- |
| `re` + `vexspoke` (R2) | Native memory, clipboard, and CPU primitives | Live storage residency / reload |
| `determinant` (R3) | Panels, surface diffing, Markdown view, scroll glide | Full editor widgets and visual parity |
| `language` (R3) | Static `C23Lexer` + `C23Highlights` for `.c`/`.h` | Generic registry, inlays, parser, LSP |
| `hotcwap`, `graphvex`, `darling`, `harness`, `primeagen` | Invoked only via external `b` builds | Supervised reload, GUI, optional agent workflow |

## Build and test

The launcher (`./semicolon` or `smc`) builds automatically on first run. Pass `--root PATH`, `--file PATH`, or `--dump WxH` for non-interactive frame inspection. Standalone builds can set `SEMICOLON_LANGUAGE_SOURCE_DIR` to the `language` repo root.

From the `worktree/` root:

```bash
python3 tests/semicolon/editor/run.py
```

## Future

- Promote the `smc2` modular Determinant layout once accepted.
- Add text selection, incremental syntax analysis, persistent theme settings, inlay hints, diagnostics, and LSP integration.
- Build the graphical UI composed over `darling` and `graphvex`.

## Scope and Limitations

- **Basic editor only**: No text selection yet; undo/redo is capped at 64 snapshots; C23 coloring is lexical heuristics only (not a parser or symbol resolver) and refreshes whole documents synchronously.
- **Non-interactive run console**: Child stdin is `/dev/null`; no full terminal emulation or background job manager.
- **Staged saves only**: Uses staged file replacement and conflict checks, not a crash-durable recovery journal.
- **macOS arm64 only**: Proven under strict C23, ASan/UBSan, and scripted PTY tests on Apple Silicon macOS; physical terminal appearance and other OSes are unproven.
