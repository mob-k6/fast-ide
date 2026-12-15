# Fast IDE — overview

Fast IDE is a lightweight desktop IDE: a Qt6/C++ frontend with a Rust core
(glued with [CxxQt](https://github.com/KDAB/cxx-qt)). It ships with built-in
language support for Python, C, C++, Markdown and MDX, a dark/light theme
system, an LSP client, an external tool runner, user settings, project
configuration, and a plugin marketplace.

## Tech stack

| Layer | Technology |
|---|---|
| UI | Qt6 (Widgets) via C++ |
| Core | Rust static library, exposed to Qt through CxxQt |
| Build | CMake + Cargo |
| Languages | Python, C, C++, Markdown, MDX (built-in); more via plugins |
| LSP | Raw JSON-RPC 2.0 client over stdio (rust-analyzer, pyright, clangd, …) |
| Plugins | JSON language manifests and native `*.so` shared libraries (`dlopen`) |

## Repository layout

```
cpp/           Qt/C++ frontend (MainWindow, CodeEditor, themes, dialogs…)
rust/          Rust core (PluginHost, LspClient, Settings, ToolRunner)
plugins/       Example shared-library plugin (rust_language.c)
marketplace/   Marketplace index (index.json) + publishing guide
docs/          This documentation
assets/        App icon, .desktop file, Qt resources
build/         CMake build output (gitignored)
rust/target/   Cargo build output (gitignored)
```

## Build and run

Requirements: Qt6 (Core, Gui, Widgets, Network), a C++17 compiler, Rust and
Cargo, CMake ≥ 3.24.

```bash
# Configure and build
cmake -S . -B build
cmake --build build

# Run (from the project root so resources resolve)
./build/fast-ide

# Run the bridge test
cd build && ctest
```

The build compiles the Rust crate as a static library (`ide_qt`) and links it
into the `fast-ide` executable. It also builds the example plugin as
`fastide-plugin-rust` (`plugins/rust_language.c`).

## Configuration locations

Fast IDE follows the XDG base directory specification:

- User settings: `~/.config/fast-ide/settings.json`
- User plugins: `~/.config/fast-ide/plugins/`
- User themes: `~/.config/fast-ide/themes/`
- Per-project config: `<project>/.fast-ide/project.json`

Override `XDG_CONFIG_HOME` or `HOME` to relocate these.
