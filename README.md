# fast-ide

A lightweight, easy-to-use **alternative to VS Code** for programming and development — versatile across Python, C, C++, Rust, Markdown/MDX and more through LSP, themes and an open plugin ecosystem. Fast to start and light on resources, with a Qt6/C++ frontend and Rust core glued with CXX-Qt.

Built-in: Python, C, C++, Markdown, MDX.  
Extensible: JSON language manifests, native `.so` plugins, themes, a plugin marketplace, an LSP client, and an external tool runner.

```
cpp/    Qt/C++ frontend (MainWindow, CodeEditor, themes, dialogs…)
rust/   Rust core (PluginHost, LspClient, Settings, ToolRunner)
plugins/ Example shared-library plugin (rust_language.c)
marketplace/ Marketplace index (index.json) + publishing guide
docs/   Detailed docs (API, plugins, marketplace)
site/   GitHub Pages site source
```

## Build

Requires Qt6 (Core, Gui, Widgets, Network), a C++17 compiler, Rust/Cargo, CMake ≥ 3.24.

```bash
cmake -S . -B build
cmake --build build
./build/fast-ide
```

Run the tests:

```bash
cd build && ctest
```

The Rust crate compiles to a static library (`ide_qt`) and links into `fast-ide`. The example plugin builds as `fastide-plugin-rust` (`plugins/rust_language.c`).

## What's inside

| Part | What it does |
|---|---|
| `PluginHost` (Rust) | Languages, themes, build/run command expansion, user plugin/theme folders |
| `LspClient` (Rust) | stdio LSP client: goto-definition, references, hover, rename, diagnostics |
| `Settings` (Rust) | User settings (`~/.config/fast-ide/settings.json`) + project config (`.fast-ide/project.json`) |
| `ToolRunner` (Rust) | Run linters/formatters (ruff, pyright, clang-tidy…), stream output |
| Qt/C++ | Main window, code editor, syntax highlighter, themes, dialogs, icons |

Configuration follows XDG: `~/.config/fast-ide/{settings.json,plugins/,themes/}` and per-project `.fast-ide/project.json`.

## Plugins (30 seconds)

Add a language with a JSON manifest at `~/.config/fast-ide/plugins/zig.json`:

```json
{
  "id": "zig",
  "name": "Zig",
  "extensions": ["zig"],
  "commentPrefix": "//",
  "buildCommand": "zig build-exe {file} -o {dir}/{base}",
  "runCommand": "{dir}/{base}",
  "plugin": true
}
```

Or drop a compiled `.so` exporting `fastide_languages_json()` into the same folder and restart.

Themes go in `~/.config/fast-ide/themes/`.  
Install from a JSON index via **Tools → Plugin Marketplace → Index URL** (see `marketplace/index.json` for an example).

## Docs

Full API reference, plugin development guide, and marketplace index reference live on GitHub Pages:

https://paranthaman-k6.github.io/fast-ide/

Sources: `docs/*.md` and `site/*.html`.

## Cross-platform builds

GitHub Actions builds on push:

- **Linux** — `cmake` + an `AppImage` (linuxdeploy + Qt plugin)
- **Windows** — `cmake` + MSVC Qt6, zipped `.exe`

Tagged releases publish the AppImage and the Windows zip to the GitHub release.

## License

MIT — see `LICENSE`.
