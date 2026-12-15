# Fast IDE — API reference

Fast IDE exposes its Rust core to the Qt/C++ UI through CxxQt `qobject`s in the
`python_ide` namespace. Every entry point below is a `#[qinvokable]` (callable
from C++/QML) or a `#[qsignal]` (emitted to the UI) unless noted.

## Placeholders used in build/run commands

Language manifests define `buildCommand` and `runCommand` strings that the IDE
expands before executing:

| Placeholder | Meaning |
|---|---|
| `{file}` | Full path of the open file |
| `{dir}` | Directory containing the file |
| `{base}` | File name without extension |
| `{name}` | File name with extension |
| `{ext}` | File extension |
| `{project}` | Project root, or the file's directory if no project is open |
| `{interpreter}` | Configured interpreter for the language |

Example (C): `cc -std=c17 -g -O2 -Wall {file} -o {dir}/{base}`

---

## PluginHost — languages, themes, paths

Exposed to C++ as `python_ide::PluginHost`.

### `languages(project_root) -> QString`

Returns the full language table as JSON:

```json
{
  "languages": [ { "id": "...", … }, … ],
  "directories": [ "~/.config/fast-ide/plugins", "<root>/.fast-ide/plugins" ],
  "errors": [ "…" ]
}
```

Built-ins come first; a plugin with the same `id` replaces a built-in. Plugins
are searched in the user plugin folder and (optionally) `<project>/.fast-ide/plugins`.
Shared libraries (`.so`/`.dll`/`.dylib` by OS) load last so a native plugin
wins over a manifest with the same id.

`languages()` does **not** load project-local plugins (untrusted by default).
Use `languages_gated(project_root, allowed)` where `allowed` is a JSON array
of bare file names the user has approved (hash-pinned by the caller); only
those project files load, plus everything in the user folder.

### `palettes(project_root, allowed) -> QString`

Returns designer palettes as JSON: `{"palettes": [{"id", "languages",
"items": [{"id","label","icon","category","template","generator",
"wrapSelection","fields": [{"name","kind","prompt","default"}]}],
"file"}], "errors": [...]}` from `*.palette.json` manifests and native
`fastide_plugin_info()` `paletteItems`. Items are validated/sanitized
(template ≤ 8000 chars, field kinds `text|url|number|file`); `generator:
"table"` builds a GFM table from `rows`/`cols`. `allowed` gates project-local
files exactly like `languages_gated`.

### `expand(command, file, project_root, interpreter) -> QString`

Replaces the placeholders above in a build or run command.

### `themes(project_root) -> QString`

Returns the theme table as JSON:

```json
{
  "themes": [ { "id": "dark", … }, { "id": "light", … }, … ],
  "directories": [ "~/.config/fast-ide/themes", "<root>/.fast-ide/themes" ],
  "errors": [ "…" ]
}
```

Built-in themes are `dark` and `light`. User themes (dropped into the themes
folder) replace built-ins with the same `id`; missing colours fall back to the
matching built-in (dark or light).

### `save_theme(theme_json) -> QString`

Persists a theme object (must include `id`) to the user themes folder as
`<safe-id>.json` and returns the written path. Returns an empty string on
failure.

### `user_theme_dir() -> QString` / `user_plugin_dir() -> QString`

Return the absolute folders where the user drops theme and plugin files.

---

## LspClient — language server protocol

Exposed to C++ as `python_ide::LspClient` (runs on its own Qt thread). One
server at a time; starting a new server stops the previous one.

### Methods

| Method | Description |
|---|---|
| `start(server, root)` | Launch an LSP server (`server` is a command line split on whitespace) rooted at `root`. Sends `initialize` with textDocument/workspace capabilities. |
| `stop()` | Send `shutdown` + `exit`, kill the process, clear state. |
| `open_file(path, text)` | `textDocument/didOpen` (version 1, language id from extension). |
| `change_file(path, text)` | `textDocument/didChange`, incrementing the file version. |
| `close_file(path)` | `textDocument/didClose`. |
| `goto_definition(path, line, character)` | `textDocument/definition`; result emitted via `definition_result`. |
| `find_references(path, line, character)` | `textDocument/references` (`includeDeclaration: true`); result via `references_result`. |
| `hover(path, line, character)` | `textDocument/hover`; result via `hover_result`. |
| `completion(path, line, character)` | `textDocument/completion`; result via `completion_result`. Capabilities advertise `snippetSupport: false`, so servers return plain `insertText`. |
| `rename(path, line, character, new_name)` | `textDocument/rename`; result via `rename_result` (WorkspaceEdit JSON). |

Requests made before `initialize` completes are queued and flushed in order.

### Signals

| Signal | Payload | Description |
|---|---|---|
| `diagnostics` | `path`, `diagnostics` (JSON array string) | `textDocument/publishDiagnostics` |
| `definition_result` | `locations` (JSON array string) | Response to `goto_definition` |
| `references_result` | `locations` (JSON array string) | Response to `find_references` |
| `hover_result` | `contents` (raw JSON string) | Response to `hover` |
| `completion_result` | `items` (raw JSON string) | Response to `completion` |
| `rename_result` | `edit` (WorkspaceEdit JSON string) | Response to `rename` |
| `server_message` | `text` | `window/showMessage`, stderr lines, start failures |
| `exited` | `code` (int) | Server process exit code |

### Language id from extension

`py`/`pyi` → `python`; `c` → `c`; `cpp`/`cc`/`cxx`/`hpp`/`hh`/`hxx`/`h` → `cpp`;
`rs` → `rust`; everything else → `plaintext`.

---

## Settings — user and project config

Exposed to C++ as `python_ide::Settings`.

| Method | Description |
|---|---|
| `load() -> QString` | Whole user settings document as JSON text (empty when missing). |
| `save(json) -> bool` | Write the settings document to `~/.config/fast-ide/settings.json`. |
| `path() -> QString` | Absolute path of the settings file. |
| `project_load(root) -> QString` | Project config `<root>/.fast-ide/project.json` as JSON text (empty when missing). |
| `project_save(root, json) -> bool` | Write project config. |
| `project_path(root) -> QString` | Absolute path of the project config file. |

---

## ToolRunner — external tools

Exposed to C++ as `python_ide::ToolRunner` (runs on its own Qt thread).

| Method | Description |
|---|---|
| `run(program, args, cwd)` | Spawn `program` with `args` (newline-split) in `cwd`; pipes stdout/stderr. |

### Signals

| Signal | Payload | Description |
|---|---|---|
| `output` | `line` (string) | One line of stdout/stderr |
| `finished` | `code` (int) | Process exit code (`-1` on spawn failure) |

Typical use: run `ruff`, `pyright`, `clang-tidy` etc. for the problems panel.
