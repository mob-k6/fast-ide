use std::fs;
use std::path::PathBuf;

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
        type Settings = super::SettingsRust;

        /// Whole settings document as JSON text (empty string when missing).
        #[qinvokable]
        fn load(&self) -> QString;

        #[qinvokable]
        fn save(&self, json: &QString) -> bool;

        #[qinvokable]
        fn path(&self) -> QString;

        /// Project configuration (.fast-ide/project.json); empty when missing.
        #[qinvokable]
        fn project_load(&self, root: &QString) -> QString;

        #[qinvokable]
        fn project_save(&self, root: &QString, json: &QString) -> bool;

        #[qinvokable]
        fn project_path(&self, root: &QString) -> QString;
    }
}

#[derive(Default)]
pub struct SettingsRust;

fn config_path() -> PathBuf {
    // Platform config dir: %APPDATA% on Windows (HOME is often unset there,
    // which previously wrote settings.json into the working directory),
    // ~/Library/Application Support on macOS, XDG on Linux.
    #[cfg(windows)]
    if let Ok(appdata) = std::env::var("APPDATA") {
        return PathBuf::from(appdata).join("fast-ide").join("settings.json");
    }
    #[cfg(target_os = "macos")]
    if let Ok(home) = std::env::var("HOME") {
        return PathBuf::from(home)
            .join("Library/Application Support/fast-ide/settings.json");
    }
    let base = std::env::var("XDG_CONFIG_HOME")
        .map(PathBuf::from)
        .or_else(|_| std::env::var("HOME").map(|home| PathBuf::from(home).join(".config")))
        .unwrap_or_else(|_| PathBuf::from("."));
    base.join("fast-ide").join("settings.json")
}

impl qobject::Settings {
    pub fn load(&self) -> QString {
        match fs::read_to_string(config_path()) {
            Ok(text) => QString::from(text.as_str()),
            Err(_) => QString::default(),
        }
    }

    pub fn save(&self, json: &QString) -> bool {
        let path = config_path();
        let ok = path
            .parent()
            .map(fs::create_dir_all)
            .map(|result| result.is_ok())
            .unwrap_or(false);
        ok && fs::write(path, json.to_string()).is_ok()
    }

    pub fn path(&self) -> QString {
        QString::from(config_path().to_string_lossy().into_owned().as_str())
    }

    pub fn project_load(&self, root: &QString) -> QString {
        match fs::read_to_string(project_path(&root.to_string())) {
            Ok(text) => QString::from(text.as_str()),
            Err(_) => QString::default(),
        }
    }

    pub fn project_save(&self, root: &QString, json: &QString) -> bool {
        let root = root.to_string();
        if root.is_empty() {
            return false;
        }
        let path = project_path(&root);
        let ok = path
            .parent()
            .map(fs::create_dir_all)
            .map(|result| result.is_ok())
            .unwrap_or(false);
        ok && fs::write(path, json.to_string()).is_ok()
    }

    pub fn project_path(&self, root: &QString) -> QString {
        QString::from(project_path(&root.to_string()).to_string_lossy().into_owned().as_str())
    }
}

fn project_path(root: &str) -> PathBuf {
    PathBuf::from(root).join(".fast-ide").join("project.json")
}
