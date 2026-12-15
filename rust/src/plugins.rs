use std::collections::HashSet;
use std::fs;
use std::path::{Path, PathBuf};

use cxx_qt_lib::QString;
use serde_json::{json, Value};

#[cxx_qt::bridge(namespace = "python_ide")]
pub mod qobject {
    #[namespace = ""]
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
    }

    extern "RustQt" {
        #[qobject]
        type PluginHost = super::PluginHostRust;

        /// Language table as JSON: {"languages": [...], "directories": [...],
        /// "errors": [...]}. Built-ins first; a plugin with the same id wins.
        /// Project-local plugins are NOT loaded here (untrusted until the
        /// user approves them); use languages_gated for the gated variant.
        #[qinvokable]
        fn languages(&self, project_root: &QString) -> QString;

        /// Like languages(), but project-local plugin files whose bare file
        /// names appear in `allowed` (a JSON array of strings) may load.
        /// The caller (UI) owns the trust decision and hash pinning.
        #[qinvokable]
        fn languages_gated(
            &self,
            project_root: &QString,
            allowed: &QString,
        ) -> QString;

        /// Designer palettes as JSON: {"palettes": [...], "errors": [...]}.
        /// `allowed` gates project-local palette/native files like above.
        #[qinvokable]
        fn palettes(&self, project_root: &QString, allowed: &QString) -> QString;

        /// Fill {file} {dir} {base} {name} {ext} {project} {interpreter}
        /// placeholders in a build or run command.
        #[qinvokable]
        fn expand(
            &self,
            command: &QString,
            file: &QString,
            project_root: &QString,
            interpreter: &QString,
        ) -> QString;

        /// Themes as JSON: {"themes": [...], "directories": [...], "errors": [...]}.
        #[qinvokable]
        fn themes(&self, project_root: &QString) -> QString;

        /// Save a theme edited in the UI to the user themes folder.
        #[qinvokable]
        fn save_theme(&self, theme_json: &QString) -> QString;

        /// Folder the user drops saved themes into.
        #[qinvokable]
        fn user_theme_dir(&self) -> QString;

        /// Folder the user drops plugin manifests into.
        #[qinvokable]
        fn user_plugin_dir(&self) -> QString;
    }
}

#[derive(Default)]
pub struct PluginHostRust;

const PYTHON_KEYWORDS: &[&str] = &[
    "False", "None", "True", "and", "as", "assert", "async", "await", "break", "class", "continue",
    "def", "del", "elif", "else", "except", "finally", "for", "from", "global", "if", "import",
    "in", "is", "lambda", "match", "case", "nonlocal", "not", "or", "pass", "raise", "return",
    "try", "while", "with", "yield",
];

const PYTHON_BUILTINS: &[&str] = &[
    "abs", "all", "any", "bool", "bytes", "callable", "chr", "classmethod", "dict", "dir",
    "divmod", "enumerate", "eval", "exec", "filter", "float", "format", "frozenset", "getattr",
    "hasattr", "hash", "id", "input", "int", "isinstance", "issubclass", "iter", "len", "list",
    "map", "max", "min", "next", "object", "open", "ord", "print", "property", "range", "repr",
    "reversed", "round", "set", "setattr", "slice", "sorted", "staticmethod", "str", "sum",
    "super", "tuple", "type", "vars", "zip", "Exception", "ValueError", "TypeError",
];

const C_KEYWORDS: &[&str] = &[
    "auto", "break", "case", "char", "const", "continue", "default", "do", "double", "else",
    "enum", "extern", "float", "for", "goto", "if", "inline", "int", "long", "register",
    "restrict", "return", "short", "signed", "sizeof", "static", "struct", "switch", "typedef",
    "union", "unsigned", "void", "volatile", "while", "_Bool", "_Static_assert",
];

const C_BUILTINS: &[&str] = &[
    "printf", "fprintf", "snprintf", "malloc", "calloc", "realloc", "free", "memcpy", "memset",
    "strlen", "strcmp", "strcpy", "fopen", "fclose", "fgets", "fputs", "exit", "NULL", "size_t",
    "int8_t", "int16_t", "int32_t", "int64_t", "uint8_t", "uint16_t", "uint32_t", "uint64_t",
];

const CPP_KEYWORDS: &[&str] = &[
    "alignas", "alignof", "auto", "bool", "break", "case", "catch", "char", "class", "concept",
    "const", "consteval", "constexpr", "constinit", "const_cast", "continue", "co_await",
    "co_return", "co_yield", "decltype", "default", "delete", "do", "double", "dynamic_cast",
    "else", "enum", "explicit", "export", "extern", "false", "float", "for", "friend", "goto",
    "if", "inline", "int", "long", "mutable", "namespace", "new", "noexcept", "nullptr",
    "operator", "override", "private", "protected", "public", "register", "reinterpret_cast",
    "requires", "return", "short", "signed", "sizeof", "static", "static_assert", "static_cast",
    "struct", "switch", "template", "this", "throw", "true", "try", "typedef", "typeid",
    "typename", "union", "unsigned", "using", "virtual", "void", "volatile", "while",
];

