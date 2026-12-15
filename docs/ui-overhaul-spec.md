# Fast IDE — UI Overhaul Spec (Qt 6 Widgets, no QML)

Status: design/research only. No application code changed by this document.
Target: `cpp/MainWindow.cpp`, `cpp/Theme.{h,cpp}`, `cpp/Themes.cpp`,
`cpp/Dialogs.{h,cpp}`, `cpp/CodeEditor.{h,cpp}`. Single binary,
Qt Core/Gui/Widgets/Network only (`CMakeLists.txt:8,48`). Dark + light
custom JSON themes must keep working. All motion disable-able.

Design direction (one line): **VS Code's region grammar, Kate's restraint,
Zed's density — drawn with Fast IDE's existing Fusion palette tokens.**
Editor keeps maximum area; chrome is 1px borders + surface steps, not
cards/shadows/gradients. Borrowed patterns are cited in §10.

---

## 1. Audit of current UI

### 1.1 What exists (verified in code)

| Region | Code | Facts |
|---|---|---|
| Window | `MainWindow.cpp:137-165` | 1360×860, Fusion set once in `applyTheme():1593-1603`, geometry/`windowState` restored via object names at `:262-264`. Central widget is the editor `QTabWidget` set directly (`:147-152`). |
| Menu bar | `createActions():606-679` (called from ctor `:160`; `createMenus():681-684` only rebuilds Recent) | File/Edit/Run/View/Tools/Help, standard shortcuts, Theme submenu, checkable Word Wrap (`:576-583`). Explorer/Panel toggles are anonymous local actions (`:589-601`), not members — nothing can sync their checked state. |
| Toolbar | `createToolBar():686-720` | Non-movable, 16px icons, **`Qt::ToolButtonTextBesideIcon`** (`:692`): New/Open/Save \| Run/Build/Stop \| Find/Lint. Each button is a *new* `QAction` (`:694-698`) duplicating menu actions instead of reusing them, so Run/Stop enabled-state sync is manual. |
| Explorer | `createExplorer():734-856` | Left `QDockWidget#ExplorerDock` (title "Explorer"), `QTreeView#ExplorerTree`, header hidden, columns 1+ hidden, `setAnimated(true)` (`:747`), indentation 14, min width 180 (`:854`). Double-click toggles/opens (`:751-758`); rich context menu (`:760-848`). No header row inside the dock, no project-name label, no new-file/folder buttons except via context menu. |
| Editor tabs | ctor `:147-157`, `updateTabTitles():1068-1081` | `setDocumentMode(true)`, movable, closable. Title = file name + ` *` when modified; icon from `Icons::fileType()`; tooltip = full path. No objectName on `m_tabs`. |
| Bottom panel | `createBottomPanel():858-920` | `QDockWidget#PanelDock` (min height 120) wrapping `QTabWidget` (no objectName) with Output/Problems/Terminal tabs, icons via `Icons::get`. Body widgets are `QPlainTextEdit` in mono 10pt hardcoded (`:866-868`). Terminal page adds `$` prompt + `QLineEdit` (`:890-900`). **No problems count, no clear/close/maximize controls.** |
| Find bar | `createFindBar():952-1004` | A second `QToolBar#FindToolBar` added to top area, hidden initially; `show()`/`hide()` instant (`:993-994,1670`). Min widths 220/180. |
| Status bar | `createStatusBar():922-941` | Left: position label (`Ln __, Col __`), state label (also reused for transient messages via `showStatus():943-950` + timer). Permanent right: interpreter as **`QLabel` rich-text `<a href="#">`** (`updateInterpreterLabel():1099-1109`, `linkActivated` at `:934`) — not a button, no hover affordance except cursor, text is basename only. No language, LSP, or diagnostics items. |
| Command palette | `showCommandPalette():2497-2506`, `Dialogs.cpp:540-620` | Modal 560×420 dialog, subsequence fuzzy match (`:581-593`), shortcut appended with `\t` in item text (`:606`), **action icons are not shown**, no right-aligned shortcut column. |
| Settings | `Dialogs.cpp:25-137`, palette page `:438-538` | `QTabWidget` (Editor / Build & Run / Palette), min width 420, `QFormLayout`, live theme preview via `paletteEdited` → `applyThemeSpec` (`MainWindow.cpp:1545-1546`), custom-theme save to `*-custom` (`:1559-1574`). Palette swatches fixed 74×22 (`Dialogs.cpp:458`). No animations toggle. |
| Plugins dialog | `Dialogs.cpp:271-296`, `MainWindow.cpp:2478-2495` | **A read-only monospace text dump** (`Languages::report + Themes::report`) + Reload button. No installed/browsable structure, no search, no install UI. |
| Env dialog | `Dialogs.cpp:176-269` | Plain stacked labels/buttons/log. Functional, visually flat. |
| Theme engine | `Theme.h:29-45`, `Theme.cpp:24-95`, `Themes.cpp:25-63,68-106` | `ThemeSpec` = 9 UI colors + `EditorColors` (16). `palette()` maps to `QPalette`; `styleSheet()` is one literal with `%1..%5` = border/hover/accent/background/scrollbar (`Theme.cpp:52-94`). Fusion is forced (`MainWindow.cpp:1596`). Custom themes: `fromJson` starts from `fallback(dark)` then overwrites present keys (`Themes.cpp:27,35-61`) — **adding fields is backward-compatible**. Rust side mirrors built-ins (`rust/src/plugins.rs:372-441`) and merges user overlays over the matching dark/light base (`:511-516`). |
| Editor gutter | `CodeEditor.cpp:135-139,485-523`; `CodeEditor.h:69` | `gutterWidth() = 12 (fold) + 10 + digits × '9' advance`. Current line number drawn in `colors.text`, others `gutterText` (`:503`); fold markers ▶/▼ 12px hit column (`mousePressEvent:554-564`). No diagnostic marker despite `m_diagnostics` existing (`CodeEditor.h:89`, `setDiagnostics:34`). |
| Icons | `Icons.cpp:9-48` | `QIcon::fromTheme(name)` with `QStyle` fallback — correct Linux approach, keep. Names are freedesktop names (`document-new`, `media-playback-start`, …). |

### 1.2 Strengths (keep)

1. **Theme-as-data pipeline is sound.** Palette → stylesheet → per-editor
   `EditorColors` (`applyThemeSpec:1605-1620`), live preview in Settings,
   custom themes saved as JSON. The overhaul extends tokens; it must not
   replace this pipeline.
2. **Dock object names are stable** (`ExplorerDock`, `PanelDock`,
   `MainToolBar`, `FindToolBar`) → `restoreState` compatibility is
   preservable if names/features are not renamed.
