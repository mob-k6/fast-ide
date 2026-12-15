<p align="center">
  <img src="assets/fast-ide.svg" width="96" alt="Fast IDE logo">
</p>

<h1 align="center">Fast IDE</h1>

<p align="center">
  <strong>A lightweight, easy-to-use alternative to VS Code for programming and development.</strong><br>
  Versatile across Python, C, C++, Rust, Markdown/MDX and more — fast to start, light on resources, focused on your code.
</p>

<p align="center">
  <a href="https://github.com/mob-k6/fast-ide/releases/latest"><img src="https://img.shields.io/github/v/release/mob-k6/fast-ide?label=release&color=blue" alt="Latest release"></a>
  <a href="https://github.com/mob-k6/fast-ide/releases"><img src="https://img.shields.io/github/downloads/mob-k6/fast-ide/total?label=downloads&color=blue" alt="Downloads"></a>
  <a href="LICENSE"><img src="https://img.shields.io/github/license/mob-k6/fast-ide?label=license&color=blue" alt="License"></a>
  <img src="https://img.shields.io/badge/platform-Linux%20%7C%20Windows-blue" alt="Platform: Linux and Windows">
</p>

<p align="center">
  <a href="https://github.com/mob-k6/fast-ide/releases/latest"><strong>Download Fast IDE</strong></a>
  &nbsp;·&nbsp;
  <a href="https://mob-k6.github.io/fast-ide/">Documentation</a>
  &nbsp;·&nbsp;
  <a href="https://github.com/mob-k6/fast-ide/issues">Report an issue</a>
</p>

<p align="center">
  <img src="images/main-window.png" width="900" alt="Fast IDE editing a Python file">
</p>

## Why Fast IDE?

- **Lightweight** — no installer bloat, no account, no telemetry. Download one file (AppImage on Linux, a zip on Windows) and run it.
- **Familiar** — Explorer, editor tabs, integrated terminal, Output/Problems panels, status bar, command palette, and the shortcuts you already know from VS Code.
- **Versatile** — first-class Python, C, C++, Rust, Markdown and MDX out of the box, with language servers for completions, hover, go-to-definition, references, rename and diagnostics.
- **Extensible** — themes, language plugins, a plugin marketplace, and a graphical Markdown designer palette, all optional and user-controlled.

## Features