const CPP_BUILTINS: &[&str] = &[
    "std", "string", "vector", "map", "unordered_map", "set", "pair", "tuple", "optional",
    "cout", "cin", "cerr", "endl", "make_unique", "make_shared", "unique_ptr", "shared_ptr",
    "move", "forward", "size_t", "int8_t", "int16_t", "int32_t", "int64_t", "uint8_t",
    "uint16_t", "uint32_t", "uint64_t", "printf", "malloc", "free", "memcpy", "strlen",
];

fn words(list: &[&str]) -> Value {
    Value::Array(list.iter().map(|word| json!(word)).collect())
}

fn builtin_languages() -> Vec<Value> {
    vec![
        json!({
            "id": "python",
            "name": "Python",
            "extensions": ["py", "pyi"],
            "commentPrefix": "#",
            "blockCommentStart": "",
            "blockCommentEnd": "",
            "keywords": words(PYTHON_KEYWORDS),
            "builtins": words(PYTHON_BUILTINS),
            "buildCommand": "",
            "runCommand": "{interpreter} {file}",
            "plugin": false,
        }),
        json!({
            "id": "c",
            "name": "C",
            "extensions": ["c", "h"],
            "commentPrefix": "//",
            "blockCommentStart": "/*",
            "blockCommentEnd": "*/",
            "keywords": words(C_KEYWORDS),
            "builtins": words(C_BUILTINS),
            "buildCommand": "cc -std=c17 -g -O2 -Wall {file} -o {dir}/{base}",
            "runCommand": "{dir}/{base}",
            "plugin": false,
        }),
        json!({
            "id": "cpp",
            "name": "C++",
            "extensions": ["cc", "cpp", "cxx", "hpp", "hh", "hxx"],
            "commentPrefix": "//",
            "blockCommentStart": "/*",
            "blockCommentEnd": "*/",
            "keywords": words(CPP_KEYWORDS),
            "builtins": words(CPP_BUILTINS),
            "buildCommand": "c++ -std=c++20 -g -O2 -Wall {file} -o {dir}/{base}",
            "runCommand": "{dir}/{base}",
            "plugin": false,
        }),
        json!({
            "id": "markdown",
            "name": "Markdown",
            "extensions": ["md", "markdown"],
            "commentPrefix": "",
            "blockCommentStart": "<!--",
            "blockCommentEnd": "-->",
            "keywords": [],
            "builtins": [],
            "buildCommand": "",
            "runCommand": "",
            "plugin": false,
        }),
        json!({
            "id": "mdx",
            "name": "MDX",
            "extensions": ["mdx"],
            "commentPrefix": "",
            "blockCommentStart": "<!--",
            "blockCommentEnd": "-->",
            "keywords": [],
            "builtins": [],
            "buildCommand": "",
            "runCommand": "",
            "plugin": false,
        }),
    ]
}

fn config_base() -> PathBuf {
    std::env::var("XDG_CONFIG_HOME")
        .map(PathBuf::from)
        .or_else(|_| std::env::var("HOME").map(|home| PathBuf::from(home).join(".config")))
        .unwrap_or_else(|_| PathBuf::from("."))
}

fn user_plugin_dir() -> PathBuf {
    config_base().join("fast-ide").join("plugins")
}

fn plugin_dirs(project_root: &str) -> Vec<PathBuf> {
    let mut dirs = vec![user_plugin_dir()];
    if !project_root.is_empty() {
        dirs.push(Path::new(project_root).join(".fast-ide").join("plugins"));
    }
    dirs
}

/// The last dir in `dirs` is the project dir (when a root is set); it is
/// the only gated one. The user dir is the user's own doing and loads freely.
fn project_gate<'a>(
    root: &str,
    dirs: &[PathBuf],
    index: usize,
    allowed: &'a HashSet<String>,
) -> Option<&'a HashSet<String>> {
    if !root.is_empty() && index == dirs.len() - 1 {
        Some(allowed)
    } else {
        None
    }
}

fn string_list(value: Option<&Value>) -> Vec<String> {
    value
        .and_then(Value::as_array)
        .map(|items| {
            items
                .iter()
                .filter_map(Value::as_str)
                .map(str::to_string)
                .collect()
        })
        .unwrap_or_default()
}


/// Shared-library plugins: `*.so` (Linux) / `*.dll` (Windows) exporting
/// `const char *fastide_languages_json(void)` returning a JSON array of
/// language objects (same fields as a manifest). The single fast-ide binary
/// loads them at runtime; handles are intentionally never unloaded.
/// shortcut: plugins stay loaded for the process lifetime, reload = restart.
mod shared_lib {
    use std::ffi::{c_char, CString};
    use std::path::Path;

