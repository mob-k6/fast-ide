# Fast IDE — marketplace index reference

A marketplace index is a single JSON **array** of entries. Point Fast IDE at it
via **Tools → Plugin Marketplace → Index URL** (persisted as `marketplaceIndex`).
GitHub raw files and release assets work well; only `https://` download URLs are
accepted.

## Example

See `marketplace/index.json` in this repository for a working example (a theme
and a Zig language manifest).

## Entry fields

| Field | Required | Meaning |
|---|---|---|
| `name` | yes | Display name |
| `kind` | yes | `json` = language manifest → `~/.config/fast-ide/plugins/`; `theme` = theme JSON → `~/.config/fast-ide/themes/`; `so` = native shared library → plugins folder |
| `file` | recommended | Target file name (sanitized to a bare file name on install) |
| `url` | if no `payload` | HTTPS download URL |
| `payload` | if no `url` | Manifest/theme JSON inlined in the index (offline install) |
| `sha256` | recommended | Hex SHA-256 of the exact bytes installed; mismatch aborts the install |
| `version`, `author`, `license`, `description`, `size` | no | Shown in the marketplace detail pane |

Exactly one of `url` or `payload` must be provided.

## Publishing a new entry

1. Compute the checksum: `sha256sum your-file.json`
2. Add an entry above with `url` (release asset), `sha256`, `version`, `author`, `license`.
3. Language manifests must contain at least `{"id": "...", "extensions": [...]}` —
   those are the fields the loader requires. Theme entries need `{"id": "..."}`
   plus any `ui`/`editor` colours (missing colours fall back to built-in dark/light).
4. Bump `version` to ship an update; reinstalling overwrites the old file.

## Trust model — read this

- `so` entries are **native code running inside the IDE with your user
  permissions**. Fast IDE always asks for explicit confirmation before installing
  one, and there is no sandbox. Only install `.so` plugins you trust; `sha256`
  proves the bytes match the index, not that the author is honest.
- Language-manifest (`json`) and theme entries only add highlighting/build
  commands and colours, but a malicious build/run command still executes when
  *you* run a file. Review entries before installing.
- Installed plugins can be removed any time from the plugins/themes folders
  (`~/.config/fast-ide/plugins/`, `~/.config/fast-ide/themes/`). Disabling a
  `.so` requires an IDE restart.

## See also

- [API reference](./api.md) — `PluginHost`, `LspClient`, `Settings`, `ToolRunner`
- [Plugin development](./plugins.md) — manifests, `.so` plugins, themes
