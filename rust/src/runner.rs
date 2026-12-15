use core::pin::Pin;
use std::io::{BufRead, BufReader, Read, Write};
use std::process::{Child, ChildStdin, Command, Stdio};
use std::sync::{Arc, Mutex};
use std::time::Duration;

use cxx_qt::{CxxQtThread, CxxQtType, Threading};
use cxx_qt_lib::QString;

#[cxx_qt::bridge(namespace = "python_ide")]
pub mod qobject {
    #[namespace = ""]
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
    }

    impl cxx_qt::Threading for Runner {}

    extern "RustQt" {
        #[qobject]
        type Runner = super::RunnerRust;

        /// Run a script. `args` is newline separated (one argument per line).
        #[qinvokable]
        fn run(
            self: Pin<&mut Self>,
            interpreter: &QString,
            script: &QString,
            args: &QString,
            cwd: &QString,
        );

        /// Run a shell command (compiled programs, build steps).
        #[qinvokable]
        fn run_shell(self: Pin<&mut Self>, command: &QString, cwd: &QString);

        /// Run a code snippet with `python -c`.
        #[qinvokable]
        fn run_snippet(self: Pin<&mut Self>, interpreter: &QString, code: &QString, cwd: &QString);

        #[qinvokable]
        fn stop(&self);

        #[qinvokable]
        fn console_start(self: Pin<&mut Self>, interpreter: &QString, cwd: &QString);

        /// Start the integrated shell ($SHELL, falling back to /bin/sh).
        #[qinvokable]
        fn terminal_start(self: Pin<&mut Self>, cwd: &QString);

        #[qinvokable]
        fn console_input(&self, line: &QString);

        #[qinvokable]
        fn console_stop(&self);

        /// Program stdout/stderr, one line at a time.
        #[qsignal]
        fn output(self: Pin<&mut Self>, chunk: QString, is_stderr: bool);

        #[qsignal]
        fn finished(self: Pin<&mut Self>, code: i32);

        #[qsignal]
        fn console_output(self: Pin<&mut Self>, chunk: QString);

        #[qsignal]
        fn console_finished(self: Pin<&mut Self>, code: i32);
    }
}

#[derive(Default)]
pub struct RunnerRust {
    child: Arc<Mutex<Option<Child>>>,
    console: Arc<Mutex<Option<Child>>>,
    console_in: Arc<Mutex<Option<ChildStdin>>>,
}

fn pump<R: Read + Send + 'static>(
    reader: Option<R>,
    qt: CxxQtThread<qobject::Runner>,
    is_stderr: bool,
) {
    let Some(reader) = reader else {
        return;
    };
    std::thread::spawn(move || {
        for line in BufReader::new(reader).lines() {
            let Ok(line) = line else { break };
            let text = format!("{line}\n");
            let queued = qt.queue(move |mut object| {
                object
                    .as_mut()
                    .output(QString::from(text.as_str()), is_stderr);
            });
            if queued.is_err() {
                break;
            }
        }
    });
}

fn pump_console<R: Read + Send + 'static>(reader: Option<R>, qt: CxxQtThread<qobject::Runner>) {
    let Some(reader) = reader else {
        return;
    };
    std::thread::spawn(move || {
        let mut reader = BufReader::new(reader);
        let mut buffer = Vec::new();
        loop {
            buffer.clear();
            match reader.read_until(b'\n', &mut buffer) {
                Ok(0) | Err(_) => break,
                Ok(_) => {
                    let text = String::from_utf8_lossy(&buffer).into_owned();
                    let queued = qt.queue(move |mut object| {
                        object.as_mut().console_output(QString::from(text.as_str()));
                    });
                    if queued.is_err() {
                        break;
                    }
                }
            }
        }
    });
}

/// Polls the child every 40ms because the same lock must stay free for stop().
/// shortcut: full process trees are not killed, only the direct child.
fn watch(
    slot: Arc<Mutex<Option<Child>>>,
    qt: CxxQtThread<qobject::Runner>,
    console: bool,
) {
    std::thread::spawn(move || {
        loop {
            std::thread::sleep(Duration::from_millis(40));
            let mut guard = slot.lock().unwrap();
            let status = match guard.as_mut() {
                Some(child) => child.try_wait().ok().flatten(),
                None => {
                    drop(guard);
                    qt.queue(move |mut object| {
                        if console {
                            object.as_mut().console_finished(-1);
                        } else {
                            object.as_mut().finished(-1);
                        }
                    })
                    .ok();
                    return;
                }
            };
            if let Some(status) = status {
                *guard = None;
                drop(guard);
                let code = status.code().unwrap_or(-1);
                qt.queue(move |mut object| {
                    if console {
                        object.as_mut().console_finished(code);
                    } else {
                        object.as_mut().finished(code);
                    }
                })
                .ok();
                return;
            }
        }
    });
}