    pub type LanguagesFn = unsafe extern "C" fn() -> *const c_char;

    #[cfg(unix)]
    mod sys {
        use std::ffi::{c_char, c_int, c_void, CStr};

        extern "C" {
            fn dlopen(filename: *const c_char, flags: c_int) -> *mut c_void;
            fn dlsym(handle: *mut c_void, symbol: *const c_char) -> *mut c_void;
            fn dlerror() -> *mut c_char;
        }

        const RTLD_NOW: c_int = 2;
        const RTLD_LOCAL: c_int = 0;

        fn last_error() -> String {
            unsafe {
                let ptr = dlerror();
                if ptr.is_null() {
                    "unknown error".to_string()
                } else {
                    CStr::from_ptr(ptr).to_string_lossy().into_owned()
                }
            }
        }

        pub fn open(name: &CStr) -> Result<*mut c_void, String> {
            let handle = unsafe { dlopen(name.as_ptr(), RTLD_NOW | RTLD_LOCAL) };
            if handle.is_null() { Err(last_error()) } else { Ok(handle) }
        }

        pub fn symbol(handle: *mut c_void, symbol: &CStr) -> Result<*mut c_void, String> {
            let _ = unsafe { dlerror() }; // clear any stale error
            let raw = unsafe { dlsym(handle, symbol.as_ptr()) };
            if raw.is_null() { Err(last_error()) } else { Ok(raw) }
        }
    }

    #[cfg(windows)]
    mod sys {
        use std::ffi::{c_char, c_void, CStr};

        #[link(name = "kernel32")]
        extern "system" {
            fn LoadLibraryA(name: *const c_char) -> *mut c_void;
            fn GetProcAddress(handle: *mut c_void, symbol: *const c_char) -> *mut c_void;
            fn GetLastError() -> u32;
        }

        fn last_error() -> String {
            format!("error code {}", unsafe { GetLastError() })
        }

        pub fn open(name: &CStr) -> Result<*mut c_void, String> {
            let handle = unsafe { LoadLibraryA(name.as_ptr()) };
            if handle.is_null() { Err(last_error()) } else { Ok(handle) }
        }

        pub fn symbol(handle: *mut c_void, symbol: &CStr) -> Result<*mut c_void, String> {
            let raw = unsafe { GetProcAddress(handle, symbol.as_ptr()) };
            if raw.is_null() { Err(last_error()) } else { Ok(raw) }
        }
    }

    fn call_export(path: &Path, export: &str) -> Result<String, String> {
        let name = CString::new(path.to_string_lossy().into_owned())
            .map_err(|_| "path contains NUL".to_string())?;
        let handle = sys::open(&name)?;
        let symbol = CString::new(export).expect("static name");
        let raw = sys::symbol(handle, &symbol)
            .map_err(|error| format!("missing {export}(): {error}"))?;
        let func: LanguagesFn = unsafe { std::mem::transmute(raw) };
        let ptr = unsafe { func() };
        if ptr.is_null() {
            return Err(format!("{export}() returned null"));
        }
        // Copy out immediately: the plugin may free/reuse its buffer after
        // returning (v2 ownership rule; v1 static strings work too).
        let text = unsafe { std::ffi::CStr::from_ptr(ptr) }
            .to_string_lossy()
            .into_owned();
        if text.len() > 1_048_576 {
            return Err(format!("{export}() returned over 1 MiB of JSON"));
        }
        Ok(text)
    }

    /// API v2: optional `fastide_plugin_info()` -> JSON object with
    /// apiVersion/languages/paletteItems. Missing symbol = v1 plugin.
    pub fn plugin_info(path: &Path) -> Result<serde_json::Value, String> {
        let text = call_export(path, "fastide_plugin_info")?;
        let value: serde_json::Value =
            serde_json::from_str(&text).map_err(|error| format!("bad info JSON: {error}"))?;
        let version = value.get("apiVersion").and_then(serde_json::Value::as_u64).unwrap_or(1);
        if version > 2 {
            return Err(format!(
                "plugin apiVersion {version} is newer than this host supports (2)"
            ));
        }
        Ok(value)
    }

    pub fn languages_json(path: &Path) -> Result<String, String> {
        if let Ok(info) = plugin_info(path) {
            if let Some(languages) = info.get("languages") {
                return Ok(languages.to_string());
            }
        }
        call_export(path, "fastide_languages_json")
    }
}

