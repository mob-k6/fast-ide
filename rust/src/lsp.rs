use core::pin::Pin;
use std::collections::HashMap;
use std::io::{BufRead, BufReader, Read, Write};
use std::process::{Child, ChildStdin, Command, Stdio};
use std::sync::{Arc, Mutex};
use std::time::Duration;

use cxx_qt::{CxxQtThread, CxxQtType, Threading};
use cxx_qt_lib::QString;
use serde_json::{json, Value};

#[cxx_qt::bridge(namespace = "python_ide")]
pub mod qobject {
    #[namespace = ""]
    unsafe extern "C++" {
        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;
    }

    impl cxx_qt::Threading for LspClient {}

    extern "RustQt" {
        #[qobject]
        type LspClient = super::LspRust;

        /// Start a language server (`server` is a command line, split on
        /// whitespace) rooted at the project folder.
        #[qinvokable]
        fn start(self: Pin<&mut Self>, server: &QString, root: &QString);

        #[qinvokable]
        fn stop(&self);

        #[qinvokable]
        fn open_file(&self, path: &QString, text: &QString);

        #[qinvokable]
        fn change_file(&self, path: &QString, text: &QString);

        #[qinvokable]
        fn close_file(&self, path: &QString);

        #[qinvokable]
        fn goto_definition(&self, path: &QString, line: i32, character: i32);

        #[qinvokable]
        fn find_references(&self, path: &QString, line: i32, character: i32);

        #[qinvokable]
        fn hover(&self, path: &QString, line: i32, character: i32);

        #[qinvokable]
        fn completion(&self, path: &QString, line: i32, character: i32);

        #[qinvokable]
        fn rename(&self, path: &QString, line: i32, character: i32, new_name: &QString);

        /// publishDiagnostics: file path + JSON array of diagnostics.
        #[qsignal]
        fn diagnostics(self: Pin<&mut Self>, path: QString, diagnostics: QString);

        /// JSON array of locations (definition).
        #[qsignal]
        fn definition_result(self: Pin<&mut Self>, locations: QString);

        /// JSON array of locations (references).
        #[qsignal]
        fn references_result(self: Pin<&mut Self>, locations: QString);

        /// Raw hover result JSON.
        #[qsignal]
        fn hover_result(self: Pin<&mut Self>, contents: QString);

        /// Raw completion result JSON (array or CompletionList).
        #[qsignal]
        fn completion_result(self: Pin<&mut Self>, items: QString);

        /// Raw WorkspaceEdit JSON.
        #[qsignal]
        fn rename_result(self: Pin<&mut Self>, edit: QString);

        /// window/showMessage text and fatal errors (start failures).
        #[qsignal]
        fn server_message(self: Pin<&mut Self>, text: QString);

        #[qsignal]
        fn exited(self: Pin<&mut Self>, code: i32);
    }
}

#[derive(Default)]
pub struct LspRust {
    child: Arc<Mutex<Option<Child>>>,
    stdin: Arc<Mutex<Option<ChildStdin>>>,
    next_id: Arc<Mutex<i64>>,
    generation: Arc<Mutex<i64>>,
    pending: Arc<Mutex<HashMap<i64, String>>>,
    versions: Arc<Mutex<HashMap<String, i64>>>,
    // True once the initialize response arrived and `initialized` was sent.
    // Strict servers (rust-analyzer) exit if any other message arrives first,
    // so notifications/requests queue here until then and flush in order.
    ready: Arc<Mutex<bool>>,
    queued: Arc<Mutex<Vec<Value>>>,
}

fn uri_of(path: &str) -> String {
    let mut encoded = String::from("file://");
    for byte in path.bytes() {
        match byte {
            // Windows separators become '/' in file URIs.
            b'\\' => encoded.push('/'),
            b'A'..=b'Z' | b'a'..=b'z' | b'0'..=b'9' | b'-' | b'_' | b'.' | b'~' | b'/' | b':' => {
                encoded.push(byte as char)
            }
            _ => encoded.push_str(&format!("%{byte:02X}")),
        }
    }
    encoded
}

