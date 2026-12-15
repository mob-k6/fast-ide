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
        #[qinvokable]
        fn languages(&self, project_root: &QString) -> QString;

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

    pub fn languages_json(path: &Path) -> Result<String, String> {
        let name = CString::new(path.to_string_lossy().into_owned())
            .map_err(|_| "path contains NUL".to_string())?;
        let handle = sys::open(&name)?;
        let symbol = CString::new("fastide_languages_json").expect("static name");
        let raw = sys::symbol(handle, &symbol)
            .map_err(|error| format!("missing fastide_languages_json(): {error}"))?;
        let func: LanguagesFn = unsafe { std::mem::transmute(raw) };
        let ptr = unsafe { func() };
        if ptr.is_null() {
            return Err("fastide_languages_json() returned null".to_string());
        }
        Ok(unsafe { std::ffi::CStr::from_ptr(ptr) }.to_string_lossy().into_owned())
    }
}

/// Reads every `*.json` manifest in `dir`. Bad files are reported, not fatal.
fn load_dir(dir: &Path, errors: &mut Vec<String>) -> Vec<Value> {
    let Ok(entries) = fs::read_dir(dir) else {
        return Vec::new();
    };
    let mut paths: Vec<PathBuf> = entries
        .filter_map(|entry| entry.ok().map(|entry| entry.path()))
        .filter(|path| path.extension().is_some_and(|ext| ext == "json"))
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


/// Loads every `*.so` (Linux) / `*.dll` (Windows) plugin in `dir`. Bad
/// libraries are reported, not fatal.
/// Accepts a JSON array of languages, one language object, or {"languages": [...]}.
fn load_shared_dir(dir: &Path, errors: &mut Vec<String>) -> Vec<Value> {
    let Ok(entries) = fs::read_dir(dir) else {
        return Vec::new();
    };
    let wanted = if cfg!(windows) { "dll" } else { "so" };
    let mut paths: Vec<PathBuf> = entries
        .filter_map(|entry| entry.ok().map(|entry| entry.path()))
        .filter(|path| path.extension().is_some_and(|ext| ext == wanted))
        .collect();
    paths.sort();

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
        let root = project_root.to_string();
        let mut errors = Vec::new();
        let mut languages = builtin_languages();
        let dirs = plugin_dirs(&root);

        let mut plugins: Vec<Value> = Vec::new();
        for dir in &dirs {
            plugins.extend(load_dir(dir, &mut errors));
        }
        // Shared libraries load last so a .so wins over a manifest with the same id.
        for dir in &dirs {
            plugins.extend(load_shared_dir(dir, &mut errors));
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