/// Reads every `*.json` manifest in `dir`. Bad files are reported, not fatal.
/// `allowed` (project dirs only) restricts which bare file names may load;
/// `*.palette.json` files are palette manifests, not languages, and are
/// always skipped here.
fn load_dir(
    dir: &Path,
    errors: &mut Vec<String>,
    allowed: Option<&HashSet<String>>,
) -> Vec<Value> {
    let Ok(entries) = fs::read_dir(dir) else {
        return Vec::new();
    };
    let mut paths: Vec<PathBuf> = entries
        .filter_map(|entry| entry.ok().map(|entry| entry.path()))
        .filter(|path| path.extension().is_some_and(|ext| ext == "json"))
        .filter(|path| {
            let name = path.file_name().unwrap_or_default().to_string_lossy();
            !name.ends_with(".palette.json")
                && allowed.is_none_or(|set| set.contains(name.as_ref()))
        })
        .collect();
    paths.sort();

    let mut languages = Vec::new();
    for path in paths {
        let name = path.file_name().unwrap_or_default().to_string_lossy().into_owned();
        let parsed = fs::read_to_string(&path)
            .map_err(|error| error.to_string())
            .and_then(|text| {
                serde_json::from_str::<Value>(&text).map_err(|error| error.to_string())
            });
        let mut manifest = match parsed {
            Ok(manifest) => manifest,
            Err(error) => {
                errors.push(format!("{name}: {error}"));
                continue;
            }
        };
        let id = manifest
            .get("id")
            .and_then(Value::as_str)
            .unwrap_or_default()
            .to_string();
        let extensions = string_list(manifest.get("extensions"));
        if id.is_empty() || extensions.is_empty() {
            errors.push(format!("{name}: needs a non-empty \"id\" and \"extensions\""));
            continue;
        }
        let object = manifest.as_object_mut().expect("manifest is an object");
        object.insert("name".into(), json!(object
            .get("name")
            .and_then(Value::as_str)
            .unwrap_or(&id)));
        object.insert("extensions".into(), json!(extensions));
        object.insert(
            "commentPrefix".into(),
            json!(object
                .get("commentPrefix")
                .and_then(Value::as_str)
                .unwrap_or("#")),
        );
        object.insert("blockCommentStart".into(), json!(object
            .get("blockCommentStart")
            .and_then(Value::as_str)
            .unwrap_or("")));
        object.insert("blockCommentEnd".into(), json!(object
            .get("blockCommentEnd")
            .and_then(Value::as_str)
            .unwrap_or("")));
        object.insert("keywords".into(), json!(string_list(object.get("keywords"))));
        object.insert("builtins".into(), json!(string_list(object.get("builtins"))));
        object.insert("buildCommand".into(), json!(object
            .get("buildCommand")
            .and_then(Value::as_str)
            .unwrap_or("")));
        object.insert("runCommand".into(), json!(object
            .get("runCommand")
            .and_then(Value::as_str)
            .unwrap_or("")));
        object.insert("plugin".into(), json!(true));
        object.insert("file".into(), json!(path.to_string_lossy()));
        languages.push(manifest);
    }
    languages
}


/// Native plugin files in `dir` for this OS (.so/.dll/.dylib).
fn native_paths(dir: &Path) -> Vec<PathBuf> {
    let Ok(entries) = fs::read_dir(dir) else {
        return Vec::new();
    };
    let wanted = if cfg!(windows) {
        "dll"
    } else if cfg!(target_os = "macos") {
        "dylib"
    } else {
        "so"
    };
    let mut paths: Vec<PathBuf> = entries
        .filter_map(|entry| entry.ok().map(|entry| entry.path()))
        .filter(|path| path.extension().is_some_and(|ext| ext == wanted))
        .collect();
    paths.sort();
    paths
}

fn allowed_here(path: &Path, allowed: Option<&HashSet<String>>) -> bool {
    allowed.is_none_or(|set| {
        set.contains(path.file_name().unwrap_or_default().to_string_lossy().as_ref())
    })
}

/// Loads every native plugin in `dir` (gated by `allowed` for project dirs).
/// Bad libraries are reported, not fatal.
/// Accepts a JSON array of languages, one language object, or {"languages": [...]}.
fn load_shared_dir(
    dir: &Path,
    errors: &mut Vec<String>,
    allowed: Option<&HashSet<String>>,
) -> Vec<Value> {
    let paths: Vec<PathBuf> = native_paths(dir)
        .into_iter()
        .filter(|path| allowed_here(path, allowed))
        .collect();

    let mut languages = Vec::new();
    for path in paths {
        let name = path.file_name().unwrap_or_default().to_string_lossy().into_owned();
        let text = match shared_lib::languages_json(&path) {
            Ok(text) => text,
            Err(error) => {
                errors.push(format!("{name}: {error}"));
                continue;
            }
        };
        let parsed: Value = match serde_json::from_str(&text) {
            Ok(value) => value,
            Err(error) => {
                errors.push(format!("{name}: bad JSON from plugin: {error}"));
                continue;
            }
        };
        let items: Vec<Value> = match &parsed {
            Value::Array(items) => items.clone(),
            Value::Object(object) => match object.get("languages").and_then(Value::as_array) {
                Some(items) => items.clone(),
                None => vec![parsed.clone()],
            },
            _ => {
                errors.push(format!("{name}: plugin must return languages as JSON"));
                continue;
            }
        };
        for mut item in items {
            let id = item
                .get("id")
                .and_then(Value::as_str)
                .unwrap_or_default()
                .to_string();
            if id.is_empty() {
                errors.push(format!("{name}: language without an \"id\""));
                continue;
            }
            if let Some(object) = item.as_object_mut() {
                object
                    .entry("name".to_string())
                    .or_insert_with(|| json!(id));
                object.insert("plugin".into(), json!(true));
                object.insert("file".into(), json!(path.to_string_lossy()));
            }
            languages.push(item);
        }
    }
    languages
}

