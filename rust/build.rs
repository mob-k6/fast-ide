use cxx_qt_build::CxxQtBuilder;

fn main() {
    CxxQtBuilder::new()
        .qt_module("Gui")
        .files([
            "src/env.rs",
            "src/lsp.rs",
            "src/plugins.rs",
            "src/runner.rs",
            "src/settings.rs",
            "src/tools.rs",
            "src/workspace.rs",
        ])
        .build();
}