3. **Document-mode tabs + closable/movable** already match modern editors.
4. **Tree already animates** (`setAnimated(true)`), icons already theme-aware.
5. Window-state restore, recent projects, command palette, live LSP
   diagnostics — chrome changes must not touch these behaviours.

### 1.3 Weaknesses (fix, in priority order)

1. **Toolbar eats editor width.** Text-beside-icon buttons for 8 actions
   (`MainWindow.cpp:692-719`) cost ~250px at 1360px wide and duplicate
   menu `QAction`s, so Stop/Run state can drift from `m_runAction`/
   `m_stopAction` (`MainWindow.h:199-200`).
2. **No activity bar.** Switching Explorer ↔ panel ↔ plugins ↔ settings
   requires menu hunting or memorised shortcuts (Ctrl+B / Ctrl+Shift+J at
   `:589-601`). VS Code/Zed/Lapce all put view-switching on a narrow rail.
3. **One flat surface.** `Theme.cpp:52-94` uses only border/hover/accent/
   background/scrollbar. Sidebar, panel, menus, dialogs and editor share
   `background`; hierarchy is carried by 1px borders alone. Dock title is
   `hover` bg + bold (`:70`) — the loudest element in the window.
4. **Tab styling is minimal**: selected tab = window bg + accent underline
   (`Theme.cpp:65-67`); unselected/selected editor-vs-chrome relationship
   is unclear, close button unstyled (`:68`).
5. **Status bar under-reports**: position + transient text + interpreter
   link only (`:922-941`). No language/LSP/problems — the three things a
   user checks after opening a file. Interpreter is a rich-text label, not
   a control (`:1104-1107`).
6. **Bottom panel has no affordances**: no count badge on Problems, no
   clear/close in the tab strip; terminal prompt row is unstyled
   (`:890-900`).
7. **Explorer has no header/actions**: project identity is only in the
   window title (`updateWindowTitle:1083-1091`); new file/folder exist
   only in the context menu.
8. **Plugins dialog is a text report** (`Dialogs.cpp:271-296`) — the
   marketplace (§7) replaces its body but keeps the report as diagnostics.
9. **No focus visibility beyond border-color change** on inputs
   (`Theme.cpp:87`); tool buttons/tree items have no `:focus` rule.
10. **Hardcoded sizes**: panel mono 10pt (`MainWindow.cpp:867`), tree
    indentation 14 (`:748`), toolbar padding 3px (`Theme.cpp:54`) — not
    tokens, so they drift independently.

---

## 2. Target layout

```
┌────────────────────────────────────────────────────────────────┐
│ Menu bar (unchanged position, slimmer padding)                 │
├────────────────────────────────────────────────────────────────┤
│ Slim toolbar: icon-only 36px: New Open Save │ Run Build Stop   │
│   │ Find Lint        …right: palette hint "Ctrl+Shift+P" (static│
├────┬──────────┬────────────────────────────────────────────────┤
│ Act│ EXPLORER │  Tabs (EditorTabs)                             │
│ 48px│  header  │───────────────────────────────────────────── │
│    │  actions │  Breadcrumb strip 22px (P1, §4.5)              │
│ E  │  tree    │  CodeEditor (gutter + text)                    │
│ S  │          │                                                  │
│ R  │          ├───────────────────────────────────────────── │
│ X  │          │  Panel: Output │ Problems (n) │ Terminal  [⌫ ✕]│
│    │          │  body (mono, editor-derived size)              │
│ ⚙  │          │                                                │
├────┴──────────┴────────────────────────────────────────────────┤
│ Status: Ln/Col · language · dirty-dot  │ state/LSP │ Problems │
│         (n) · interpreter-button (right, permanent)            │
└────────────────────────────────────────────────────────────────┘
```

### 2.1 Regions & proportions

| Region | Size | Change |
|---|---|---|
| Menu bar | auto (~26px) | Keep (Linux/Kate convention, discoverability). Padding tokenised (§3). |
| Main toolbar | 36px tall, icon-only 18px glyphs | `ToolButtonIconOnly`; **reuse existing menu `QAction`s** (promote Run/Stop/saved refs) instead of creating duplicates at `:694-698`. Right-aligned stretch + static hint label is optional P2 — skip if it crowds. |
| Activity bar | **48px fixed**, vertical `QToolBar`, `LeftToolBarArea`, non-movable, icon-only 22px, exclusive checkable group | New. Items: Explorer (toggles dock, checked ⇔ visible), Search (runs existing Find-in-Files action, `:447-449` — not a fake view), Run (runs `runFile`), Extensions (opens Plugins/Marketplace dialog), Panel (toggles bottom dock) — bottom-pinned via `addWidget(new QWidget stretch)`: Settings (opens Settings dialog). |
| Explorer dock | min 200px, default ~260px, max unconstrained | Add in-dock header (§4.3). Keep `ExplorerDock` objectName/features. |
| Editor tabs | 32px tab height target | ObjectName `EditorTabs`; styling §5. Closable/movable unchanged. |
| Breadcrumb strip | 22px, P1 | Thin `QWidget#BreadcrumbBar` between tab bar and editor: relative path segments as muted text (`a/b/c.py`), current file in foreground. Non-clickable in P1 (segments clickable = P2). Updated in `updateTabTitles()`/`currentChanged` (`:153-157,1068-1081`). Hidden when no file open. |
| Bottom panel dock | min 120px (keep), default height 190px | ObjectName `PanelDock` kept; tab widget objectName `BottomPanel`; corner-widget actions (§4.4). |
| Status bar | 24px | §4.6. `QStatusBar` height via stylesheet padding on labels. |
| Find bar | unchanged position | Style only (§5), instant show (no animation P0/P1). |

Explicit non-goals: no secondary sidebar, no split editors, no minimap
(expensive/wrong for `QPlainTextEdit`), no Zen mode (P2 stretch only),
no moving panel to side, no QML. The layout is VS Code's six regions
(editor / primary sidebar / activity bar / panel / status bar / tabs)
reduced to what Fast IDE actually has views for.

---

## 3. Design tokens

### 3.1 Spacing / radius / type / icons (constants, stylesheet px)