fn builtin_themes() -> Vec<Value> {
    // Keep in sync with Themes::fallback() in cpp/Themes.cpp: the core
    // colours there are identical, and the extra keys below are the values
    // its derivation produces from them (spelled out here for theme files).
    vec![
        json!({
            "id": "dark",
            "name": "Fast Dark",
            "dark": true,
            "ui": {
                "background": "#191d24",
                "foreground": "#d8dde4",
                "accent": "#2f6be0",
                "border": "#2b323d",
                "hover": "#232a35",
                "selection": "#214e7d",
                "scrollbar": "#424d5e",
                "codeBackground": "#14181f",
                "codeForeground": "#d9dfe7",
                "surface": "#1c2129",
                "mutedForeground": "#8c9097",
                "accentForeground": "#ffffff",
                "success": "#89d185",
                "warning": "#e2c08d",
                "error": "#f48771",
                "danger": "#f48771",
                "sidebarBackground": "#1c1c1c",
                "panelBackground": "#1e1e1e",
                "statusBackground": "#252526",
                "statusForeground": "#cccccc",
                "focusRing": "#007acc"
            },
            "editor": {
                "background": "#14181f",
                "text": "#d9dfe7",
                "gutterBackground": "#14181f",
                "gutterText": "#8a94a3",
                "currentLine": "#1b202a",
                "selection": "#264f78",
                "keyword": "#c586c0",
                "builtin": "#4ec9b0",
                "string": "#ce9178",
                "comment": "#6a9955",
                "number": "#b5cea8",
                "function": "#dcdcaa",
                "decorator": "#dcdcaa",
                "selfName": "#569cd6",
                "operatorColor": "#d9dfe7",
                "bracketMatch": "#323a47",
                "searchHighlight": "#6e2f6be0",
                "diagnosticError": "#f48771",
                "diagnosticWarning": "#e2c08d",
                "diagnosticInfo": "#3d8bff",
                "gutterActiveText": "#d9dfe7"
            }
        }),
        json!({
            "id": "light",
            "name": "Fast Light",
            "dark": false,
            "ui": {
                "background": "#f6f4ef",
                "foreground": "#26231f",
                "accent": "#1f5fd0",
                "border": "#ddd6c8",
                "hover": "#ebe7dd",
                "selection": "#1f5fd0",
                "scrollbar": "#bfb8a8",
                "codeBackground": "#ffffff",
                "codeForeground": "#26231f",
                "surface": "#ffffff",
                "mutedForeground": "#696662",
                "accentForeground": "#ffffff",
                "success": "#098658",
                "warning": "#b06000",
                "error": "#a31515",
                "danger": "#a31515",
                "sidebarBackground": "#f3f3f3",
                "panelBackground": "#ffffff",
                "statusBackground": "#ffffff",
                "statusForeground": "#1f1f1f",
                "focusRing": "#0066b8"
            },
            "editor": {
                "background": "#ffffff",
                "text": "#26231f",
                "gutterBackground": "#f6f4ef",
                "gutterText": "#6f6a60",
                "currentLine": "#f1efe8",
                "selection": "#c3dbfc",
                "keyword": "#af00db",
                "builtin": "#267f99",
                "string": "#a31515",
                "comment": "#008000",
                "number": "#098658",
                "function": "#795e26",
                "decorator": "#795e26",
                "selfName": "#2050c8",
                "operatorColor": "#26231f",
                "bracketMatch": "#d9e6f7",
                "searchHighlight": "#5a1f5fd0",
                "diagnosticError": "#a31515",
                "diagnosticWarning": "#b06000",
                "diagnosticInfo": "#1f5fd0",
                "gutterActiveText": "#26231f"
            }
        }),
    ]
}

fn user_theme_dir() -> PathBuf {
    config_base().join("fast-ide").join("themes")
}