fn path_of(uri: &str) -> String {
    let rest = uri.strip_prefix("file://").unwrap_or(uri);
    let bytes = rest.as_bytes();
    let mut out = Vec::with_capacity(bytes.len());
    let mut index = 0;
    while index < bytes.len() {
        if bytes[index] == b'%' && index + 2 < bytes.len() {
            let hex = std::str::from_utf8(&bytes[index + 1..index + 3]).unwrap_or("");
            if let Ok(value) = u8::from_str_radix(hex, 16) {
                out.push(value);
                index += 3;
                continue;
            }
        }
        out.push(bytes[index]);
        index += 1;
    }
    String::from_utf8_lossy(&out).into_owned()
}

fn language_id(path: &str) -> &'static str {
    let ext = path.rsplit('.').next().unwrap_or("");
    match ext {
        "py" | "pyi" => "python",
        "c" => "c",
        "cpp" | "cc" | "cxx" | "hpp" | "hh" | "hxx" | "h" => "cpp",
        "rs" => "rust",
        _ => "plaintext",
    }
}

fn send(stdin: &Arc<Mutex<Option<ChildStdin>>>, message: &Value) {
    let body = message.to_string();
    let frame = format!("Content-Length: {}\r\n\r\n{}", body.len(), body);
    if let Some(stdin) = stdin.lock().unwrap().as_mut() {
        let _ = stdin.write_all(frame.as_bytes());
        let _ = stdin.flush();
    }
}

fn notify(slots: &LspSlots, method: &str, params: Value) {
    let message = json!({"jsonrpc": "2.0", "method": method, "params": params});
    let bypass = method == "initialized" || method == "shutdown" || method == "exit";
    if !bypass && !*slots.ready.lock().unwrap() {
        slots.queued.lock().unwrap().push(message);
        return;
    }
    send(&slots.stdin, &message);
}

fn request(slots: &LspSlots, kind: &str, method: &str, params: Value) -> i64 {
    let id = {
        let mut guard = slots.next_id.lock().unwrap();
        *guard += 1;
        *guard
    };
    slots.pending.lock().unwrap().insert(id, kind.to_string());
    let message = json!({"jsonrpc": "2.0", "id": id, "method": method, "params": params});
    if kind != "initialize" && !*slots.ready.lock().unwrap() {
        slots.queued.lock().unwrap().push(message);
        return id;
    }
    send(&slots.stdin, &message);
    id
}

#[derive(Clone)]
struct LspSlots {
    stdin: Arc<Mutex<Option<ChildStdin>>>,
    next_id: Arc<Mutex<i64>>,
    generation: Arc<Mutex<i64>>,
    pending: Arc<Mutex<HashMap<i64, String>>>,
    versions: Arc<Mutex<HashMap<String, i64>>>,
    ready: Arc<Mutex<bool>>,
    queued: Arc<Mutex<Vec<Value>>>,
}

fn read_messages<R: Read + Send + 'static>(
    reader: R,
    slots: LspSlots,
    qt: CxxQtThread<qobject::LspClient>,
) {
    std::thread::spawn(move || {
        let mut buffered = BufReader::new(reader);
        loop {
            let mut length: usize = 0;
            let mut header = String::new();
            let mut saw_header = false;
            loop {
                header.clear();
                match buffered.read_line(&mut header) {
                    Ok(0) | Err(_) => return,
                    Ok(_) => {}
                }
                let line = header.trim_end();
                if line.is_empty() {
                    break;
                }
                saw_header = true;
                if let Some(value) = line.to_ascii_lowercase().strip_prefix("content-length:") {
                    length = value.trim().parse().unwrap_or(0);
                }
            }
            if !saw_header || length == 0 {
                return;
            }
            let mut body = vec![0u8; length];
            if buffered.read_exact(&mut body).is_err() {
                return;
            }
            let Ok(message) = serde_json::from_slice::<Value>(&body) else {
                continue;
            };
            handle(&message, &slots, &qt);
        }
    });
}

