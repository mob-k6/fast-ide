# Fast IDE — plugin development

Fast IDE supports two kinds of plugins:

1. **JSON language manifests** — add syntax highlighting, comment rules, keywords,
   builtins, and build/run commands for a language. No compilation needed.
2. **Palette manifests (`*.palette.json`)** — data-only designer palettes for
   `.md`/`.mdx` (and any language): the Designer dock renders the declared
   items; clicking or dragging one prompts for its fields and inserts the
   expanded template. Same file works on every platform/architecture.
3. **Native shared libraries (`*.so` / `*.dll` / `*.dylib`)** — export C
   functions returning language/palette JSON (see the SDK below). Runs
   inside the IDE with your user permissions.

Both live in the user plugin folder `~/.config/fast-ide/plugins/` (and, per
project, `<project>/.fast-ide/plugins/`). Themes live alongside in
`~/.config/fast-ide/themes/`.

---

## 1. JSON language manifest

Create `~/.config/fast-ide/plugins/<id>.json`:

```json
{
  "id": "zig",
  "name": "Zig",
  "extensions": ["zig"],
  "commentPrefix": "//",
  "blockCommentStart": "",
  "blockCommentEnd": "",
  "keywords": ["fn", "pub", "struct", "enum", "defer", "errdefer", "comptime"],
  "builtins": ["@import", "@panic", "@print"],
  "buildCommand": "zig build-exe {file} -o {dir}/{base}",
  "runCommand": "{dir}/{base}",
  "plugin": true
}
```

| Field | Required | Meaning |
|---|---|---|
| `id` | yes | Stable language identifier |
| `name` | yes | Display name |
| `extensions` | yes | File extensions (without dot) |
| `commentPrefix` | no | Single-line comment prefix (e.g. `//`, `#`) |
| `blockCommentStart` / `blockCommentEnd` | no | Block comment delimiters |
| `keywords` / `builtins` | no | Highlighting word lists |
| `buildCommand` | no | Command with placeholders; empty = no build |
| `runCommand` | no | Command with placeholders; empty = no run |
| `plugin` | no | Set `true` to mark it as a plugin (loader adds it automatically) |

Placeholders: `{file}` `{dir}` `{base}` `{name}` `{ext}` `{project}` `{interpreter}`.

A manifest must have a non-empty `id` and at least one `extension`, otherwise it
is reported as an error and skipped (never fatal). Bad JSON in one file does not
break other plugins.

### Reload

JSON manifests are read on every `languages()` call, so adding or editing a
manifest takes effect on the next language reload (Tools → Languages & Plugins →
Reload, or reopen the IDE).

---

## 2. Palette plugin (`*.palette.json`)

Create `~/.config/fast-ide/plugins/<id>.palette.json` (the suffix is what
marks it as a palette, not a language):

```json
{
  "id": "my-designer",
  "palette": {
    "languages": ["markdown", "mdx"],
    "items": [
      { "id": "h2", "label": "Heading 2", "icon": "format-heading", "category": "Text",
        "template": "## {{text}}\n\n",
        "fields": [{ "name": "text", "kind": "text", "prompt": "Heading text", "default": "Heading" }] },
      { "id": "bold", "label": "Bold", "icon": "format-text-bold", "category": "Text",
        "template": "**{{selection}}**", "wrapSelection": true,
        "fields": [{ "name": "selection", "kind": "text", "prompt": "Text", "default": "text" }] },
      { "id": "table", "label": "Table", "icon": "format-table", "category": "Lists & tables",
        "template": "", "generator": "table",
        "fields": [
          { "name": "rows", "kind": "number", "prompt": "Rows", "default": "3" },
          { "name": "cols", "kind": "number", "prompt": "Columns", "default": "3" }
        ] }
    ]
  }
}
```

- `{{selection}}` is the editor selection (wrapped when `wrapSelection`), or a
  prompt when nothing is selected. Other `{{name}}` tokens prompt per `fields`:
  `text`, `url`, `number`, and `file` (returns a path relative to the edited
  file). The first filled token is selected after insertion for overtyping.
- `generator: "table"` builds a GFM table from the `rows`/`cols` number fields.
- Items are click-to-insert or draggable onto the editor (fields prompt at
  the drop point). Dropping image/Markdown files onto a `.md` editor inserts
  `![alt](path)` / `[name](path)` references.
- The built-in example palette lives in `plugins/markdown-designer/` in the
  repo. Palette manifests are data only — templates are inserted as text and
  can never execute code.

---

## 3. Native shared-library plugin (`.so` / `.dll` / `.dylib`)

Build against the portable SDK (`plugins/sdk/fastide_plugin.h`) — pure C ABI,
no Qt/Rust types across the boundary — and let CMake name the artifact per
platform/architecture:

```cmake
include(${CMAKE_SOURCE_DIR}/cmake/FastIdePlugin.cmake)
fastide_add_plugin(my-plugin SOURCES my_plugin.c)
# Linux: libmy-plugin.so   Windows: my-plugin.dll   macOS: libmy-plugin.dylib
```

The same source builds for every OS/architecture; only the artifact differs.
Export the API v2 entry point (preferred):