/// Validate/sanitize palette items from an untrusted manifest. Templates
/// are inert text the host inserts into the editor; nothing here executes.
fn sanitize_palette_items(items: &[Value]) -> Vec<Value> {
    let mut out = Vec::new();
    for item in items {
        let text = |key: &str| {
            item.get(key)
                .and_then(Value::as_str)
                .unwrap_or_default()
                .trim()
                .to_string()
        };
        let id = text("id");
        let label = text("label");
        let template = text("template");
        let generator: String = text("generator")
            .chars()
            .filter(|c| c.is_ascii_lowercase() || *c == '-')
            .take(16)
            .collect();
        if id.is_empty() || label.is_empty() || template.len() > 8000
            || (template.is_empty() && generator.is_empty())
        {
            continue;
        }
        let icon: String = text("icon")
            .chars()
            .filter(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || *c == '-')
            .take(32)
            .collect();
        let mut category = text("category");
        if category.is_empty() {
            category = "General".to_string();
        }
        let fields: Vec<Value> = item
            .get("fields")
            .and_then(Value::as_array)
            .map(|fields| {
                fields
                    .iter()
                    .filter_map(|field| {
                        let name = field
                            .get("name")
                            .and_then(Value::as_str)
                            .unwrap_or_default()
                            .trim()
                            .to_string();
                        if name.is_empty()
                            || !name
                                .chars()
                                .all(|c| c.is_ascii_alphanumeric() || c == '_')
                        {
                            return None;
                        }
                        let kind = field
                            .get("kind")
                            .and_then(Value::as_str)
                            .unwrap_or("text");
                        let kind = match kind {
                            "url" | "number" | "file" => kind,
                            _ => "text",
                        };
                        Some(json!({
                            "name": name,
                            "kind": kind,
                            "prompt": field.get("prompt").and_then(Value::as_str).unwrap_or(&name),
                            "default": field.get("default").and_then(Value::as_str).unwrap_or(""),
                        }))
                    })
                    .collect()
            })
            .unwrap_or_default();
        out.push(json!({
            "id": id,
            "label": label,
            "icon": icon,
            "category": category,
            "template": template,
            "generator": generator,
            "wrapSelection": item.get("wrapSelection").and_then(Value::as_bool).unwrap_or(false),
            "fields": fields,
        }));
    }
    out
}

fn palette_from_value(id: &str, palette: &Value, file: &str) -> Option<Value> {
    let languages = string_list(palette.get("languages"));
    let items = sanitize_palette_items(palette.get("items").and_then(Value::as_array)?);
    if items.is_empty() {
        return None;
    }
    Some(json!({
        "id": id,
        "languages": languages,
        "items": items,
        "file": file,
    }))
}

/// Loads `*.palette.json` designer manifests in `dir` (gated for project dirs).
fn load_palettes(
    dir: &Path,
    errors: &mut Vec<String>,
    allowed: Option<&HashSet<String>>,
) -> Vec<Value> {
    let Ok(entries) = fs::read_dir(dir) else {
        return Vec::new();
    };
    let mut paths: Vec<PathBuf> = entries
        .filter_map(|entry| entry.ok().map(|entry| entry.path()))
        .filter(|path| {
            path.file_name()
                .unwrap_or_default()
                .to_string_lossy()
                .ends_with(".palette.json")
                && allowed_here(path, allowed)
        })
        .collect();
    paths.sort();

    let mut palettes = Vec::new();
    for path in paths {
        let name = path.file_name().unwrap_or_default().to_string_lossy().into_owned();
        if fs::metadata(&path).map(|m| m.len()).unwrap_or(0) > 262_144 {
            errors.push(format!("{name}: palette manifest over 256 KiB, skipped"));
            continue;
        }
        let parsed = fs::read_to_string(&path)
            .ok()
            .and_then(|text| serde_json::from_str::<Value>(&text).ok());
        let Some(document) = parsed else {
            errors.push(format!("{name}: invalid palette JSON"));
            continue;
        };
        let palette = document.get("palette").unwrap_or(&document);
        let stem = name.trim_end_matches(".palette.json");
        let id = document
            .get("id")
            .and_then(Value::as_str)
            .unwrap_or(stem);
        match palette_from_value(id, palette, &path.to_string_lossy()) {
            Some(value) => palettes.push(value),
            None => errors.push(format!("{name}: no valid palette items")),
        }
    }
    palettes
}

