# Markdown Designer plugin

A data-only palette plugin for `.md`, `.markdown` and `.mdx` files. It ships
no code: the IDE's Designer dock (`Ctrl+Alt+D`, or the **Design** breadcrumb
button on Markdown tabs) renders the items declared in
`markdown-designer.palette.json` and inserts the expanded templates into the
editor.

Install it by copying the `.palette.json` file into
`~/.config/fast-ide/plugins/` (or `<project>/.fast-ide/plugins/` after
trusting the project), or from the marketplace. Because it is plain data it
works identically on Linux, Windows and macOS, any architecture.

## Writing your own palette items

Each item may use `{{field}}` placeholders (prompted before insertion) and
`{{selection}}` (the current editor selection, or a prompt when empty):

```json
{
  "id": "my-item", "label": "My item", "icon": "format-heading",
  "category": "Text", "template": "## {{text}}\n\n", "wrapSelection": false,
  "fields": [{ "name": "text", "kind": "text", "prompt": "Heading text", "default": "Heading" }]
}
```

Field kinds: `text`, `url`, `number`, `file` (file returns a path relative to
the edited file). `generator: "table"` builds a GFM table from `rows`/`cols`
number fields instead of using `template`. Items can also be dragged from the
palette onto the editor; dropping image/Markdown files onto the editor
inserts `![alt](path)` / `[name](path)` references.