| Area | What you get |
|---|---|
| Editing | Syntax highlighting, folding, find & replace, go-to-line, bracket matching, word wrap, macros (record/playback) |
| Code intelligence | Autocompletion with `Ctrl+Space`, hover tooltips, Go to Definition (`F12`), Find References (`Shift+F12`), Rename (`F2`), inline diagnostics |
| Running code | Run (`F5`) and Build (`Ctrl+Shift+B`), run with arguments, stop, integrated terminal (`Ctrl+``) and Python console (`Ctrl+Shift+K`) |
| Python tools | Ruff lint/format, Pyright type-check, interpreter picker in the status bar |
| Markdown & MDX | Live preview (`Ctrl+Shift+V`) and a **Designer palette** (`Ctrl+Alt+D`): headings, lists, tables, code blocks, callouts and MDX components — click or drag items into your document |
| Themes & plugins | Built-in dark/light themes plus custom themes, a plugin marketplace, and per-project trust prompts for project-shipped plugins |

## Installation

### 1. Download the right file

Get the latest build from [GitHub Releases](https://github.com/mob-k6/fast-ide/releases/latest) and pick your system:

| Your system | File to download |
|---|---|
| Linux (Intel/AMD, most PCs) | `fast-ide-v…-x86_64.AppImage` |
| Linux (ARM — Raspberry Pi, ARM laptops/VMs) | `fast-ide-v…-aarch64.AppImage` |
| Windows (Intel/AMD) | `fast-ide-v…-x86_64-win.zip` |
| Windows (ARM64) | `fast-ide-v…-aarch64-win.zip` |

Not sure about your architecture? On Linux run `uname -m` in a terminal (`x86_64` or `aarch64`). On Windows check **Settings → System → About → System type**.

### 2. Linux (AppImage)

```bash
chmod +x fast-ide-v…-x86_64.AppImage
./fast-ide-v…-x86_64.AppImage
```

No installation and no administrator rights needed. If it refuses to start because FUSE is unavailable, run it extracted instead:

```bash
./fast-ide-v…-x86_64.AppImage --appimage-extract-and-run
```

### 3. Windows

1. Unzip the downloaded file.
2. Run `fast-ide.exe` inside the extracted folder.
3. If Windows SmartScreen warns about an unknown publisher, choose **More info → Run anyway**.

### 4. First launch

- **File → Open File** for a single file, or **File → Open Folder** for a whole project.
- The first time you open Python, C/C++ or Rust code, Fast IDE downloads the matching language server automatically (internet connection required once). Watch the **LSP** indicator in the status bar — blue means it's running.
- Click the interpreter name in the status bar to choose your Python environment.

### Build from source (optional)

If you prefer building it yourself you need Qt 6, a C++17 compiler, Rust and CMake ≥ 3.24:

```bash
cmake -S . -B build
cmake --build build
./build/fast-ide        # Windows: .\build\Release\fast-ide.exe
```

## Quick start

| I want to… | How |
|---|---|
| Get code suggestions | Press `Ctrl+Space` (or `Ctrl+J`) in the editor |
| See what something does | Hover the mouse over it for a moment |
| Jump to a definition | Click the symbol, press `F12` |
| Run my program | Press `F5` (build first with `Ctrl+Shift+B` for compiled languages) |
| Open a terminal | Ctrl + ` (the backtick key) |
| Preview Markdown | Open a `.md`/`.mdx` file and press `Ctrl+Shift+V` |
| Design Markdown visually | Press `Ctrl+Alt+D` and click or drag palette items into the document |
| Record a macro | `Ctrl+Alt+M`, type your edits, press it again to save; replay from **Edit → Play Macro** |
| Find anything | `Ctrl+F` in a file, `Ctrl+Shift+F` across the project, `Ctrl+Shift+P` for the command palette |

## Plugins, themes & the Markdown Designer

- **Marketplace:** open **Tools → Plugin Marketplace**, set the Index URL to
  `https://raw.githubusercontent.com/mob-k6/fast-ide/master/marketplace/index.json`,
  then install themes and plugins with one click.
- **Markdown Designer** is in the marketplace: install it, open a `.md`/`.mdx`
  file, and press `Ctrl+Alt+D`. Drag headings, tables, code blocks or MDX
  components straight into your document — or drag image files in and get
  proper `![alt](path)` references.
- **Safety:** plugins shipped *inside a project folder* never load silently.
  Fast IDE asks you to trust them first (showing each file's hash), and
  marketplace native plugins require a checksum. Nothing runs without your say-so.
- **Writing your own:** the [plugin guide](https://mob-k6.github.io/fast-ide/plugins.html)
  explains language and palette manifests in a few minutes — no compiling needed for most plugins.

## Help & reporting issues

Found a bug, or missing a feature? Please [open an issue](https://github.com/mob-k6/fast-ide/issues/new) — bug reports and feature requests are both welcome.

To help us fix it fast, please include:

1. **Version** — the release tag (e.g. `v0.1.10`) shown on the download page, or Help → About.
2. **Your system** — Linux or Windows, and x86_64 or ARM64.
3. **Steps to reproduce** — what you clicked/typed, and what you expected vs. what happened.
4. **A screenshot or short recording** if it's visual.
5. **Relevant output** — copy the lines from the Output panel at the bottom of the window (look for `[lsp]` lines for language-server problems), and a small code snippet that triggers the issue when relevant.

Please remove passwords, tokens and personal paths from anything you attach.

### Quick troubleshooting

- **Language features (hover/completion) stay empty?** Check that the status-bar **LSP** label is blue, give the server a few seconds after opening a file, and look at the Output panel for `[lsp]` errors. You can also reinstall the server from **Tools → Install LSP Server for Current Language**.
- **The AppImage won't start?** Make sure the file matches your architecture (see Installation) and try `--appimage-extract-and-run` as shown above.
- **Everything looks tiny/huge?** Fast IDE follows your system font settings; theme and editor fonts can be adjusted in **Edit → Editor Settings**.

## Documentation

User guides for the [API](https://mob-k6.github.io/fast-ide/api.html), [plugin development](https://mob-k6.github.io/fast-ide/plugins.html) and the [marketplace](https://mob-k6.github.io/fast-ide/marketplace.html) live at [mob-k6.github.io/fast-ide](https://mob-k6.github.io/fast-ide/).

## License

MIT — see [LICENSE](LICENSE). Free for personal and commercial use.