/// Native plugins may contribute palettes via info JSON (paletteItems +
/// paletteLanguages, or a nested "palette" object).
fn load_shared_palettes(
    dir: &Path,
    errors: &mut Vec<String>,
    allowed: Option<&HashSet<String>>,
) -> Vec<Value> {
    let mut palettes = Vec::new();
    for path in native_paths(dir)
        .into_iter()
        .filter(|path| allowed_here(path, allowed))
    {
        let name = path.file_name().unwrap_or_default().to_string_lossy().into_owned();
        let Ok(info) = shared_lib::plugin_info(&path) else {
            continue;
        };
        let mut languages = string_list(info.get("paletteLanguages"));
        if languages.is_empty() {
            if let Some(items) = info.get("languages").and_then(Value::as_array) {
                languages = items
                    .iter()
                    .filter_map(|item| item.get("id").and_then(Value::as_str).map(str::to_string))
                    .collect();
            }
        }
        let fallback = json!({
            "languages": languages,
            "items": info.get("paletteItems").cloned().unwrap_or(Value::Null),
        });
        let palette = info.get("palette").unwrap_or(&fallback);
        let id = info.get("id").and_then(Value::as_str).unwrap_or("native");
        match palette_from_value(id, palette, &path.to_string_lossy()) {
            Some(value) => palettes.push(value),
            None => errors.push(format!("{name}: no valid palette items in plugin info")),
        }
    }
    palettes
}

fn theme_dirs(project_root: &str) -> Vec<PathBuf> {
    let mut dirs = vec![user_theme_dir()];
    if !project_root.is_empty() {
        dirs.push(Path::new(project_root).join(".fast-ide").join("themes"));
    }
    dirs
}

/// Overlay wins; objects merge key by key, everything else replaces.
fn merge(base: &Value, overlay: &Value) -> Value {
    match (base, overlay) {
        (Value::Object(base_map), Value::Object(overlay_map)) => {
            let mut merged = base_map.clone();
            for (key, value) in overlay_map {
                let next = match merged.get(key) {
                    Some(base_value) => merge(base_value, value),
                    None => value.clone(),
                };
                merged.insert(key.clone(), next);
            }
            Value::Object(merged)
        }
        _ => overlay.clone(),
    }
}

fn load_theme_dir(dir: &Path, defaults: &[Value], errors: &mut Vec<String>) -> Vec<Value> {
    let Ok(entries) = fs::read_dir(dir) else {
        return Vec::new();
    };
    let mut paths: Vec<PathBuf> = entries
        .filter_map(|entry| entry.ok().map(|entry| entry.path()))
        .filter(|path| path.extension().is_some_and(|ext| ext == "json"))
        .collect();
    paths.sort();

    let mut themes = Vec::new();
    for path in paths {
        let file_name = path.file_name().unwrap_or_default().to_string_lossy().into_owned();
        let parsed = fs::read_to_string(&path)
            .map_err(|error| error.to_string())
            .and_then(|text| serde_json::from_str::<Value>(&text).map_err(|e| e.to_string()));
        let overlay = match parsed {
            Ok(value) => value,
            Err(error) => {
                errors.push(format!("{file_name}: {error}"));
                continue;
            }
        };
        let id = overlay
            .get("id")
            .and_then(Value::as_str)
            .map(str::to_string)
            .unwrap_or_else(|| {
                Path::new(&file_name)
                    .file_stem()
                    .map(|stem| stem.to_string_lossy().into_owned())
                    .unwrap_or_default()
            });
        if id.is_empty() {
            errors.push(format!("{file_name}: needs an \"id\""));
            continue;
        }
        let dark = overlay.get("dark").and_then(Value::as_bool).unwrap_or(true);
        let base = defaults
            .iter()
            .find(|theme| theme.get("dark").and_then(Value::as_bool) == Some(dark))
            .cloned()
            .unwrap_or_else(|| defaults[0].clone());
        let mut theme = merge(&base, &overlay);
        let object = theme.as_object_mut().expect("theme is an object");
        object.insert("id".into(), json!(id));
        object.insert(
            "name".into(),
            json!(object.get("name").and_then(Value::as_str).unwrap_or(&id)),
        );
        object.insert("file".into(), json!(path.to_string_lossy()));
        themes.push(theme);
    }
    themes
}

impl qobject::PluginHost {
    pub fn languages(&self, project_root: &QString) -> QString {
        // Secure default: no project-local plugins load without the UI's
        // explicit trust decision (see languages_gated).
        self.languages_with(&project_root.to_string(), &HashSet::new())
    }

    pub fn languages_gated(
        &self,
        project_root: &QString,
        allowed: &QString,
    ) -> QString {
        let allowed: HashSet<String> = serde_json::from_str(&allowed.to_string())
            .unwrap_or_default();
        self.languages_with(&project_root.to_string(), &allowed)
    }

    pub fn palettes(&self, project_root: &QString, allowed: &QString) -> QString {
        let root = project_root.to_string();
        let allowed: HashSet<String> = serde_json::from_str(&allowed.to_string())
            .unwrap_or_default();
        let mut errors = Vec::new();
        let dirs = plugin_dirs(&root);
        let mut palettes = Vec::new();
        for (index, dir) in dirs.iter().enumerate() {
            let gate = project_gate(&root, &dirs, index, &allowed);
            palettes.extend(load_palettes(dir, &mut errors, gate));
            palettes.extend(load_shared_palettes(dir, &mut errors, gate));
        }
        let document = json!({"palettes": palettes, "errors": errors});
        QString::from(document.to_string().as_str())
    }