```c
#include "fastide_plugin.h"

const char *fastide_plugin_info(void)
{
    return "{\"apiVersion\":2,\"id\":\"zig\",\"permissions\":[],"
           "\"languages\":[{\"id\":\"zig\",\"name\":\"Zig\",\"extensions\":[\"zig\"],"
           "\"commentPrefix\":\"//\",\"keywords\":[\"fn\",\"pub\"],"
           "\"buildCommand\":\"zig build-exe {file} -o {dir}/{base}\","
           "\"runCommand\":\"{dir}/{base}\"}]}";
}
```

`info` may also carry `paletteItems` (+ `paletteLanguages`) or a nested
`palette` object, contributing Designer items like a palette manifest.
`apiVersion` above 2 is rejected by this host. The legacy v1 export
`fastide_languages_json()` (array, single object, or `{"languages":[...]}` —
same validation: `id` + `extensions` required) is still supported.

Returned strings are copied by the host immediately (max 1 MiB), so static
storage is fine. Install by copying the artifact for your platform into
`~/.config/fast-ide/plugins/` and restarting (native plugins stay loaded
for the process lifetime; reload = restart).

### Example in this repo

`plugins/rust_language.c` adds the Rust language via the SDK and is built by
CMake as `fastide-plugin-rust` for every platform/architecture in CI.

---

## 4. Themes

A theme is a JSON file in `~/.config/fast-ide/themes/`:

```json
{
  "id": "solarized",
  "name": "Solarized",
  "dark": true,
  "ui": { "background": "#073642", "foreground": "#93a1a1", "accent": "#268bd2" },
  "editor": { "background": "#073642", "text": "#93a1a1", "keyword": "#859900" }
}
```

`id` is required (defaults to the file stem). Missing colours fall back to the
built-in `dark` or `light` theme based on the `dark` flag. Use
`PluginHost.save_theme()` to persist a theme edited in the UI.

---

## 5. Marketplace index

A marketplace index is a JSON **array** of entries. Point Fast IDE at it via
Tools → Plugin Marketplace → Index URL (stored as `marketplaceIndex`). Only
`https://` URLs are accepted.

```json
[
  {
    "name": "Zig",
    "kind": "json",
    "version": "1.0",
    "author": "Fast IDE contributors",
    "license": "MIT",
    "description": "Zig language support.",
    "file": "zig.json",
    "payload": "{\"id\":\"zig\",…}",
    "sha256": "<hex>"
  }
]
```

| Field | Required | Meaning |
|---|---|---|
| `name` | yes | Display name |
| `kind` | yes | `json` = manifest/palette → plugins folder; `theme` → themes folder; `so`/`dll`/`dylib` = native library → plugins folder |
| `file` | recommended | Target file name (sanitized to a bare file name on install) |
| `url` | if no `payload` | HTTPS download URL |
| `payload` | if no `url` | Manifest/theme/palette JSON inlined (offline install) |
| `sha256` | for native: **required**; else recommended | Hex SHA-256 of installed bytes; mismatch aborts. Native installs without one are refused |
| `artifacts` | no | Per-platform builds (see below); overrides top-level `file`/`url`/`payload`/`sha256`/`kind` |
| `version`, `author`, `license`, `description`, `size` | no | Shown in the detail pane |

Per-architecture native builds use `artifacts` — the installer picks the
entry matching the host OS/architecture and refuses others:

```json
{
  "name": "Rust language (native example)", "kind": "so", "version": "1.0",
  "artifacts": [
    { "os": "linux", "arch": "x86_64", "file": "libfastide-plugin-rust.so",
      "url": "https://…/fastide-plugin-rust-v1.0-x86_64.so", "sha256": "…" },
    { "os": "windows", "arch": "x86_64", "file": "fastide-plugin-rust.dll",
      "url": "https://…/fastide-plugin-rust-v1.0-x86_64.dll", "sha256": "…" }
  ]
}
```

### Publishing a new entry

1. Compute checksums: `sha256sum your-file.json` (per artifact for native).
2. Add an entry with `url` (release asset), `sha256`, `version`, `author`, `license`.
3. Language manifests need at least `{"id": "...", "extensions": [...]}`;
   palette files end in `.palette.json`; themes need `{"id": "..."}`.
4. Bump `version` to ship an update; reinstalling overwrites the old file.

### Trust model

- **Project plugins are never auto-loaded.** Plugins shipped inside a cloned
  project (`.fast-ide/plugins/`) load only after a one-time trust prompt that
  lists each file and its SHA-256; the decision is hash-pinned in settings,
  and any change re-prompts. Declined plugins are skipped (the IDE keeps
  running; see Tools → Languages & Plugins). Plugins in your *user* folder
  are your own doing and load as before.
- Native entries are **native code running inside the IDE with your user
  permissions**. Fast IDE asks for explicit confirmation before installing
  one and requires a matching SHA-256; there is no sandbox for in-process
  code — only install native plugins you trust. `sha256` proves the bytes
  match the index, not that the author is honest. (Data-only JSON/palette
  plugins are sandboxed by design: the host only inserts their templates as
  text.)
- `json` language manifests and themes only add colours/build commands, but a
  malicious `buildCommand`/`runCommand` still executes when *you* run a file.
- Installed plugins can be removed anytime from
  `~/.config/fast-ide/plugins/` and `~/.config/fast-ide/themes/`. Disabling a
  native plugin requires an IDE restart.
- A signed marketplace index and an out-of-process (WebAssembly) plugin
  host are planned future hardening; neither exists in this version.