fn handle(message: &Value, slots: &LspSlots, qt: &CxxQtThread<qobject::LspClient>) {
    let method = message.get("method").and_then(Value::as_str);
    let id = message.get("id").and_then(Value::as_i64);

    if let (Some(method), Some(id)) = (method, id) {
        // Server -> client request: answer so the server never blocks on us.
        let result = if method.contains("configuration") {
            json!([null])
        } else {
            Value::Null
        };
        send(&slots.stdin, &json!({"jsonrpc": "2.0", "id": id, "result": result}));
        return;
    }

    if let Some(method) = method {
        let params = message.get("params").cloned().unwrap_or(Value::Null);
        match method {
            "textDocument/publishDiagnostics" => {
                let uri = params.get("uri").and_then(Value::as_str).unwrap_or_default();
                let path = path_of(uri);
                let diagnostics = params
                    .get("diagnostics")
                    .map(Value::to_string)
                    .unwrap_or_else(|| "[]".to_string());
                let _ = qt.queue(move |mut object| {
                    object.as_mut().diagnostics(QString::from(path.as_str()), QString::from(diagnostics.as_str()));
                });
            }
            "window/showMessage" => {
                let text = params.get("message").and_then(Value::as_str).unwrap_or_default().to_string();
                let _ = qt.queue(move |mut object| {
                    object.as_mut().server_message(QString::from(text.as_str()));
                });
            }
            _ => {}
        }
        return;
    }

    if let Some(id) = id {
        let kind = slots.pending.lock().unwrap().remove(&id);
        let Some(kind) = kind else { return };
        if kind == "initialize" {
            *slots.ready.lock().unwrap() = true;
            notify(slots, "initialized", json!({}));
            let queued: Vec<Value> = std::mem::take(&mut *slots.queued.lock().unwrap());
            for message in &queued {
                send(&slots.stdin, message);
            }
            return;
        }
        if let Some(error) = message.get("error") {
            let text = format!("LSP {kind} failed: {error}");
            let _ = qt.queue(move |mut object| {
                object.as_mut().server_message(QString::from(text.as_str()));
            });
            return;
        }
        let result = message.get("result").cloned().unwrap_or(Value::Null);
        let text = result.to_string();
        let queued = qt.queue(move |mut object| {
            let object = object.as_mut();
            match kind.as_str() {
                "definition" => object.definition_result(QString::from(text.as_str())),
                "references" => object.references_result(QString::from(text.as_str())),
                "hover" => object.hover_result(QString::from(text.as_str())),
                "completion" => object.completion_result(QString::from(text.as_str())),
                _ => object.rename_result(QString::from(text.as_str())),
            }
        });
        let _ = queued;
    }
}

fn watch_child(
    slot: Arc<Mutex<Option<Child>>>,
    stdin: Arc<Mutex<Option<ChildStdin>>>,
    generation: Arc<Mutex<i64>>,
    my_generation: i64,
    qt: CxxQtThread<qobject::LspClient>,
) {
    std::thread::spawn(move || loop {
        std::thread::sleep(Duration::from_millis(40));
        let mut guard = slot.lock().unwrap();
        let Some(child) = guard.as_mut() else {
            return;
        };
        match child.try_wait() {
            Ok(Some(status)) => {
                *guard = None;
                drop(guard);
                *stdin.lock().unwrap() = None;
                // Only report the exit of the current server generation.
                if *generation.lock().unwrap() == my_generation {
                    let code = status.code().unwrap_or(-1);
                    let _ = qt.queue(move |mut object| object.as_mut().exited(code));
                }
                return;
            }
            Ok(None) => {}
            Err(_) => return,
        }
    });
}

