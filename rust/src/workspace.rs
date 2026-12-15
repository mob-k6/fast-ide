use std::fs;
use std::path::{Path, PathBuf};

use cxx_qt_lib::QString;

#[cxx_qt::bridge(namespace = "python_ide")]
pub mod qobject {
    #[namespace = ""]
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
    }

    extern "RustQt" {
        #[qobject]
        type Workspace = super::WorkspaceRust;

        #[qinvokable]
        fn read_file(&self, path: &QString) -> QString;

        /// Empty string on success, otherwise the error message.
        #[qinvokable]
        fn write_file(&self, path: &QString, text: &QString) -> QString;

        #[qinvokable]
        fn create_file(&self, path: &QString) -> QString;

        #[qinvokable]
        fn create_dir(&self, path: &QString) -> QString;

        #[qinvokable]
        fn rename_path(&self, from: &QString, to: &QString) -> QString;

        #[qinvokable]
        fn delete_path(&self, path: &QString) -> QString;

        /// Final path component, used for window and run labels.
        #[qinvokable]
        fn base_name(&self, path: &QString) -> QString;

        #[qinvokable]
        fn path_exists(&self, path: &QString) -> bool;

        /// Project-wide text search, one `path:line: text` result per line.
        #[qinvokable]
        fn search(&self, root: &QString, needle: &QString, case_sensitive: bool) -> QString;
    }
}

#[derive(Default)]
pub struct WorkspaceRust;

impl qobject::Workspace {
    pub fn read_file(&self, path: &QString) -> QString {
        match fs::read_to_string(path.to_string()) {
            Ok(text) => QString::from(text.as_str()),
            Err(_) => QString::default(),
        }
    }

    pub fn write_file(&self, path: &QString, text: &QString) -> QString {
        let path = path.to_string();
        let result = if let Some(parent) = Path::new(&path).parent() {
            fs::create_dir_all(parent).and_then(|_| fs::write(&path, text.to_string()))
        } else {
            fs::write(&path, text.to_string())
        };
        match result {
            Ok(()) => QString::default(),
            Err(error) => QString::from(format!("{error}").as_str()),
        }
    }

    pub fn create_file(&self, path: &QString) -> QString {
        match fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(path.to_string())
        {
            Ok(_) => QString::default(),
            Err(error) => QString::from(format!("{error}").as_str()),
        }
    }

    pub fn create_dir(&self, path: &QString) -> QString {
        match fs::create_dir_all(path.to_string()) {
            Ok(()) => QString::default(),
            Err(error) => QString::from(format!("{error}").as_str()),
        }
    }

    pub fn rename_path(&self, from: &QString, to: &QString) -> QString {
        match fs::rename(from.to_string(), to.to_string()) {
            Ok(()) => QString::default(),
            Err(error) => QString::from(format!("{error}").as_str()),
        }
    }

    pub fn delete_path(&self, path: &QString) -> QString {
        let path = path.to_string();
        let result = if Path::new(&path).is_dir() {
            fs::remove_dir_all(&path)
        } else {
            fs::remove_file(&path)
        };
        match result {
            Ok(()) => QString::default(),
            Err(error) => QString::from(format!("{error}").as_str()),
        }
    }

    pub fn base_name(&self, path: &QString) -> QString {
        let text = path.to_string();
        let path = Path::new(&text);
        let name = path
            .file_name()
            .map(|name| name.to_string_lossy().into_owned())
            .unwrap_or_default();
        QString::from(name.as_str())
    }

    pub fn path_exists(&self, path: &QString) -> bool {
        Path::new(&path.to_string()).exists()
    }

    pub fn search(&self, root: &QString, needle: &QString, case_sensitive: bool) -> QString {
        let needle = needle.to_string();
        if needle.is_empty() {
            return QString::default();
        }
        let needle_match = if case_sensitive {
            needle.clone()
        } else {
            needle.to_lowercase()
        };
        let mut results: Vec<String> = Vec::new();
        let mut stack = vec![PathBuf::from(root.to_string())];
        let mut files_seen = 0;
        while let Some(dir) = stack.pop() {
            let Ok(entries) = fs::read_dir(&dir) else { continue };
            for entry in entries.flatten() {
                let path = entry.path();
                if path.is_dir() {
                    let name = entry.file_name().to_string_lossy().into_owned();
                    if !name.starts_with('.') && name != "venv" && name != "__pycache__" {
                        stack.push(path);
                    }
                    continue;
                }
                if files_seen > 2000 || path.metadata().map(|m| m.len() > 2_000_000).unwrap_or(true) {
                    continue;
                }
                files_seen += 1;
                let Ok(text) = fs::read_to_string(&path) else { continue };
                for (index, line) in text.lines().enumerate() {
                    let haystack = if case_sensitive { line.to_owned() } else { line.to_lowercase() };
                    if haystack.contains(&needle_match) {
                        results.push(format!("{}:{}: {}", path.display(), index + 1, line.trim()));
                        if results.len() >= 500 {
                            break;
                        }
                    }
                }
                if results.len() >= 500 {
                    break;
                }
            }
            if results.len() >= 500 {
                break;
            }
        }
        QString::from(results.join("\n").as_str())
    }
}