| Token | Value | Used by |
|---|---|---|
| `space-1..6` | 4 / 6 / 8 / 12 / 16 / 24 | layout margins, form spacing, menu padding |
| `radius-sm / md / lg` | 4 / 6 / 8 | inputs+buttons+tabs sm; menus/dialogs/cards md; palette dialog lg |
| Control height | 28px (inputs, buttons) | `min-height` via padding, Qt has no height in QSS for buttons portably — use padding 5px 12px |
| Tab height | 32px (`padding: 7px 12px`) | `QTabBar::tab` |
| Toolbar height | 36px (`padding: 3px 2px` on bar, 6px button padding) | `#MainToolBar`, `#ActivityBar` differs below |
| Activity button | 48×44 hit area, 22px icon, 2px left accent when checked | `#ActivityBar QToolButton` |
| Row heights | tree item 24px (`padding: 4px 4px`), menu item 28px (`padding: 5px 24px 5px 22px` keep), list item 30px | Explorer/menus/palette/marketplace |
| UI font | system sans, **9pt**; headings 9pt/600; captions 8pt muted; **editor font unchanged** (user setting, default 11pt, `MainWindow.h:252`) | `Theme::uiFontFamily()` new helper: first available of `Noto Sans, Cantarell, DejaVu Sans, sans-serif` via `QFontDatabase::families()` (same probe pattern as `monoFontFamily()` `Theme.cpp:12-22`). Apply once: `QApplication::setFont(QFont(uiFamily, 9))` in `applyTheme()` — do **not** put `font-family` in QSS (per-widget parsing, and editor mono must win). |
| Panel mono size | `qMax(8, editorFontSize - 1)` pt | replaces hardcoded 10pt at `MainWindow.cpp:867` |
| Icons | toolbar 18px, activity 22px, tree/tabs/menus 16px, status 14px (none initially) | `setIconSize()` per bar; tree `setIconSize(QSize(16,16))` |
| Focus ring | `border: 1px solid accent` (inputs), `background: hover` + border (buttons/tree) | Qt QSS has no box-shadow ring — border is the honest equivalent |
| Borders | 1px everywhere; separator 1px; splitter handle 5px hit, 1px visible line | §5 |

### 3.2 Colour tokens — mapping to `ThemeSpec`

Existing fields keep names/meaning (`Theme.h:34-43`): `background`
(window/chrome), `foreground`, `accent`, `border`, `hover`, `selection`,
`scrollbar`, `codeBackground`, `codeForeground`, plus `EditorColors`.

**New `ThemeSpec` fields** (all optional in JSON; `fromJson` seeds from
`fallback(dark)` at `Themes.cpp:27` so old custom files keep working):

| Field | Role | Dark default | Light default |
|---|---|---|---|
| `surface` | raised: menus, dialogs, tooltips, marketplace cards, completer popup | `#252526` | `#ffffff` |
| `sidebarBackground` | explorer dock + activity bar | `#1c1c1c` | `#f3f3f3` (= existing bg) |
| `panelBackground` | bottom panel body + tab strip | `#1e1e1e` (= bg) | `#ffffff` |
| `mutedForeground` | captions, dock titles, breadcrumb ancestors, disabled text | `#8a8a8a` | `#6e6e6e` |
| `statusBackground` | status bar (deliberately **not** accent — muted like Zed/Kate) | `#252526` | `#ffffff` |
| `statusForeground` | status bar text | `#cccccc` | `#1f1f1f` |
| `focusRing` | input focus border, activity checked edge | `#007acc` (= accent) | `#0066b8` (= accent) |
| `danger / warning / success` | Problems counts, error output tint, install success | `#f48771 / #e2c08d / #89d185` | `#a31515 / #b06000 / #098658` |

Editor additions (optional, same seeding rule): `gutterActiveText`
(current-line number colour; default = `text`), `indentGuide` (P2 only,
skip unless builder adds guide painting — **do not add in P0/P1**).

JSON schema delta (`ui` object; `Themes.cpp:35-43` parser + `:112-121`
writer + Rust `builtin_themes()` `plugins.rs:378-387,411-420` must gain
the same keys in the same change, or C++ and Rust defaults drift):

```json
"ui": { "…existing…": "…",
  "surface": "#252526", "sidebarBackground": "#1c1c1c",
  "panelBackground": "#1e1e1e", "mutedForeground": "#8a8a8a",
  "statusBackground": "#252526", "statusForeground": "#cccccc",
  "focusRing": "#007acc",
  "danger": "#f48771", "warning": "#e2c08d", "success": "#89d185" }
```

Settings Palette page (`Dialogs.cpp:404-430` `kPaletteEntries`) gains
entries for the 9 new UI keys (labels: "Raised surface", "Sidebar",
"Panel", "Muted text", "Status bar", "Status text", "Focus ring",
"Danger", "Warning", "Success") — grouped under Interface. Old custom
themes simply show fallback values in the swatches.

Palette mapping (`Theme.cpp:24-48`): add
`Window→background` (unchanged), `Base→codeBackground` (unchanged),
`AlternateBase→hover` (unchanged), `PlaceholderText→editor.comment`
(unchanged), `Link→accent` (unchanged). New fields are stylesheet-only
except `mutedForeground` → `Disabled/Text` derivation at `:43-46`
(keep existing darker() derivation; do not also map muted there or
disabled text changes twice).

---

## 4. Component-by-component changes

### 4.1 `Theme` (`Theme.h/.cpp`, `Themes.cpp`)
- `Theme.h`: add the 10 fields to `ThemeSpec` (§3.2) with comments.
- `Theme.cpp:styleSheet`: replace `%1..%5` positional `.arg()` chain
  (`:93-94`) — brittle beyond 5 args. Switch to named tokens:
  `QString::arg` map or sequential `.replace("__BORDER__", …)` for
  `__BORDER__ __HOVER__ __ACCENT__ __BG__ __SCROLLBAR__ __SURFACE__
  __SIDEBAR__ __PANEL__ __MUTED__ __STATUSBG__ __STATUSFG__
  __FOCUS__ __DANGER__ __WARNING__ __SUCCESS__ __CODEBG__`.
  Output must be byte-identical in effect for existing selectors.
- `Theme::uiFontFamily()` + apply in `MainWindow::applyTheme():1593`.
- `Themes.cpp`: `fallback()` sets §3.2 values both branches;
  `fromJson` reads them with fallback; `toJson` writes them;
  `report()` field list (`:188-191`) updated.

### 4.2 `createToolBar` (`MainWindow.cpp:686-720`)
- `setToolButtonStyle(Qt::ToolButtonIconOnly)`, `setIconSize(QSize(18,18))`.
- Stop duplicating actions: add the **member actions** created in
  `createActions()` (New/Open/Save are locals at `:374-392` — promote
  Run/Stop already members `m_runAction/m_stopAction:199-200`; promote
  New/Open/Save/Find/Lint to members too, or capture at creation).
  Toolbar then cannot desync Run↔Stop enabled state.
- Keep order/separators. Tooltips = action text + shortcut (QAction
  tooltip already does this if set; set `setToolTip` from shortcut).