impl qobject::LspClient {
    pub fn start(mut self: Pin<&mut Self>, server: &QString, root: &QString) {
        let command_line = server.to_string();
        let root = root.to_string();
        if command_line.trim().is_empty() {
            return;
        }
        if self.rust().child.lock().unwrap().is_some() {
            self.stop();
        }
        let mut parts = command_line.split_whitespace();
        let program = parts.next().unwrap_or_default().to_string();
        let args: Vec<String> = parts.map(str::to_string).collect();
        let mut command = Command::new(&program);
        command.args(&args).stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::piped());
        if !root.is_empty() {
            command.current_dir(&root);
        }
        match command.spawn() {
            Ok(mut child) => {
                let stdout = child.stdout.take();
                let stderr = child.stderr.take();
                let stdin = child.stdin.take();
                let qt = self.qt_thread();
                let my_generation = {
                    let mut guard = self.rust().generation.lock().unwrap();
                    *guard += 1;
                    *guard
                };
                let slots = LspSlots {
                    stdin: self.rust().stdin.clone(),
                    next_id: self.rust().next_id.clone(),
                    generation: self.rust().generation.clone(),
                    pending: self.rust().pending.clone(),
                    versions: self.rust().versions.clone(),
                    ready: self.rust().ready.clone(),
                    queued: self.rust().queued.clone(),
                };
                *self.rust().child.lock().unwrap() = Some(child);
                *slots.stdin.lock().unwrap() = stdin;
                slots.pending.lock().unwrap().clear();
                slots.versions.lock().unwrap().clear();
                *slots.ready.lock().unwrap() = false;
                slots.queued.lock().unwrap().clear();
                if let Some(stdout) = stdout {
                    read_messages(stdout, slots.clone(), qt.clone());
                }
                if let Some(stderr) = stderr {
                    let qt = qt.clone();
                    std::thread::spawn(move || {
                        for line in BufReader::new(stderr).lines().flatten() {
                            let text = format!("[lsp] {line}");
                            if qt.queue(move |mut object| {
                                object.as_mut().server_message(QString::from(text.as_str()));
                            }).is_err() { break; }
                        }
                    });
                }
                watch_child(self.rust().child.clone(), slots.stdin.clone(),
                            slots.generation.clone(), my_generation, qt.clone());
                let root_uri = if root.is_empty() {
                    Value::Null
                } else {
                    json!(uri_of(&root))
                };
                request(&slots, "initialize", "initialize", json!({
                    "processId": null,
                    "rootUri": root_uri,
                    "capabilities": {
                        "textDocument": {
                            "synchronization": {"didOpen": true, "didChange": 1},
                            "definition": {"dynamicRegistration": false},
                            "references": {"dynamicRegistration": false},
                            "hover": {"dynamicRegistration": false, "contentFormat": ["plaintext", "markdown"]},
                            // snippetSupport false: servers return plain insertText,
                            // which the editor can insert without snippet expansion.
                            "completion": {"dynamicRegistration": false, "completionItem": {"snippetSupport": false}},
                            "rename": {"dynamicRegistration": false, "prepareSupportDefaultBehavior": 1},
                            "documentSymbol": {"dynamicRegistration": false}
                        },
                        "workspace": {
                            "applyEdit": true,
                            "workspaceEdit": {"documentChanges": true},
                            "configuration": false
                        }
                    },
                    "workspaceFolders": if root.is_empty() { Value::Null } else { json!([{"uri": uri_of(&root), "name": "workspace"}]) }
                }));
            }
            Err(error) => {
                self.as_mut().server_message(QString::from(
                    format!("Cannot start LSP server '{program}': {error}").as_str(),
                ));
            }
        }
    }

    pub fn stop(&self) {
        let slots = LspSlots {
            stdin: self.rust().stdin.clone(),
            next_id: self.rust().next_id.clone(),
            generation: self.rust().generation.clone(),
            pending: self.rust().pending.clone(),
            versions: self.rust().versions.clone(),
            ready: self.rust().ready.clone(),
            queued: self.rust().queued.clone(),
        };
        if slots.stdin.lock().unwrap().is_some() {
            notify(&slots, "shutdown", Value::Null);
            notify(&slots, "exit", Value::Null);
        }
        *slots.ready.lock().unwrap() = false;
        slots.queued.lock().unwrap().clear();
        if let Some(child) = self.rust().child.lock().unwrap().as_mut() {
            let _ = child.kill();
        }
        *slots.stdin.lock().unwrap() = None;
    }

    pub fn open_file(&self, path: &QString, text: &QString) {
        let path = path.to_string();
        if path.is_empty() || self.rust().stdin.lock().unwrap().is_none() {
            return;
        }
        self.rust().versions.lock().unwrap().insert(path.clone(), 1);
        let slots = self.slots();
        notify(&slots, "textDocument/didOpen", json!({
            "textDocument": {
                "uri": uri_of(&path),
                "languageId": language_id(&path),
                "version": 1,
                "text": text.to_string()
            }
        }));
    }

    pub fn change_file(&self, path: &QString, text: &QString) {
        let path = path.to_string();
        let mut versions = self.rust().versions.lock().unwrap();
        let Some(version) = versions.get_mut(&path) else { return };
        *version += 1;
        let version = *version;
        drop(versions);
        let slots = self.slots();
        notify(&slots, "textDocument/didChange", json!({
            "textDocument": {"uri": uri_of(&path), "version": version},
            "contentChanges": [{"text": text.to_string()}]
        }));
    }

    pub fn close_file(&self, path: &QString) {
        let path = path.to_string();
        if self.rust().versions.lock().unwrap().remove(&path).is_none() {
            return;
        }
        let slots = self.slots();
        notify(&slots, "textDocument/didClose", json!({
            "textDocument": {"uri": uri_of(&path)}
        }));
    }

    pub fn goto_definition(&self, path: &QString, line: i32, character: i32) {
        self.document_request("definition", "textDocument/definition", path, line, character, json!({}));
    }

    pub fn find_references(&self, path: &QString, line: i32, character: i32) {
        self.document_request("references", "textDocument/references", path, line, character, json!({"includeDeclaration": true}));
    }

    pub fn hover(&self, path: &QString, line: i32, character: i32) {
        self.document_request("hover", "textDocument/hover", path, line, character, json!({}));
    }

    pub fn completion(&self, path: &QString, line: i32, character: i32) {
        self.document_request("completion", "textDocument/completion", path, line, character, json!({}));
    }

    pub fn rename(&self, path: &QString, line: i32, character: i32, new_name: &QString) {
        let extra = json!({"newName": new_name.to_string()});
        self.document_request("rename", "textDocument/rename", path, line, character, extra);
    }
}