    fn languages_with(&self, root: &str, allowed_project: &HashSet<String>) -> QString {
        let mut errors = Vec::new();
        let mut languages = builtin_languages();
        let dirs = plugin_dirs(root);

        let mut plugins: Vec<Value> = Vec::new();
        for (index, dir) in dirs.iter().enumerate() {
            let gate = project_gate(root, &dirs, index, allowed_project);
            plugins.extend(load_dir(dir, &mut errors, gate));
        }
        // Shared libraries load last so a .so wins over a manifest with the same id.
        for (index, dir) in dirs.iter().enumerate() {
            let gate = project_gate(root, &dirs, index, allowed_project);
            plugins.extend(load_shared_dir(dir, &mut errors, gate));
        }
        for plugin in plugins {
            let id = plugin.get("id").and_then(Value::as_str).unwrap_or_default().to_string();
            // A plugin replaces the built-in language with the same id.
            languages.retain(|language| {
                language.get("id").and_then(Value::as_str) != Some(id.as_str())
            });
            languages.push(plugin);
        }

        let document = json!({
            "languages": languages,
            "directories": dirs.iter().map(|dir| dir.to_string_lossy().into_owned()).collect::<Vec<_>>(),
            "errors": errors,
        });
        QString::from(document.to_string().as_str())
    }

    pub fn expand(
        &self,
        command: &QString,
        file: &QString,
        project_root: &QString,
        interpreter: &QString,
    ) -> QString {
        let file_path = PathBuf::from(file.to_string());
        let dir = file_path
            .parent()
            .map(|path| path.to_string_lossy().into_owned())
            .unwrap_or_default();
        let base = file_path
            .file_stem()
            .map(|stem| stem.to_string_lossy().into_owned())
            .unwrap_or_default();
        let name = file_path
            .file_name()
            .map(|name| name.to_string_lossy().into_owned())
            .unwrap_or_default();
        let ext = file_path
            .extension()
            .map(|ext| ext.to_string_lossy().into_owned())
            .unwrap_or_default();
        let project = if project_root.to_string().is_empty() {
            dir.clone()
        } else {
            project_root.to_string()
        };

        let expanded = command
            .to_string()
            .replace("{file}", &file.to_string())
            .replace("{dir}", &dir)
            .replace("{base}", &base)
            .replace("{name}", &name)
            .replace("{ext}", &ext)
            .replace("{project}", &project)
            .replace("{interpreter}", &interpreter.to_string());
        QString::from(expanded.as_str())
    }

    pub fn themes(&self, project_root: &QString) -> QString {
        let root = project_root.to_string();
        let defaults = builtin_themes();
        let mut themes = defaults.clone();
        let mut errors = Vec::new();
        let dirs = theme_dirs(&root);
        for dir in &dirs {
            for theme in load_theme_dir(dir, &defaults, &mut errors) {
                let id = theme.get("id").and_then(Value::as_str).unwrap_or_default().to_string();
                themes.retain(|existing| {
                    existing.get("id").and_then(Value::as_str) != Some(id.as_str())
                });
                themes.push(theme);
            }
        }
        let document = json!({
            "themes": themes,
            "directories": dirs.iter().map(|dir| dir.to_string_lossy().into_owned()).collect::<Vec<_>>(),
            "errors": errors,
        });
        QString::from(document.to_string().as_str())
    }

    pub fn save_theme(&self, theme_json: &QString) -> QString {
        let document: Value = match serde_json::from_str(&theme_json.to_string()) {
            Ok(value) => value,
            Err(_) => return QString::default(),
        };
        let Some(id) = document.get("id").and_then(Value::as_str) else {
            return QString::default();
        };
        let safe: String = id
            .chars()
            .map(|character| {
                if character.is_ascii_alphanumeric() || character == '-' || character == '_' {
                    character
                } else {
                    '-'
                }
            })
            .collect();
        let directory = user_theme_dir();
        if fs::create_dir_all(&directory).is_err() {
            return QString::default();
        }
        let path = directory.join(format!("{safe}.json"));
        // The stored file carries the id so it replaces the same theme on reload.
        match fs::write(&path, document.to_string()) {
            Ok(()) => QString::from(path.to_string_lossy().into_owned().as_str()),
            Err(_) => QString::default(),
        }
    }

    pub fn user_theme_dir(&self) -> QString {
        QString::from(user_theme_dir().to_string_lossy().into_owned().as_str())
    }

    pub fn user_plugin_dir(&self) -> QString {
        QString::from(user_plugin_dir().to_string_lossy().into_owned().as_str())
    }
}
