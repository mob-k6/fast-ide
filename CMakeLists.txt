cmake_minimum_required(VERSION 3.24)
project(python_ide LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)

# CXX-Qt ships its CMake glue separately; fetch it when not installed.
find_package(CxxQt QUIET)
if(NOT CxxQt_FOUND)
  include(FetchContent)
  FetchContent_Declare(
    CxxQt
    GIT_REPOSITORY https://github.com/kdab/cxx-qt-cmake.git
    GIT_TAG main
  )
  FetchContent_MakeAvailable(CxxQt)
endif()

# Builds the Rust staticlib and exposes it as the CMake target `ide_qt`.
cxx_qt_import_crate(
  MANIFEST_PATH rust/Cargo.toml
  CRATES ide_qt
  QT_MODULES Qt::Core Qt::Gui Qt::Widgets
)

add_executable(fast-ide
  assets/fast-ide.qrc
  cpp/main.cpp
  cpp/MainWindow.cpp
  cpp/MainWindowActions.cpp
  cpp/MainWindowDesigner.cpp
  cpp/MainWindowEditors.cpp
  cpp/MainWindowInternal.h
  cpp/MainWindowLsp.cpp
  cpp/MainWindowPanels.cpp
  cpp/MainWindowPlugins.cpp
  cpp/MainWindowRun.cpp
  cpp/MainWindowTheme.cpp
  cpp/MainWindow.h
  cpp/Motion.h
  cpp/CodeEditor.cpp
  cpp/CodeEditor.h
  cpp/CodeHighlighter.cpp
  cpp/CodeHighlighter.h
  cpp/Languages.cpp
  cpp/Languages.h
  cpp/Themes.cpp
  cpp/Themes.h
  cpp/Dialogs.cpp
  cpp/Dialogs.h
  cpp/Icons.cpp
  cpp/Icons.h
  cpp/Theme.cpp
  cpp/Theme.h
)
target_link_libraries(fast-ide PRIVATE ide_qt Qt::Widgets Qt::Network)

install(TARGETS fast-ide RUNTIME DESTINATION bin)
install(FILES assets/fast-ide.svg DESTINATION share/icons/hicolor/scalable/apps)
install(FILES assets/fast-ide.desktop DESTINATION share/applications)

# Example shared-library plugin (.so/.dll/.dylib); the single fast-ide binary
# dlopens it. Built through the portable plugin SDK helper.
include(${CMAKE_SOURCE_DIR}/cmake/FastIdePlugin.cmake)
fastide_add_plugin(fastide-plugin-rust SOURCES plugins/rust_language.c)

enable_testing()
add_executable(fast-ide-bridge-test
  cpp/bridge_test.cpp
  cpp/CodeEditor.cpp
  cpp/CodeEditor.h
  cpp/CodeHighlighter.cpp
  cpp/CodeHighlighter.h
  cpp/Languages.cpp
  cpp/Languages.h
  cpp/Theme.cpp
  cpp/Theme.h
  cpp/Themes.cpp
  cpp/Themes.h
)
target_link_libraries(fast-ide-bridge-test PRIVATE ide_qt Qt::Widgets)
add_test(NAME bridge COMMAND fast-ide-bridge-test)
set_tests_properties(bridge PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;FASTIDE_PLUGIN=$<TARGET_FILE:fastide-plugin-rust>")