- `objectName "MainToolBar"` unchanged.
- New `createActivityBar()` (called next to `createToolBar()` at ctor
  `:161`): vertical `QToolBar#ActivityBar`, `LeftToolBarArea`,
  `movable=false`, `iconSize 22`, `ToolButtonIconOnly`, a
  `QActionGroup` (exclusive) of checkable actions:
  Explorer→toggle dock (sync via `QDockWidget::visibilityChanged`),
  Search→trigger Find-in-Files action (`:447-449`), Run→`runFile`,
  Extensions→`showPlugins()`, Panel→toggle `PanelDock` (sync likewise);
  stretch widget; Settings→`showEditorSettings()` (non-exclusive,
  not checkable — it's a dialog). Icons: `folder-open`, `edit-find`,
  `media-playback-start`, `application-x-extension`/`puzzle-piece`,
  `utilities-terminal`, `configure`/`preferences-system` (all via
  `Icons::get` with `QStyle` fallbacks, pattern at `Icons.cpp:11`).
  Promote explorer/panel toggle actions (`:589-601`) to members
  `m_explorerAction/m_panelAction` and drive **both** toolbar and
  activity buttons from them.

### 4.3 `createExplorer` (`:734-856`)
- Header widget inside dock (above tree): `QHBoxLayout` with
  `QLabel#ExplorerTitle` (project basename, 9pt/600, `mutedForeground`
  when no project → text "NO PROJECT"), stretch, three icon-only
  `QToolButton`s (16px): New File (`document-new`), New Folder
  (`folder-new`), Collapse All (`view-collapse-all` → `QTreeView::collapseAll()`).
  Reuse the context-menu handlers' logic (`:797-824`) — extract or
  duplicate the ~10 lines each; do not leave two divergent implementations
  (extract small lambdas in the function).
- Tree: `setIconSize(16,16)`, `setUniformRowHeights(true)` (perf win on
  large trees), indentation 16, `setAlternatingRowColors(false)` (flat
  editor look; selection colour carries state). Keep `setAnimated(true)`.
- Dock: `setFeatures(DockWidgetClosable | DockWidgetMovable)` explicitly,
  `setMinimumWidth(200)`. Update `#ExplorerTitle` in `setProject():1170-1188`.
- Single-click select stays; double-click behaviour unchanged.

### 4.4 `createBottomPanel` (`:858-920`)
- `m_bottom->setObjectName("BottomPanel")`; `m_tabs->setObjectName("EditorTabs")` (ctor `:147`).
- Corner widget on `m_bottom` (`QTabWidget::setCornerWidget`, top-right):
  icon-only buttons Clear (`edit-clear` → `clearOutput()`-equivalent per
  current page: Output→clear, Problems→clear tool problems,
  Terminal→clear console + prompt) and Close (`window-close` → hide dock).
  Wire by current page index at click time.
- Problems badge: tab text becomes `Problems (n)` / `Problems` when 0 —
  count = non-empty lines of `m_toolProblems` + LSP diagnostics total
  (`m_diagnostics`, `MainWindow.h:233`). Update inside `renderProblems()`
  (builder: locate it; it already re-renders `m_problems`). Zero-cost:
  only on diagnostics/tool finish, never on typing.
- Panel mono size tokenised (§3.1) in `applyEditorSettings():1580-1591`
  (also set output/console fonts there, not only at creation `:866-868`).
- Object names of pages unchanged.

### 4.5 Breadcrumb (P1, in `createEditor`/`updateTabTitles`)
- `QWidget#BreadcrumbBar` (fixed height 22) inserted between `m_tabs`
  tab bar and stack: implement as central `QWidget` with `QVBoxLayout`
  (tabs, breadcrumb, — but tabs *is* the central widget today `:151`).
  Builder: wrap: `setCentralWidget(container)` with layout
  `addWidget(m_tabs); addWidget(m_breadcrumb)`. Breadcrumb text:
  path relative to `m_projectRoot` if inside it, else absolute, with
  `›` separators; last segment foreground, ancestors `mutedForeground`;
  unsaved → "Untitled". Plain `QLabel`, `setTextFormat(PlainText)` with
  segments joined — rich-text `<span>` colouring is nicer but PlainText
  first (P1), two-tone spans = P2 nicety. Updated on tab switch/rename/
  dirty (dirty dot: append ` ●`? tabs already show ` *` at `:1075` —
  breadcrumb shows path only).

### 4.6 `createStatusBar` (`:922-941`) + `showStatus:943-950`
- Left (in order): position label (`#StatusPosition`), language label
  (`#StatusLanguage`, from `currentLanguage()` — builder: update in
  `onCurrentChanged`/tab switch alongside `:153-157`), dirty indicator
  is in tabs already — skip here.
- Middle: state label (`#StatusState`) — keep the timer-restore
  mechanism exactly (`:936-950`).
- Right permanent: Problems button (`QToolButton#StatusProblems`,
  flat, text `⚠ 0  ✗ 0`→ use text `Problems: 0` until icons settle;
  click → show panel + select Problems tab), LSP label
  (`#StatusLsp`: "LSP" muted when off, accent when running — update in
  existing `m_lspRunning` transitions `:239-243` + start sites),
  interpreter **button** replacing the rich-text `QLabel`
  (`#InterpreterButton`, flat `QToolButton`, full path in tooltip,
  basename as text, click → `showEnvironments()`). Keep member name
  or rename cleanly (header + 3 use sites `:926-934,1099-1109`).
- All status labels get objectNames (§5 styles them).

### 4.7 Dialogs (`Dialogs.cpp`)
Global: `QDialog` background comes from palette `Window` (already);
set `setMinimumWidth(520)` on Settings (was 420 `:38`), margins 16,
form spacing 12 (`QFormLayout::setSpacing(12)`, `setHorizontalSpacing(16)`).
Hint labels: `objectName "HintLabel"` → muted 8.5pt (§5) — Settings hint
`:103-107`, Project hint `:343-348`, theme hint `:67-78`.
- **Settings**: sections stay tabs (Editor/Build&Run/Palette) — a
  VS Code-style settings *surface* is out of scope for a modal dialog.
  Add "Interface" group on Editor page: **Animations checkbox**
  (P1, §6.4) bound to new `m_animations` setting. Palette swatches:
  height 24, radius via QSS `QPushButton#PaletteSwatch` (border token
  instead of per-swatch darker() at `:498-503` — keep text colour logic).
- **Command palette**: `resize(600,440)`; give each `QListWidgetItem`
  the action's icon (`action->icon()`, skip if null) — currently icons
  dropped (`:605-606`). Keep `\t` shortcut text (right-aligned column
  needs a delegate = P2). `setIconSize(16,16)`, list `item` padding §5.
- **Plugins**: replaced by §7; keep class name, `reloadRequested`
  signal and `setReport()` API so `showPlugins():2478-2488` wiring
  survives. Old report moves to a "Diagnostics" tab/section.
- **Env**: group boxes "Interpreter" / "Packages" around existing rows;
  log stays mono. Behaviour untouched.

### 4.8 `CodeEditor` gutter (`CodeEditor.cpp`)
- `gutterWidth():135-139`: `12 + 14 + digits*advance` (+4px breathing
  room right of numbers; fold column unchanged at 12, `CodeEditor.h:69`).
- Current-line number: bold font + `gutterActiveText` pen
  (`lineNumberAreaPaintEvent:495-506` — compute bold font once outside
  the loop like `markerFont` at `:495-496`; per-block `setFont(font())`
  at `:502` becomes two cached fonts).
- Diagnostic dots (P1): in `setDiagnostics()` build `QSet<int>`
  `m_diagnosticLines` (errors+ warnings); paint loop draws a 5px
  `danger/warning` dot at `x = foldMarkerWidth()-6` for those blocks
  (colour by worst severity — store `QHash<int,int>` worst-severity).
  Visible-block loop only (`:499`), no extra document scans on paint.
- No other editor changes. Typing path (`onTextChanged:548-552`,
  highlighter) untouched.

---

## 5. Stylesheet changes (`Theme::styleSheet`, `Theme.cpp:50-95`)

Base on the current literal; replace positional `%5` tail with named
tokens (§4.1). Exact additions/changes (existing rules kept unless noted):

```css
/* chrome surfaces — NEW */
QMainWindow { background: __BG__; }
#MainToolBar { background: __BG__; border-bottom: 1px solid __BORDER__;
               padding: 3px 4px; spacing: 2px; }
#ActivityBar { background: __SIDEBAR__; border-right: 1px solid __BORDER__;
               padding: 6px 4px; spacing: 4px; }
#ActivityBar QToolButton { padding: 10px; border-radius: 6px; border: none;
               border-left: 2px solid transparent; }
#ActivityBar QToolButton:hover { background: __HOVER__; }
#ActivityBar QToolButton:checked { background: __HOVER__;
               border-left: 2px solid __FOCUS__; }
#FindToolBar { background: __SURFACE__; border-bottom: 1px solid __BORDER__; }
QToolBar::separator { background: __BORDER__; width: 1px; margin: 4px 6px; } /* existing */

/* dock + explorer */
QDockWidget { border: none; background: __SIDEBAR__; }
QDockWidget::title { text-align: left; padding: 6px 8px; background: __SIDEBAR__;
               color: __MUTED__; font-weight: 600; border-bottom: 1px solid __BORDER__; }
QDockWidget::close-button, QDockWidget::float-button { background: transparent; border-radius: 4px; }
QDockWidget::close-button:hover, QDockWidget::float-button:hover { background: __HOVER__; }
#ExplorerDock QDockWidget { background: __SIDEBAR__; }
QLabel#ExplorerTitle { color: __FG__; font-weight: 600; padding: 2px 4px; }
QTreeView#ExplorerTree { background: __SIDEBAR__; border: none; outline: none; }
QTreeView::item { padding: 4px 4px; border-radius: 4px; color: __FG__; }
QTreeView::item:hover:!selected { background: __HOVER__; }
QTreeView::item:selected { background: __SELECTION__; color: __FG__; }   /* was accent+white */
QTreeView::item:selected:active { color: __FG__; }
QTreeView::branch:has-siblings / :has-children … — leave Fusion branch glyphs; only
  QTreeView::branch:hover { background: transparent; } (existing :74)

/* editor tabs (objectName-scoped so panel tabs can differ) */
QTabWidget#EditorTabs::pane { border: none; background: __CODEBG__; }
QTabBar#EditorTabs QTabBar::tab { padding: 7px 12px; margin: 0; border: none;
               border-bottom: 2px solid transparent; color: __MUTED__;
               background: __BG__; }
QTabBar#EditorTabs QTabBar::tab:hover:!selected { background: __HOVER__; color: __FG__; }
QTabBar#EditorTabs QTabBar::tab:selected { background: __CODEBG__; color: __FG__;
               border-bottom: 2px solid __ACCENT__; }
QTabBar::close-button { border-radius: 3px; padding: 2px; }
QTabBar::close-button:hover { background: __HOVER__; }

/* bottom panel */
QDockWidget#PanelDock { background: __PANEL__; }
QTabWidget#BottomPanel::pane { border: none; background: __PANEL__; }
QTabBar#BottomPanel QTabBar::tab { padding: 5px 10px; margin-right: 2px; border: none;
               border-radius: 6px 6px 0 0; color: __MUTED__; background: transparent; }
QTabBar#BottomPanel QTabBar::tab:selected { background: __PANEL__; color: __FG__;
               border-bottom: 2px solid __ACCENT__; }
QTabWidget#BottomPanel QPlainTextEdit { background: __PANEL__; border: none; }
QWidget#BreadcrumbBar { background: __CODEBG__; border-bottom: 1px solid __BORDER__; }
QLabel#BreadcrumbLabel { color: __MUTED__; padding: 2px 10px; }

/* status bar */
QStatusBar { background: __STATUSBG__; color: __STATUSFG__;
             border-top: 1px solid __BORDER__; }
QStatusBar QLabel { padding: 2px 8px; color: __STATUSFG__; }
QLabel#StatusState, QLabel#StatusPosition { color: __STATUSFG__; }
QLabel#StatusLanguage, QLabel#StatusLsp { color: __MUTED__; }
QToolButton#StatusProblems, QToolButton#InterpreterButton {
             background: transparent; border: none; padding: 2px 8px;
             color: __STATUSFG__; border-radius: 4px; }
QToolButton#StatusProblems:hover, QToolButton#InterpreterButton:hover { background: __HOVER__; }

/* menus / dialogs / inputs — restyle existing rules */
QMenu { background: __SURFACE__; border: 1px solid __BORDER__; border-radius: 6px; padding: 4px; }
QMenu::item { padding: 5px 28px 5px 24px; border-radius: 4px; }
QMenu::item:selected { background: __ACCENT__; color: #ffffff; }        /* existing */
QMenu::item:disabled { color: __MUTED__; }
QMenu::icon { padding-left: 4px; }
QDialog { background: __BG__; }
QGroupBox { border: 1px solid __BORDER__; border-radius: 6px; margin-top: 12px; padding-top: 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: __FG__; }
QLabel#HintLabel { color: __MUTED__; }
QLineEdit, QComboBox, QSpinBox { background: __SURFACE__; padding: 5px 8px;
             border: 1px solid __BORDER__; border-radius: 6px; min-height: 18px; }
QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border: 1px solid __FOCUS__; }
QPushButton { background: __SURFACE__; padding: 5px 14px; border: 1px solid __BORDER__;
             border-radius: 6px; }
QPushButton:hover { background: __HOVER__; }
QPushButton:pressed { background: __SELECTION__; }
QPushButton:disabled { color: __MUTED__; }
QPushButton:default { background: __ACCENT__; color: #ffffff; border-color: __ACCENT__; }
QPushButton#PaletteSwatch { border-radius: 4px; padding: 2px 6px; }
QToolButton { padding: 5px 7px; border-radius: 6px; border: none; background: transparent; }
QToolButton:hover { background: __HOVER__; }
QToolButton:pressed { background: __SELECTION__; }
QToolButton:focus { border: 1px solid __FOCUS__; }     /* NEW — was missing */
QToolButton:checked { background: __HOVER__; }
QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 16px; height: 16px; border-radius: 4px;
             border: 1px solid __BORDER__; background: __SURFACE__; }
QCheckBox::indicator:checked { background: __ACCENT__; border-color: __ACCENT__; }
QCheckBox::indicator:hover { border-color: __ACCENT__; }

/* lists: palette + marketplace + completer popup */
QListWidget, QListView { outline: none; border: 1px solid __BORDER__;
             border-radius: 6px; background: __SURFACE__; }
QListWidget::item, QListView::item { padding: 6px 8px; border-radius: 4px; color: __FG__; }
QListWidget::item:hover:!selected, QListView::item:hover:!selected { background: __HOVER__; }
QListWidget::item:selected, QListView::item:selected { background: __SELECTION__; color: __FG__; }

/* tree/marketplace chips + badges */
QLabel#KindBadge { background: __HOVER__; color: __MUTED__; border-radius: 4px;
             padding: 1px 6px; }
QLabel#PluginName { font-weight: 600; color: __FG__; }
QLabel#PluginMeta { color: __MUTED__; }
QProgressBar { border: 1px solid __BORDER__; border-radius: 4px; background: __SURFACE__;
             height: 14px; text-align: center; }
QProgressBar::chunk { background: __ACCENT__; border-radius: 3px; }

/* splitter / scrollbar / tooltip — keep existing (:79-91), extend: */
QSplitter::handle:hover { background: __ACCENT__; }
QScrollBar::handle:vertical:hover, QScrollBar::handle:horizontal:hover { background: __MUTED__; }
QToolTip { background: __SURFACE__; color: __FG__; border: 1px solid __BORDER__;
             border-radius: 6px; padding: 6px 8px; }
QPlainTextEdit:focus { border: none; }   /* editor focus must not shift text by 1px */
```

Notes for builder: Qt QSS pseudo-states used are all documented
(`:hover :selected :checked :pressed :focus :disabled :default`,
subcontrols `::item ::indicator ::chunk ::close-button ::title`)
— see stylesheet-reference (§10). **No CSS transitions exist in Qt**:
hover states are instant by design; animation is §6 only.
`border-radius` on `QTabBar::tab` is partially honoured by Fusion —
verify visually; if it looks broken, drop radius on tabs (keep 2px
manufactured look off; the underline is the selected signal).

---

## 6. Animations (Qt Widgets mechanisms only)

Verified against Qt 6 docs (§10): `QPropertyAnimation(target, property)`
default duration 250ms, `QEasingCurve::OutCubic/OutQuad`,
`QVariantAnimation` for non-property drivers.

### 6.1 Rules (hard)
1. **Never animate anything on the typing/cursor/scroll path.** No
   animation object lives in `CodeEditor` paint/text paths.
2. Max duration 200ms; only regions being shown/hidden/expanded.
3. One animation per region; starting a new one stops the old
   (`stop()` + `deleteLater()`), end state applied synchronously on
   stop so layout is never stranded mid-way.
4. `QTreeView::setAnimated(true)` (already at `:747`) is the only
   always-on “animation” and it animates expand/collapse at native speed.
5. Honour the kill switch (§6.4) *and* never run while a splitter drag
   is in progress (animations trigger only from toggle actions).

### 6.2 Animation list

| # | What | Mechanism (class · property · duration · easing) | Trigger | Guard |
|---|---|---|---|---|
| A1 | Bottom panel open/close | **Spike first.** `QPropertyAnimation(dock, "maximumHeight", 180ms, OutCubic)` from 0→savedHeight (hide at `finished`); reverse on show. **Fallback if dock layout ignores `maximumHeight` (likely — dock widgets sit in `QMainWindow`'s dock splitter):** instant toggle. Do not ship a janky version. | Ctrl+Shift+J, activity Panel button, Run/Problems auto-open | Kill switch; store height before animating; restore exact size in `finished` + `stop()` paths |
| A2 | Explorer open/close | Same spike/expectation as A1 with `"maximumWidth"`, 180ms OutCubic, min-width floor 200 handled by ending exactly at pre-toggle width. Fallback instant. | Ctrl+B, activity Explorer button | As A1 |
| A3 | Find bar show | `QPropertyAnimation(m_findBar, "maximumHeight", 130ms, OutQuad)` 0→38 then `setMaximumHeight(QWIDGETSIZE_MAX)`. Same dock-layout caveat as A1; fallback instant `show()` (current behaviour `:1670`). **P2 only.** | Ctrl+F / Ctrl+H | Skip entirely if A1 spike fails |
| A4 | Command palette open | **None (P0/P1).** Optional P2: `QPropertyAnimation(dialog,"windowOpacity")` 0.9→1.0, 80ms Linear. Opacity compositing varies on Linux — default off. | Ctrl+Shift+P | Kill switch + only when dialog visible |
| A5 | Tab hover / button hover / tree hover | Instant stylesheet (§5). Qt has no transitions — accepted, not a gap. | pointer | — |
| A6 | Tree expand/collapse | Existing `QTreeView::setAnimated(true)` (`:747`). Keep. | click ▶/double-click | — |
| A7 | Marketplace install progress | `QProgressBar` determinate via `QNetworkReply::downloadProgress` bytes ratio. No animated stripes. | install (§7) | capped size, §7.3 |
| A8 | LSP “running” pulse | **None.** Static accent dot/label in status bar (§4.6). A repaint spinner on the typing path is exactly what we refuse. | LSP start/stop | — |

### 6.3 Mechanism reference for builder
```cpp
auto *anim = new QPropertyAnimation(widget, "maximumHeight", parent);
anim->setDuration(180);
anim->setEasingCurve(QEasingCurve::OutCubic);
anim->setStartValue(0); anim->setEndValue(savedHeight);
connect(anim, &QPropertyAnimation::finished, this, [widget]{ widget->setMaximumHeight(QWIDGETSIZE_MAX); });
anim->start(QAbstractAnimation::DeleteWhenStopped);
```
Stop-and-snap helper required: keep `QPointer<QPropertyAnimation>`
members `m_panelAnim/m_explorerAnim`; helper `stopAnim(p)`:
if active → `stop()` then apply end value + `deleteLater()`.

### 6.4 Kill switch (cheap, required)
Settings JSON key `"animations": bool` (default `true`), beside
`wordWrap` pattern at `MainWindow.cpp:308,344,576-583`:
member `bool m_animations = true` (`MainWindow.h` near `:255`),
load `:344`-style, save in `settingsObject():300-328`, checkbox on
Settings Editor page (§4.7). Plus env override read once in ctor:
`qEnvironmentVariableIsSet("FASTIDE_NO_ANIMATIONS")` forces false.
`animationsEnabled()` gates A1–A4; when false every toggle is instant
(current behaviour) — zero risk to existing flows.

---

## 7. Plugin marketplace UI

### 7.1 Host & entry point
Replace the body of `PluginsDialog` (`Dialogs.cpp:271-296`); keep the
class, constructor signature shape (`PluginsDialog(report, parent)`)
and `reloadRequested` signal so `showPlugins()` (`MainWindow.cpp:2478-2488`)
works unchanged. Dialog 760×540 (was 720×480). Two tabs:
**“Browse”** (marketplace, §7.2) and **“Diagnostics”** (existing
read-only report `QPlainTextEdit` + Reload button `:284-285`).

### 7.2 Layout & row design
```
┌ Marketplace ─ [🔍 search........] [All kinds ▾] [⟳ Refresh index] ┐
│ ┌ icon ┐ Name (600)            v1.2.0  [ .so ]      [ Install ] │  ← QListWidgetItem height ~64
│ │ 32px │ description (2 lines, muted, elided)      [progress ▓▓░]│    custom QWidget row:
│ └──────┘ installed: ✓ 1.1.0 — update available      [ Update ] │    icon | name+meta | desc | badge | button
│ … rows …                                                          │
│ status line (muted): “Index: … · 12 plugins” / error text        │
└───────────────────────────────────────────────────────────────────┘
```
- One `QListWidget` (`#PluginList`), `setIconSize(32,32)` not used —
  each row is a `QWidget` (`QHBoxLayout` margins 8/6/spacing 12) set via
  `setItemWidget`. Icon by kind: `so` → `application-x-executable`
  (fallback `SP_FileIcon`), `json` → `text-x-generic`/`application-json`.
- Name label `#PluginName` + version in muted `#PluginMeta`
  (`v{version}`), description `QLabel` word-wrap, max 2 lines via
  `setMaximumHeight` + elision is Qt-painful — accept wrap + fixed row
  height 68 (`item->setSizeHint(QSize(-1,68))`), description clipped by
  row height naturally.
- Right column fixed 130px: kind badge (`QLabel#KindBadge`, text
  `SO`/`JSON`) above the action button.
- Search `QLineEdit` (`textChanged` → substring match on
  `name + ' ' + description`, case-insensitive; `item->setHidden(!match)`).
  Kind filter `QComboBox` (All / Native (.so) / JSON), same mechanism.
- Header refresh button re-fetches index (§7.3). Footer status label
  shows index URL host + count, or the fetch error in `danger`.

### 7.3 Data flow (no new deps; `QNetworkAccessManager` already linked
`CMakeLists.txt:48`, member `m_net` exists `MainWindow.h:242`)
1. **Index source**: `QSettings("fast-ide")` key `marketplace/indexUrl`.
   Empty (default) → Browse tab shows empty-state label:
   “No plugin index configured. Set one in Tools → Plugins… (gear)”
   + gear `QToolButton` opening `QInputDialog::getText` to set/clear
   the URL, saved immediately. (Settings-dialog field = P2 nicety.)
2. **Fetch**: `m_net->get(QNetworkRequest(url))`; require `https`
   (allow `http://127.0.0.1|localhost` only). Parse `QJsonDocument`
   array; per item validate `name,description,kind∈{so,json},url,
   version` all present & `kind` valid — invalid items skipped +
   counted in footer. Cap reply 2MB (`downloadProgress` → abort).
3. **Installed detection**: slug = lowercase `name`, non-alnum → `-`.
   Installed file: `~/.config/fast-ide/plugins/<slug>.so|.json` —
   **this is the existing user plugin dir** (`rust/src/plugins.rs:155-157`
   `user_plugin_dir()`, exposed to C++ as `user_plugin_dir():656-658`).
   Version compare via sidecar `<slug>.fastide-meta.json` written at
   install time `{version,url}` (C++ `QSaveFile`; no Rust change needed).
   No sidecar ⇒ “Installed” (unknown version).
4. **Install button state machine** (per row):
   `Install` → click → `Downloading… 42%` (disabled, button text from
   `downloadProgress`, cap **50MB**, abort over cap) → validate →
   `QSaveFile` rename into place + write sidecar → `Installed ✓`
   (disabled) and emit `reloadRequested()` (existing wiring
   `MainWindow.cpp:2481-2486` refreshes languages/themes).
   Failure → `Retry` (enabled) + tooltip with error string.
   Installed with newer index version → `Update` (same flow; footer
   note if `kind==so`: “Restart Fast IDE to activate an updated .so —
   loaded plugins are never unloaded” per `plugins.rs:181-185`).
   No Uninstall button in P1 (deleting a loaded `.so` does nothing until
   restart and invites confusion) — P2 adds Remove for JSON-kind only.
5. **Validation before write** (trust boundary — never skip):
   - `so`: starts with ELF magic `\x7fELF`; filename must end `.so`.
   - `json`: parses as JSON object; contains `id`; if it has `ui`/
     `editor` keys → theme → write to themes dir instead
     (`~/.config/fast-ide/themes/`, `plugins.rs:443-445`); else must
     have non-empty `id` + `extensions` (same rule the loader enforces,
     `plugins.rs:266-268`) → plugins dir. Invalid → row shows error,
     nothing written.
   - `url` host/scheme re-checked at download time (index is untrusted).
6. **After install**: `reloadRequested()` only; `.so` plugins that were
   already loaded keep running old code until restart (documented in
   row tooltip). New `.so` files load on reload via existing
   `load_shared_dir` (`plugins.rs:309-370`).

Index item shape (given): `[{name, description, kind:"so"|"json",
url, version}]`. Note the ambiguity the builder must resolve as above:
`kind:"json"` covers both language manifests and themes; sniff content
after download (step 5) rather than trusting the index beyond routing.

---

## 8. Prioritised implementation phases

### P0 — tokens, stylesheet, shell slimming (no behaviour change) · ~2–4 days
1. `ThemeSpec` ×10 fields + `fallback()`/`fromJson`/`toJson` both
   languages (C++ `Themes.cpp` **and** Rust `builtin_themes()`), palette
   entries. Verify old custom themes load (acceptance §9).
2. `styleSheet()` rewrite with named tokens + §5 selectors.
3. Toolbar icon-only + promoted member actions (§4.2); activity bar
   with actions wired to existing slots (no new views).
4. Explorer header, tree settings, dock features (§4.3).
5. Bottom-panel objectNames, corner clear/close, mono token (§4.4).
6. Status bar restructure incl. interpreter button (§4.6).
7. Dialog spacing/hints/swatches, palette icons (§4.7).
Risks: Fusion QSS regressions (tab radius, dock title) — screenshot
both themes; `restoreState` breakage if any objectName changes —
**do not rename** `MainToolBar/ExplorerDock/PanelDock/FindToolBar`.

### P1 — feedback & marketplace · ~4–6 days
1. Problems count badge + status Problems/LSP items (§4.4/§4.6).
2. Breadcrumb strip (§4.5). Gutter diagnostic dots + active number (§4.8).
3. Animations kill-switch setting + A1/A2 spike-decision (§6) — ship
   only if spike passes on X11+Wayland; else instant toggles (design
   already acceptable).
4. Marketplace browse tab + index fetch/install/validate (§7).
   No Rust changes required (sidecar + dirs via existing
   `user_plugin_dir()`); optional Rust one-liner to expose themes dir
   if C++ slug dir computation duplicates Rust rules — prefer C++ using
   `QStandardPaths::ConfigLocation + "/fast-ide/…"`, must match
   `plugins.rs:148-157` (XDG_CONFIG_HOME or ~/.config).
Risks: marketplace is the only untrusted-input surface — §7.3
validation is mandatory, not polish. Dock-animation spike may fail →
fallback is designed-in.

### P2 — polish (only if P0/P1 land clean) · ~3–5 days
1. A3 find-bar animation, A4 palette fade (default off).
2. Command-palette delegate (right-aligned shortcuts, match highlight).
3. Settings dialog left page-list instead of tabs; index-URL field there.
4. JSON-kind Remove button; breadcrumb clickable segments.
5. Zen mode (hide side bars/status via existing toggles + fullscreen) —
   cheap because toggles already exist.
Explicitly **not** in any phase: minimap, split editors, QML, new deps,
per-widget custom `QStyle` subclass.

---

## 9. Acceptance checks

Build & smoke:
- [ ] `cmake --build build -j$(nproc)` clean; `ctest --test-dir build` passes (bridge test, `CMakeLists.txt:56`).
- [ ] `IDE_SMOKE_TEST=1 ./build/fast-ide` (hook at `MainWindow.cpp:293-295`) opens, no crash, exits clean.
- [ ] Previous-version `QSettings` state (geometry/windowState) restores: dock positions + toolbar visibility unchanged (objectNames preserved).

Visual (screenshots, both themes, 1360×860 and 1024×640):
- [ ] Dark + light: toolbar icon-only, activity bar with left accent on Explorer, explorer header with project name + 3 buttons, tabs (selected = editor bg + accent underline), panel tabs + corner actions + `Problems (n)`, status bar (Ln/Col · language · state · Problems · LSP · interpreter button).
- [ ] Old custom theme JSON **without** new keys still loads and looks sane (fields seeded from fallback); new-field edits in Settings Palette round-trip through save → reload.
- [ ] Narrow window: toolbar/activity don't overlap editor; explorer min-width 200 respected; tab strip scrolls, close buttons reachable.

Interaction:
- [ ] Keyboard-only: Ctrl+B / Ctrl+Shift+J / Ctrl+Shift+P / Ctrl+, / Ctrl+F all still work; palette Enter runs action; activity-bar buttons reachable by Tab with visible `:focus` border.
- [ ] Run/Stop toolbar+menu+activity states stay in sync (shared QActions).
- [ ] Interpreter button opens Env dialog; Problems status button shows panel on Problems tab.

Performance / motion:
- [ ] Typing sanity: paste/type ~10k lines, scroll rapidly, trigger completion — no visible lag; gutter repaints only visible blocks. (No animation runs on these paths by construction, §6.1.)
- [ ] `animations=false` setting **and** `FASTIDE_NO_ANIMATIONS=1`: all toggles instant, no stranded half-height docks.
- [ ] Dock toggle ×20 rapidly: ends in correct state every time (stop-and-snap §6.3).

Marketplace:
- [ ] No index URL → empty state with gear; bad URL/offline → footer error, dialog still usable, Diagnostics tab intact.
- [ ] Local test index (file server): json manifest installs → Reload picks up language; invalid JSON / non-ELF `.so` rejected with row error, nothing written; oversized reply aborted.
- [ ] Update flow: bump index version → row shows Update; `.so` update shows restart note.

---

## 10. Sources (patterns borrowed)

- VS Code UI layout — six regions (Editor, Primary Side Bar, Activity
  Bar, Panel, Status Bar, tabs), activity bar checked-state semantics,
  panel contents (Output/Problems/Terminal):
  https://code.visualstudio.com/docs/editing/getting-started/userinterface
- VS Code custom layout — activity bar position/sizes, panel position,
  density: https://code.visualstudio.com/docs/configure/custom-layout
- Zed getting started — panel layout, Ctrl+Shift+P palette as gateway,
  Ctrl+, settings, Ctrl+` terminal, extension install flow:
  https://zed.dev/docs/getting-started
- Lapce command palette — Ctrl+Shift+P fuzzy palette over all commands:
  https://docs.lapce.dev/get-started/command-palette
- Helix commands — `command_palette` picker model:
  https://docs.helix-editor.com/commands.html
- Kate — project sidebar + embedded terminal + plugin model
  (restraint reference; sidebar/terminal precedent):
  https://kate-editor.org/
- Qt 6 animation framework — `QPropertyAnimation` constructor/default
  duration, `QEasingCurve`:
  https://doc.qt.io/qt-6/qpropertyanimation.html ·
  https://doc.qt.io/qt-6/qvariantanimation.html
  (fetched via Context7, library `/websites/doc_qt_io_qt-6`)
- Qt stylesheet reference — supported pseudo-states/subcontrols used in §5:
  https://doc.qt.io/qt-6/stylesheet-reference.html
- Skill applied: `ui-ux-design` (motion architecture + quality gates,
  adapted: CSS/GSAP → QSS/QPropertyAnimation; `prefers-reduced-motion`
  → §6.4 kill switch; browser verification → §9 screenshot checklist).