impl qobject::LspClient {
    fn slots(&self) -> LspSlots {
        LspSlots {
            stdin: self.rust().stdin.clone(),
            next_id: self.rust().next_id.clone(),
            generation: self.rust().generation.clone(),
            pending: self.rust().pending.clone(),
            versions: self.rust().versions.clone(),
            ready: self.rust().ready.clone(),
            queued: self.rust().queued.clone(),
        }
    }

    fn document_request(
        &self,
        kind: &str,
        method: &str,
        path: &QString,
        line: i32,
        character: i32,
        extra: Value,
    ) {
        let path = path.to_string();
        if path.is_empty() || self.rust().stdin.lock().unwrap().is_none() {
            return;
        }
        // shortcut: requests are fire-and-forget; routing uses the pending map.
        let mut params = json!({
            "textDocument": {"uri": uri_of(&path)},
            "position": {"line": line, "character": character}
        });
        if let (Some(base), Some(extra)) = (params.as_object_mut(), extra.as_object()) {
            for (key, value) in extra {
                base.insert(key.clone(), value.clone());
            }
        }
        let id = {
            let mut guard = self.rust().next_id.lock().unwrap();
            *guard += 1;
            *guard
        };
        self.rust().pending.lock().unwrap().insert(id, kind.to_string());
        let message = json!({"jsonrpc": "2.0", "id": id, "method": method, "params": params});
        if !*self.rust().ready.lock().unwrap() {
            self.rust().queued.lock().unwrap().push(message);
            return;
        }
        send(&self.rust().stdin, &message);
    }
}