impl qobject::Runner {
    pub fn run(
        mut self: Pin<&mut Self>,
        interpreter: &QString,
        script: &QString,
        args: &QString,
        cwd: &QString,
    ) {
        if self.rust().child.lock().unwrap().is_some() {
            self.output(
                QString::from("A program is already running.\n"),
                true,
            );
            return;
        }
        let mut command = Command::new(interpreter.to_string());
        command.arg("-u").arg(script.to_string());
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
                let slot = self.rust().child.clone();
                *slot.lock().unwrap() = Some(child);
                pump(stdout, qt.clone(), false);
                pump(stderr, qt.clone(), true);
                watch(slot, qt, false);
            }
            Err(error) => {
                self.as_mut().output(
                    QString::from(format!("Cannot start {interpreter}: {error}\n").as_str()),
                    true,
                );
                self.finished(-1);
            }
        }
    }

    pub fn run_shell(mut self: Pin<&mut Self>, command_line: &QString, cwd: &QString) {
        if self.rust().child.lock().unwrap().is_some() {
            self.output(
                QString::from("A program is already running.\n"),
                true,
            );
            return;
        }
        let mut command = Command::new("/bin/sh");
        command.arg("-c").arg(command_line.to_string());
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
                let slot = self.rust().child.clone();
                *slot.lock().unwrap() = Some(child);
                pump(stdout, qt.clone(), false);
                pump(stderr, qt.clone(), true);
                watch(slot, qt, false);
            }
            Err(error) => {
                self.as_mut().output(
                    QString::from(format!("Cannot start program: {error}\n").as_str()),
                    true,
                );
                self.finished(-1);
            }
        }
    }

    pub fn run_snippet(mut self: Pin<&mut Self>, interpreter: &QString, code: &QString, cwd: &QString) {        if self.rust().child.lock().unwrap().is_some() {
            self.output(
                QString::from("A program is already running.\n"),
                true,
            );
            return;
        }
        let mut command = Command::new(interpreter.to_string());
        command.arg("-u").arg("-c").arg(code.to_string());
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
                let slot = self.rust().child.clone();
                *slot.lock().unwrap() = Some(child);
                pump(stdout, qt.clone(), false);
                pump(stderr, qt.clone(), true);
                watch(slot, qt, false);
            }
            Err(error) => {
                self.as_mut().output(
                    QString::from(format!("Cannot start {interpreter}: {error}\n").as_str()),
                    true,
                );
                self.finished(-1);
            }
        }
    }

    pub fn stop(&self) {
        if let Some(child) = self.rust().child.lock().unwrap().as_mut() {
            let _ = child.kill();
        }
    }

    pub fn terminal_start(self: Pin<&mut Self>, cwd: &QString) {
        if self.rust().console.lock().unwrap().is_some() {
            self.console_output(QString::from("Terminal is already running.\n"));
            return;
        }
        let shell = std::env::var("SHELL").unwrap_or_else(|_| "/bin/sh".to_string());
        let mut command = Command::new(&shell);
        command
            .stdin(Stdio::piped())
            .stdout(Stdio::piped())
            .stderr(Stdio::piped());
        if !cwd.is_empty() {
            command.current_dir(cwd.to_string());
        }
        match command.spawn() {
            Ok(mut child) => {
                let stdout = child.stdout.take();
                let stderr = child.stderr.take();
                let stdin = child.stdin.take();
                let qt = self.qt_thread();
                let slot = self.rust().console.clone();
                let input = self.rust().console_in.clone();
                *slot.lock().unwrap() = Some(child);
                *input.lock().unwrap() = stdin;
                pump_console(stdout, qt.clone());
                pump_console(stderr, qt.clone());
                watch(slot, qt, true);
            }
            Err(error) => {
                self.console_output(QString::from(
                    format!("Cannot start {shell}: {error}\n").as_str(),
                ));
            }
        }
    }

    pub fn console_start(self: Pin<&mut Self>, interpreter: &QString, cwd: &QString) {
        if self.rust().console.lock().unwrap().is_some() {
            self.console_output(QString::from("Console is already running.\n"));
            return;
        }
        let mut command = Command::new(interpreter.to_string());
        command
            .arg("-u")
            .arg("-i")
            .stdin(Stdio::piped())
            .stdout(Stdio::piped())
            .stderr(Stdio::piped());
        if !cwd.is_empty() {
            command.current_dir(cwd.to_string());
        }
        match command.spawn() {
            Ok(mut child) => {
                let stdout = child.stdout.take();
                let stderr = child.stderr.take();
                let stdin = child.stdin.take();
                let qt = self.qt_thread();
                let slot = self.rust().console.clone();
                let input = self.rust().console_in.clone();
                *slot.lock().unwrap() = Some(child);
                *input.lock().unwrap() = stdin;
                pump_console(stdout, qt.clone());
                pump_console(stderr, qt.clone());
                watch(slot, qt, true);
            }
            Err(error) => {
                self.console_output(QString::from(
                    format!("Cannot start {interpreter}: {error}\n").as_str(),
                ));
            }
        }
    }

    pub fn console_input(&self, line: &QString) {
        if let Some(stdin) = self.rust().console_in.lock().unwrap().as_mut() {
            let mut text = line.to_string();
            text.push('\n');
            let _ = stdin.write_all(text.as_bytes());
            let _ = stdin.flush();
        }
    }

    pub fn console_stop(&self) {
        if let Some(child) = self.rust().console.lock().unwrap().as_mut() {
            let _ = child.kill();
        }
        *self.rust().console_in.lock().unwrap() = None;
    }
}
