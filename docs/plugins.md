# Fast IDE — plugin development

Fast IDE supports two kinds of plugins:

1. **JSON language manifests** — add syntax highlighting, comment rules, keywords,
   builtins, and build/run commands for a language. No compilation needed.
2. **Native shared libraries (`*.so`)** — export a C function that returns
   language definitions as JSON. Runs inside the IDE with your user permissions.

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

## 2. Native shared-library plugin (`.so`)

Compile a C/C++/Rust library that exports `fastide_languages_json()`:

```c
/* plugins/example.c */
const char *fastide_languages_json(void)
{
    return "[{"
           "\"id\":\"zig\",\"name\":\"Zig\","
           "\"extensions\":[\"zig\"],"
           "\"commentPrefix\":\"//\","
           "\"blockCommentStart\":\"\",\"blockCommentEnd\":\"\","
           "\"keywords\":[\"fn\",\"pub\",\"struct\"],"
           "\"builtins\":[\"@import\"],"
           "\"buildCommand\":\"zig build-exe {file} -o {dir}/{base}\","
           "\"runCommand\":\"{dir}/{base}\""
           "}]";
}
```

Build:

```bash
cc -shared -fPIC -o libzig.so plugins/example.c
```

Install:

```bash
cp libzig.so ~/.config/fast-ide/plugins/
```

Then restart Fast IDE (native `.so` plugins stay loaded for the process
lifetime; there is no hot reload — reload = restart). The IDE calls
`fastide_languages_json()`, which may return:

- a JSON **array** of language objects, or
- a JSON **object** `{ "languages": [ … ] }`, or
- a single language **object** (wrapped automatically).

The same validation rules as manifests apply (`id` and `extensions` required).

### Example in this repo

`plugins/rust_language.c` adds the Rust language and is built by CMake as
`fastide-plugin-rust`. It demonstrates the exact contract above.

---

## 3. Themes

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

## 4. Marketplace index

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
| `kind` | yes | `json` = manifest → plugins folder; `theme` → themes folder; `so` = native library → plugins folder |
| `file` | recommended | Target file name (sanitized to a bare file name on install) |
| `url` | if no `payload` | HTTPS download URL |
| `payload` | if no `url` | Manifest/theme JSON inlined (offline install) |
| `sha256` | recommended | Hex SHA-256 of installed bytes; mismatch aborts |
| `version`, `author`, `license`, `description`, `size` | no | Shown in the detail pane |

### Publishing a new entry

1. Compute the checksum: `sha256sum your-file.json`
2. Add an entry with `url` (release asset), `sha256`, `version`, `author`, `license`.
3. Language manifests need at least `{"id": "...", "extensions": [...]}`.
   Themes need `{"id": "..."}` plus optional `ui`/`editor` colours.
4. Bump `version` to ship an update; reinstalling overwrites the old file.

### Trust model

- `so` entries are **native code running inside the IDE with your user
  permissions**. Fast IDE asks for explicit confirmation before installing one;
  there is no sandbox. Only install `.so` plugins you trust — `sha256` proves
  the bytes match the index, not that the author is honest.
- `json` language manifests and themes only add colours/build commands, but a
  malicious `buildCommand`/`runCommand` still executes when *you* run a file.
- Installed plugins can be removed anytime from
  `~/.config/fast-ide/plugins/` and `~/.config/fast-ide/themes/`. Disabling a
  `.so` requires an IDE restart.
