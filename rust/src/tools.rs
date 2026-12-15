use core::pin::Pin;
use std::io::{BufRead, BufReader, Read};
use std::process::{Command, Stdio};

use cxx_qt::{CxxQtThread, Threading};
use cxx_qt_lib::QString;

#[cxx_qt::bridge(namespace = "python_ide")]
pub mod qobject {
    #[namespace = ""]
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
    }

    impl cxx_qt::Threading for ToolRunner {}

    extern "RustQt" {
        #[qobject]
        type ToolRunner = super::ToolRunnerRust;

        /// Runs an external tool (ruff, pyright, ...) for the IDE's problem panel.
        #[qinvokable]
        fn run(self: Pin<&mut Self>, program: &QString, args: &QString, cwd: &QString);

        #[qsignal]
        fn output(self: Pin<&mut Self>, line: QString);

        #[qsignal]
        fn finished(self: Pin<&mut Self>, code: i32);
    }
}

#[derive(Default)]
pub struct ToolRunnerRust;

fn pump<R: Read + Send + 'static>(reader: Option<R>, qt: CxxQtThread<qobject::ToolRunner>) {
    let Some(reader) = reader else { return };
    std::thread::spawn(move || {
        for line in BufReader::new(reader).lines() {
            let Ok(line) = line else { break };
            if qt
                .queue(move |mut object| {
                    object
                        .as_mut()
                        .output(QString::from(format!("{line}\n").as_str()));
                })
                .is_err()
            {
                break;
            }
        }
    });
}

impl qobject::ToolRunner {
    pub fn run(mut self: Pin<&mut Self>, program: &QString, args: &QString, cwd: &QString) {
        let mut command = Command::new(program.to_string());
        for argument in args.to_string().lines().filter(|line| !line.is_empty()) {
            command.arg(argument);
        }
        if !cwd.is_empty() {
            command.current_dir(cwd.to_string());
        }
        command
            .stdin(Stdio::null())
            .stdout(Stdio::piped())
            .stderr(Stdio::piped());

        match command.spawn() {
            Ok(mut child) => {
                let stdout = child.stdout.take();
                let stderr = child.stderr.take();
                let qt = self.qt_thread();
                pump(stdout, qt.clone());
                pump(stderr, qt.clone());
                std::thread::spawn(move || {
                    let code = child.wait().map(|s| s.code().unwrap_or(-1)).unwrap_or(-1);
                    qt.queue(move |mut object| object.as_mut().finished(code)).ok();
                });
            }
            Err(error) => {
                self.as_mut().output(QString::from(
                    format!("Cannot run {program}: {error}\n").as_str(),
                ));
                self.finished(-1);
            }
        }
    }
}
