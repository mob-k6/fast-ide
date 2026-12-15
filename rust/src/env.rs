use core::pin::Pin;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use cxx_qt::Threading;
use cxx_qt_lib::QString;

#[cxx_qt::bridge(namespace = "python_ide")]
pub mod qobject {
    #[namespace = ""]
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
    }

    impl cxx_qt::Threading for Environment {}

    extern "RustQt" {
        #[qobject]
        type Environment = super::EnvironmentRust;

        /// Interpreters found on PATH and in the project, newline separated.
        #[qinvokable]
        fn detect(&self, project_dir: &QString) -> QString;

        #[qinvokable]
        fn create_venv(self: Pin<&mut Self>, base: &QString, target: &QString);

        #[qinvokable]
        fn install_packages(self: Pin<&mut Self>, interpreter: &QString, requirement: &QString);

        #[qsignal]
        fn venv_created(self: Pin<&mut Self>, ok: bool, message: QString);

        #[qsignal]
        fn packages_finished(self: Pin<&mut Self>, ok: bool, message: QString);
    }
}

#[derive(Default)]
pub struct EnvironmentRust;

fn is_python_name(name: &str) -> bool {
    name == "python" || name == "python3" || (name.starts_with("python3.") && name[7..].chars().all(|c| c.is_ascii_digit()))
}

fn collect_from_dir(dir: &Path, found: &mut Vec<PathBuf>) {
    let Ok(entries) = fs::read_dir(dir) else { return };
    for entry in entries.flatten() {
        let path = entry.path();
        let name = entry.file_name().to_string_lossy().into_owned();
        if path.is_file() && is_python_name(&name) && !found.contains(&path) {
            found.push(path);
        }
    }
}

impl qobject::Environment {
    pub fn detect(&self, project_dir: &QString) -> QString {
        let mut found: Vec<PathBuf> = Vec::new();

        if let Ok(path) = std::env::var("PATH") {
            for dir in path.split(':') {
                collect_from_dir(Path::new(dir), &mut found);
            }
        }
        for dir in ["/usr/bin", "/usr/local/bin", "/bin"] {
            collect_from_dir(Path::new(dir), &mut found);
        }
        for venv in [".venv", "venv", "env"] {
            let bin = Path::new(&project_dir.to_string()).join(venv).join("bin");
            for name in ["python3", "python"] {
                let candidate = bin.join(name);
                if candidate.is_file() && !found.contains(&candidate) {
                    found.push(candidate);
                }
            }
        }

        found.sort();
        let text = found
            .iter()
            .map(|path| path.to_string_lossy().into_owned())
            .collect::<Vec<_>>()
            .join("\n");
        QString::from(text.as_str())
    }

    pub fn create_venv(self: Pin<&mut Self>, base: &QString, target: &QString) {
        let base = base.to_string();
        let target = target.to_string();
        let qt = self.qt_thread();
        std::thread::spawn(move || {
            let output = Command::new(&base)
                .args(["-m", "venv"])
                .arg(&target)
                .stdin(Stdio::null())
                .output();
            let (ok, message) = match output {
                Ok(output) if output.status.success() => (true, format!("Created virtual environment at {target}")),
                Ok(output) => (
                    false,
                    format!(
                        "{}{}",
                        String::from_utf8_lossy(&output.stdout),
                        String::from_utf8_lossy(&output.stderr)
                    ),
                ),
                Err(error) => (false, format!("Cannot run {base}: {error}")),
            };
            qt.queue(move |mut object| {
                object
                    .as_mut()
                    .venv_created(ok, QString::from(message.as_str()));
            })
            .ok();
        });
    }

    /// Installs one requirement spec (may include `-r requirements.txt`).
    pub fn install_packages(self: Pin<&mut Self>, interpreter: &QString, requirement: &QString) {
        let interpreter = interpreter.to_string();
        let requirement = requirement.to_string();
        let qt = self.qt_thread();
        std::thread::spawn(move || {
            let output = Command::new(&interpreter)
                .args(["-m", "pip", "install"])
                .arg(&requirement)
                .stdin(Stdio::null())
                .output();
            let (ok, message) = match output {
                Ok(output) if output.status.success() => {
                    (true, format!("Installed {requirement}"))
                }
                Ok(output) => (
                    false,
                    format!(
                        "{}{}",
                        String::from_utf8_lossy(&output.stdout),
                        String::from_utf8_lossy(&output.stderr)
                    ),
                ),
                Err(error) => (false, format!("Cannot run {interpreter}: {error}")),
            };
            qt.queue(move |mut object| {
                object
                    .as_mut()
                    .packages_finished(ok, QString::from(message.as_str()));
            })
            .ok();
        });
    }
}
