#include "MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QCursor>
#include <QCloseEvent>
#include <QDrag>
#include <QMimeData>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QProcess>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QStyleFactory>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextBrowser>
#include <QTextDocument>
#include <QEasingCurve>
#include <QPropertyAnimation>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QUrl>
#include <QToolBar>
#include <QTreeView>
#include <QVBoxLayout>

#include <QRegularExpression>

#include <algorithm>
#include <cstdio>
#include <optional>

#include "CodeEditor.h"
#include "Dialogs.h"
#include "Icons.h"
#include "Motion.h"
#include "Theme.h"
#include "MainWindowInternal.h"
#include <QTemporaryFile>

using mwdetail::displayPath;
using mwdetail::editorIn;
using mwdetail::isMarkdownPath;
using mwdetail::shortcut;

namespace
{
// Accept the links users actually paste: a github.com blob page URL becomes
// the raw file URL; a bare host/path gets https://. Release-asset URLs pass
// through (the redirect to the download CDN is followed via pluginRequest).
QString normalizeGitHubUrl(const QString &input)
{
    QString url = input.trimmed();
    if (!url.contains(QStringLiteral("://")) && !url.startsWith(QStringLiteral("github.com"), Qt::CaseInsensitive))
        return url;
    if (!url.contains(QStringLiteral("://")))
        url = QStringLiteral("https://") + url;
    const QUrl parsed(url);
    const QString host = parsed.host().toLower();
    if (host == QLatin1String("github.com") || host == QLatin1String("www.github.com")) {
        const QStringList parts = parsed.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (parts.size() >= 5 && parts.at(2) == QLatin1String("blob")) {
            QString raw = QStringLiteral("https://raw.githubusercontent.com/")
                + parts.at(0) + QLatin1Char('/') + parts.at(1) + QLatin1Char('/')
                + parts.mid(3).join(QLatin1Char('/'));
            if (parsed.hasFragment())
                raw += QLatin1Char('#') + parsed.fragment();
            return raw;
        }
    }
    return url;
}

QNetworkRequest pluginRequest(const QUrl &url)
{
    QNetworkRequest request(url);
    // GitHub release assets 302-redirect to a signed CDN URL.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Fast-IDE"));
    return request;
}

bool isPluginAssetName(const QString &name)
{
    const QString lower = name.toLower();
    return lower.endsWith(QStringLiteral(".json")) || lower.endsWith(QStringLiteral(".so"))
        || lower.endsWith(QStringLiteral(".dll")) || lower.endsWith(QStringLiteral(".dylib"));
}
} // namespace

void MainWindow::showMarketplace()
{
    QStringList installed;
    const QStringList dirs = m_pluginDirectories.isEmpty()
        ? QStringList{ m_plugins.user_plugin_dir() }
        : m_pluginDirectories;
    for (const QString &dir : dirs) {
        const QStringList files = QDir(dir).entryList({ QStringLiteral("*.so"), QStringLiteral("*.dll"),
                                                        QStringLiteral("*.dylib"), QStringLiteral("*.json") },
                                                      QDir::Files);
        for (const QString &file : files)
            installed.append(file);
    }
    // Themes installed through the marketplace live in the user themes folder.
    const QStringList themeDirs = m_themeDirectories.isEmpty()
        ? QStringList{ m_plugins.user_theme_dir() }
        : m_themeDirectories;
    for (const QString &dir : themeDirs) {
        const QStringList files = QDir(dir).entryList({ QStringLiteral("*.json") }, QDir::Files);
        for (const QString &file : files)
            installed.append(file);
    }

    MarketplaceDialog dialog(installed, m_marketplaceIndex, this);
    m_marketplace = &dialog;
    connect(&dialog, &MarketplaceDialog::installRequested, this,
            [this](const QString &name, const QString &kind, const QString &url,
                   const QString &fileName, const QString &payload, const QString &sha256) {
                installMarketplaceEntry(name, kind, url, fileName, payload, sha256);
            });

    if (!m_marketplaceIndex.isEmpty()) {
        const QString indexUrl = normalizeGitHubUrl(m_marketplaceIndex);
        QNetworkReply *reply = m_net->get(pluginRequest(QUrl(indexUrl)));
        connect(reply, &QNetworkReply::finished, this, [this, reply, &dialog, indexUrl] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                appendOutput(QStringLiteral("Marketplace index failed: %1\n").arg(reply->errorString()),
                             true);
                return;
            }
            const QByteArray data = reply->readAll();
            const QJsonDocument document = QJsonDocument::fromJson(data);
            if (!document.isArray()) {
                // A direct plugin link pasted into the Index URL field: a
                // single palette/language/theme manifest becomes a one-item
                // catalog entry the user can Install; a native library URL
                // installs directly (with the usual confirmation).
                const QJsonObject object = document.object();
                const QString urlFileName = QFileInfo(QUrl(indexUrl).path()).fileName();
                const bool singlePalette = object.contains(QStringLiteral("palette"));
                const bool singleLanguage = object.contains(QStringLiteral("extensions"));
                const bool singleTheme = object.contains(QStringLiteral("ui"))
                    || object.contains(QStringLiteral("editor"));
                if (singlePalette || singleLanguage || singleTheme) {
                    QJsonObject entry;
                    QString displayName = object.value(QStringLiteral("name")).toString();
                    if (displayName.isEmpty())
                        displayName = object.value(QStringLiteral("id")).toString();
                    if (displayName.isEmpty())
                        displayName = QStringLiteral("Plugin");
                    entry.insert(QStringLiteral("name"), displayName);
                    entry.insert(QStringLiteral("kind"),
                                 singleTheme && !singlePalette && !singleLanguage
                                     ? QStringLiteral("theme")
                                     : QStringLiteral("json"));
                    QString targetName = urlFileName.isEmpty() ? QStringLiteral("plugin.json") : urlFileName;
                    if (singlePalette && !targetName.endsWith(QStringLiteral(".palette.json")))
                        targetName = QFileInfo(targetName).completeBaseName()
                            + QStringLiteral(".palette.json");
                    entry.insert(QStringLiteral("file"), targetName);
                    entry.insert(QStringLiteral("payload"), QString::fromUtf8(data));
                    entry.insert(QStringLiteral("sha256"),
                                 QString::fromLatin1(
                                     QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()));
                    entry.insert(QStringLiteral("description"),
                                 QStringLiteral("Single plugin linked directly (select Install to add it)."));
                    dialog.addEntries(QJsonArray{ entry });
                    appendOutput(QStringLiteral("Loaded single plugin \"%1\" from link; select Install to add it.\n")
                                     .arg(displayName));
                    return;
                }
                const QString lowerUrl = indexUrl.toLower();
                if (lowerUrl.endsWith(QStringLiteral(".so")) || lowerUrl.endsWith(QStringLiteral(".dll"))
                    || lowerUrl.endsWith(QStringLiteral(".dylib"))) {
                    QTemporaryFile temp(QDir::tempPath() + QStringLiteral("/fastide-plugin-XXXXXX-")
                                        + urlFileName);
                    if (temp.open() && temp.write(data) == data.size()) {
                        temp.flush();
                        temp.close();
                        loadPluginFile(temp.fileName());
                    }
                    return;
                }
                appendOutput(QStringLiteral("Marketplace index is not a JSON array (for a catalog use the "
                                            "raw index.json link; for one plugin paste its raw file link): %1\n")
                                 .arg(QString::fromUtf8(data.left(80)).simplified()),
                             true);
                return;
            }
            const QJsonArray entries = document.array();
            if (!entries.isEmpty())
                dialog.addEntries(entries);
        });
    }

    dialog.exec();
    m_marketplace = nullptr;
    m_marketplaceIndex = dialog.indexUrl();
    saveSettings();
}

void MainWindow::installMarketplaceEntry(const QString &name, const QString &kind, const QString &url,
                                         const QString &fileName, const QString &payload,
                                         const QString &sha256)
{
    // Remote index entries are untrusted: never let a file name escape the
    // target folder, and never install native code without explicit consent.
    const QString safeName = QFileInfo(fileName).fileName();
    if (safeName.isEmpty() || safeName == QLatin1String(".") || safeName == QLatin1String("..")) {
        showStatus(QStringLiteral("Plugin \"%1\" has an invalid file name").arg(name), 4000);
        return;
    }
    const bool isTheme = kind == QLatin1String("theme");
    const QString dir = isTheme ? m_plugins.user_theme_dir() : m_plugins.user_plugin_dir();
    QDir().mkpath(dir);
    const QString target = dir + QLatin1Char('/') + safeName;

    const bool nativeFile = safeName.endsWith(QStringLiteral(".so"), Qt::CaseInsensitive)
        || safeName.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive)
        || safeName.endsWith(QStringLiteral(".dylib"), Qt::CaseInsensitive);
    if (nativeFile
        && QMessageBox::warning(
               this, QStringLiteral("Install native plugin?"),
               QStringLiteral("\"%1\" is a native shared library. It will run inside Fast IDE "
                              "with your user permissions and cannot be sandboxed.\n\nInstall it anyway?")
                   .arg(name),
               QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)
            != QMessageBox::Yes) {
        showStatus(QStringLiteral("Plugin install cancelled: %1").arg(name), 4000);
        return;
    }

    auto validPayload = [this, name, safeName](const QByteArray &data) {
        const auto bytes = [&data](int i) { return static_cast<unsigned char>(data.at(i)); };
        bool nativeOk = true;
        if (safeName.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive)) {
            nativeOk = data.size() >= 2 && bytes(0) == 0x4d && bytes(1) == 0x5a; // MZ
        } else if (safeName.endsWith(QStringLiteral(".dylib"), Qt::CaseInsensitive)) {
            nativeOk = data.size() >= 4
                && ((bytes(0) == 0xfe && bytes(1) == 0xed && bytes(2) == 0xfa)
                    || (bytes(0) == 0xcf && bytes(1) == 0xfa && bytes(2) == 0xed)
                    || (bytes(0) == 0xca && bytes(1) == 0xfe && bytes(2) == 0xba)
                    || (bytes(0) == 0xbe && bytes(1) == 0xba && bytes(2) == 0xfe));
        } else if (safeName.endsWith(QStringLiteral(".so"), Qt::CaseInsensitive)) {
            nativeOk = data.size() >= 4 && bytes(0) == 0x7f && bytes(1) == 'E' && bytes(2) == 'L'
                && bytes(3) == 'F';
        }
        if (!nativeOk) {
            appendOutput(QStringLiteral("Refusing invalid native library for \"%1\"; nothing written.\n").arg(name),
                         true);
            return false;
        }
        if (!safeName.endsWith(QStringLiteral(".so"), Qt::CaseInsensitive)
            && !safeName.endsWith(QStringLiteral(".dll"), Qt::CaseInsensitive)
            && !safeName.endsWith(QStringLiteral(".dylib"), Qt::CaseInsensitive)
            && !QJsonDocument::fromJson(data).isObject()) {
            appendOutput(QStringLiteral("Refusing invalid JSON for \"%1\"; nothing written.\n").arg(name),
                         true);
            return false;
        }
        return true;
    };

    auto verify = [this, name, sha256, nativeFile](const QByteArray &data) {
        if (sha256.isEmpty()) {
            if (nativeFile) {
                appendOutput(QStringLiteral("Refusing native plugin \"%1\" without a SHA-256 checksum.\n").arg(name),
                             true);
                return false;
            }
            return true;
        }
        const QString actual =
            QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
        if (actual.compare(sha256, Qt::CaseInsensitive) != 0) {
            appendOutput(QStringLiteral("SHA-256 mismatch for \"%1\" (expected %2, got %3); refusing to install.\n")
                             .arg(name, sha256.left(12), actual.left(12)),
                         true);
            return false;
        }
        return true;
    };

    auto done = [this, name, target, safeName, isTheme](bool ok) {
        if (m_marketplace)
            m_marketplace->setInstallProgress(-1);
        if (ok) {
            appendOutput(QStringLiteral("Installed plugin \"%1\" -> %2\n").arg(name, displayPath(target)));
            refreshLanguages();
            if (isTheme) {
                refreshThemes();
                applyTheme();
            }
            showStatus(QStringLiteral("Plugin installed: %1").arg(name), 4000);
            if (m_marketplace)
                m_marketplace->setInstalled(safeName);
        } else {
            showStatus(QStringLiteral("Plugin install failed: %1").arg(name), 4000);
        }
    };

    if (!payload.isEmpty()) {
        const QByteArray data = payload.toUtf8();
        if (!verify(data) || !validPayload(data)) {
            done(false);
            return;
        }
        QFile file(target);
        done(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
        return;
    }
    if (url.isEmpty()) {
        showStatus(QStringLiteral("Plugin \"%1\" has no download URL").arg(name), 4000);
        return;
    }
    if (!url.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)) {
        appendOutput(QStringLiteral("Refusing non-HTTPS download for \"%1\": %2\n").arg(name, url), true);
        done(false);
        return;
    }
    appendOutput(QStringLiteral("Downloading plugin \"%1\" ...\n").arg(name));
    m_bottom->setCurrentWidget(m_outputPage);
    QNetworkReply *reply = m_net->get(pluginRequest(QUrl(url)));
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this, reply](qint64 received, qint64 total) {
                if (received > 50 * 1024 * 1024) {
                    reply->abort();
                    return;
                }
                if (m_marketplace && total > 0)
                    m_marketplace->setInstallProgress(
                        static_cast<int>(received * 100 / total));
            });
    connect(reply, &QNetworkReply::finished, this, [this, reply, target, done, verify, validPayload] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            appendOutput(QStringLiteral("Download failed: %1\n").arg(reply->errorString()), true);
            done(false);
            return;
        }
        const QByteArray data = reply->readAll();
        if (data.size() > 50 * 1024 * 1024) {
            appendOutput(QStringLiteral("Download too large for \"%1\"; refusing.\n").arg(target), true);
            done(false);
            return;
        }
        if (!verify(data) || !validPayload(data)) {
            done(false);
            return;
        }
        QFile file(target);
        done(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
    });
}

void MainWindow::loadPluginFile(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile()) {
        showStatus(QStringLiteral("Plugin file not found: %1").arg(displayPath(path)), 4000);
        return;
    }
    const QString fileName = info.fileName();
    const QString suffix = info.suffix().toLower();
    const bool native = suffix == QLatin1String("so") || suffix == QLatin1String("dll")
        || suffix == QLatin1String("dylib");

    if (native) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            showStatus(QStringLiteral("Cannot read plugin file: %1").arg(displayPath(path)), 4000);
            return;
        }
        const QByteArray magic = file.read(4);
        file.close();
        const auto byteAt = [&magic](int i) {
            return i < magic.size() ? static_cast<unsigned char>(magic.at(i)) : 0;
        };
        bool ok = false;
        if (suffix == QLatin1String("dll"))
            ok = magic.size() >= 2 && byteAt(0) == 0x4d && byteAt(1) == 0x5a; // MZ
        else if (suffix == QLatin1String("dylib"))
            ok = magic.size() >= 4
                && ((byteAt(0) == 0xfe && byteAt(1) == 0xed && byteAt(2) == 0xfa)
                    || (byteAt(0) == 0xcf && byteAt(1) == 0xfa && byteAt(2) == 0xed)
                    || (byteAt(0) == 0xca && byteAt(1) == 0xfe && byteAt(2) == 0xba)
                    || (byteAt(0) == 0xbe && byteAt(1) == 0xba && byteAt(2) == 0xfe));
        else
            ok = magic.size() >= 4 && byteAt(0) == 0x7f && byteAt(1) == 'E' && byteAt(2) == 'L'
                && byteAt(3) == 'F';
        if (!ok) {
            appendOutput(QStringLiteral("Refusing invalid native library \"%1\"; nothing loaded.\n")
                             .arg(displayPath(path)),
                         true);
            showStatus(QStringLiteral("Not a valid %1 plugin library").arg(suffix), 4000);
            return;
        }
        if (QMessageBox::warning(
                this, QStringLiteral("Load native plugin?"),
                QStringLiteral("\"%1\" is a native shared library. It will run inside Fast IDE "
                               "with your user permissions and cannot be sandboxed.\n\nLoad it anyway?")
                    .arg(fileName),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)
            != QMessageBox::Yes) {
            showStatus(QStringLiteral("Plugin load cancelled: %1").arg(fileName), 3000);
            return;
        }
        const QString dir = m_plugins.user_plugin_dir();
        QDir().mkpath(dir);
        const QString target = dir + QLatin1Char('/') + fileName;
        if (QFile::exists(target))
            QFile::remove(target);
        if (!QFile::copy(path, target)) {
            appendOutput(QStringLiteral("Failed to load plugin \"%1\".\n").arg(displayPath(path)), true);
            showStatus(QStringLiteral("Failed to load plugin: %1").arg(fileName), 4000);
            return;
        }
        appendOutput(QStringLiteral("Loaded plugin \"%1\" -> %2\n").arg(fileName, displayPath(target)));
        refreshLanguages();
        showStatus(QStringLiteral("Plugin loaded: %1 (restart to fully unload a replaced one)").arg(fileName),
                   5000);
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        showStatus(QStringLiteral("Cannot read plugin file: %1").arg(displayPath(path)), 4000);
        return;
    }
    const QByteArray bytes = file.readAll();
    const QJsonDocument document = QJsonDocument::fromJson(bytes);
    if (!document.isObject()) {
        appendOutput(QStringLiteral("Refusing invalid JSON plugin \"%1\"; nothing loaded.\n")
                         .arg(displayPath(path)),
                     true);
        showStatus(QStringLiteral("Not a valid JSON plugin file"), 4000);
        return;
    }
    const QJsonObject object = document.object();
    const QString sha = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    QString kind;
    QString targetName = fileName;
    if (object.contains(QStringLiteral("palette")) || fileName.endsWith(QStringLiteral(".palette.json"))) {
        kind = QStringLiteral("json");
        if (!fileName.endsWith(QStringLiteral(".palette.json")))
            targetName = info.completeBaseName() + QStringLiteral(".palette.json");
    } else if (object.contains(QStringLiteral("extensions"))) {
        kind = QStringLiteral("json");
    } else if (object.contains(QStringLiteral("ui")) || object.contains(QStringLiteral("editor"))) {
        kind = QStringLiteral("theme");
    } else {
        appendOutput(QStringLiteral("Unrecognised plugin file \"%1\" (needs \"extensions\", "
                                    "\"palette\", or theme colours); nothing loaded.\n")
                         .arg(displayPath(path)),
                     true);
        showStatus(QStringLiteral("Unrecognised plugin file: %1").arg(fileName), 4000);
        return;
    }
    // Reuse the marketplace installer: SHA-256 verified, written into the
    // user plugins/themes folder, languages/themes/palette refreshed.
    installMarketplaceEntry(info.baseName(), kind, QString(), targetName,
                            QString::fromUtf8(bytes), sha);
}

void MainWindow::downloadPluginUrl(const QUrl &url, const QString &fileNameHint)
{
    if (url.scheme() != QLatin1String("https")) {
        appendOutput(QStringLiteral("Refusing non-HTTPS plugin link: %1\n").arg(url.toString()), true);
        showStatus(QStringLiteral("Plugin links must use https://"), 4000);
        return;
    }
    appendOutput(QStringLiteral("Downloading plugin from %1 ...\n").arg(url.toString()));
    QNetworkReply *reply = m_net->get(pluginRequest(url));
    connect(reply, &QNetworkReply::downloadProgress, this,
            [reply](qint64 received, qint64) {
                if (received > 50 * 1024 * 1024)
                    reply->abort();
            });
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, fileNameHint] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            appendOutput(QStringLiteral("Plugin download failed: %1\n").arg(reply->errorString()), true);
            showStatus(QStringLiteral("Plugin download failed"), 4000);
            return;
        }
        const QByteArray data = reply->readAll();
        if (data.size() > 50 * 1024 * 1024) {
            appendOutput(QStringLiteral("Plugin download too large; refusing.\n"), true);
            return;
        }
        const QString head = QString::fromUtf8(data.left(64)).trimmed().toLower();
        if (head.startsWith(QStringLiteral("<!doctype")) || head.startsWith(QStringLiteral("<html"))) {
            appendOutput(QStringLiteral("That link is a web page, not a plugin file. Copy the raw "
                                        "file link or a release asset (download) link instead.\n"),
                         true);
            showStatus(QStringLiteral("That GitHub link points to a web page, not a file"), 5000);
            return;
        }
        QString fileName = fileNameHint.isEmpty() ? QFileInfo(url.path()).fileName() : fileNameHint;
        if (fileName.isEmpty())
            fileName = QStringLiteral("downloaded-plugin.json");
        QTemporaryFile temp(QDir::tempPath() + QStringLiteral("/fastide-plugin-XXXXXX-") + fileName);
        if (!temp.open() || temp.write(data) != data.size()) {
            appendOutput(QStringLiteral("Failed to stage downloaded plugin.\n"), true);
            return;
        }
        temp.flush();
        temp.close();
        loadPluginFile(temp.fileName());
    });
}

void MainWindow::loadPluginFromUrl(const QString &rawUrl)
{
    const QString url = normalizeGitHubUrl(rawUrl);
    if (url.isEmpty())
        return;
    const QUrl parsed(url);
    const QStringList parts = parsed.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
    const bool github = parsed.host().toLower() == QLatin1String("github.com")
        || parsed.host().toLower() == QLatin1String("www.github.com");

    if (github && parts.size() == 2) {
        // Repository page: offer the latest release's plugin assets.
        const QUrl api(QStringLiteral("https://api.github.com/repos/%1/%2/releases/latest")
                           .arg(parts.at(0), parts.at(1)));
        appendOutput(QStringLiteral("Looking up latest release of %1/%2 ...\n")
                         .arg(parts.at(0), parts.at(1)));
        QNetworkReply *reply = m_net->get(pluginRequest(api));
        connect(reply, &QNetworkReply::finished, this, [this, reply] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                appendOutput(QStringLiteral("GitHub API lookup failed: %1\nHint: open the "
                                            "repository's Releases page and copy a download link.\n")
                                 .arg(reply->errorString()),
                             true);
                showStatus(QStringLiteral("Could not look up repository releases"), 5000);
                return;
            }
            const QJsonArray assets = QJsonDocument::fromJson(reply->readAll())
                                          .object()
                                          .value(QStringLiteral("assets"))
                                          .toArray();
            QStringList names;
            QHash<QString, QString> urlByName;
            for (const QJsonValue &value : assets) {
                const QJsonObject asset = value.toObject();
                const QString name = asset.value(QStringLiteral("name")).toString();
                const QString downloadUrl =
                    asset.value(QStringLiteral("browser_download_url")).toString();
                if (isPluginAssetName(name) && !downloadUrl.isEmpty()) {
                    names.append(name);
                    urlByName.insert(name, downloadUrl);
                }
            }
            if (names.isEmpty()) {
                appendOutput(QStringLiteral("No plugin assets (.json/.so/.dll/.dylib) in the latest release.\n"),
                             true);
                showStatus(QStringLiteral("No plugin files in the latest release"), 5000);
                return;
            }
            QString chosen = names.first();
            if (names.size() > 1) {
                bool ok = false;
                chosen = QInputDialog::getItem(this, QStringLiteral("Select plugin asset"),
                                               QStringLiteral("Latest release assets:"), names, 0, false, &ok);
                if (!ok || chosen.isEmpty())
                    return;
            }
            downloadPluginUrl(QUrl(urlByName.value(chosen)), chosen);
        });
        return;
    }

    downloadPluginUrl(parsed, QFileInfo(parsed.path()).fileName());
}

void MainWindow::loadProjectConfig()
{
    m_projectLanguages.clear();
    m_projectLanguage.clear();
    m_projectRunArguments.clear();
    if (m_projectRoot.isEmpty())
        return;

    const QJsonObject object =
        QJsonDocument::fromJson(m_settings.project_load(m_projectRoot).toUtf8()).object();
    m_projectLanguage = object.value(QStringLiteral("language")).toString();
    m_projectRunArguments = object.value(QStringLiteral("runArguments")).toString();
    const QJsonObject languages = object.value(QStringLiteral("languages")).toObject();
    for (auto it = languages.constBegin(); it != languages.constEnd(); ++it) {
        const QJsonObject entry = it.value().toObject();
        m_projectLanguages.insert(it.key(),
                                  { entry.value(QStringLiteral("buildCommand")).toString(),
                                    entry.value(QStringLiteral("runCommand")).toString(),
                                    entry.value(QStringLiteral("lspServer")).toString() });
    }
}

void MainWindow::saveProjectConfig()
{
    if (m_projectRoot.isEmpty())
        return;

    QJsonObject object;
    object.insert(QStringLiteral("language"), m_projectLanguage);
    object.insert(QStringLiteral("runArguments"), m_projectRunArguments);
    QJsonObject languages;
    for (auto it = m_projectLanguages.constBegin(); it != m_projectLanguages.constEnd(); ++it) {
        QJsonObject entry;
        entry.insert(QStringLiteral("buildCommand"), it.value().value(0));
        entry.insert(QStringLiteral("runCommand"), it.value().value(1));
        entry.insert(QStringLiteral("lspServer"), it.value().value(2));
        languages.insert(it.key(), entry);
    }
    object.insert(QStringLiteral("languages"), languages);
    m_settings.project_save(m_projectRoot, QJsonDocument(object).toJson(QJsonDocument::Compact));
}

void MainWindow::showProjectSettings()
{
    if (m_projectRoot.isEmpty()) {
        showStatus(QStringLiteral("Open a project folder first"), 4000);
        return;
    }

    ProjectDialog dialog(m_projectRoot, m_languages, m_settings.project_path(m_projectRoot),
                         m_projectLanguage, m_projectRunArguments, m_projectLanguages, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    m_projectLanguage = dialog.language();
    m_projectRunArguments = dialog.runArguments();
    m_projectLanguages = dialog.languageOverrides();
    saveProjectConfig();
    showStatus(QStringLiteral("Project settings saved"), 3000);
}

void MainWindow::closeProject()
{
    m_projectRoot.clear();
    m_projectLanguages.clear();
    m_projectLanguage.clear();
    m_projectRunArguments.clear();
    const QString home = QDir::homePath();
    m_fsModel->setRootPath(home);
    m_tree->setRootIndex(m_fsModel->index(home));
    if (m_explorerTitle)
        m_explorerTitle->setText(QStringLiteral("NO PROJECT"));
    refreshLanguages();
    refreshThemes();
    applyTheme();
    updateInterpreterLabel();
    updateWindowTitle();
    saveSettings();
    showStatus(QStringLiteral("Project closed"), 3000);
}

void MainWindow::showPlugins()
{
    PluginsDialog dialog(pluginReport(), this);
    connect(&dialog, &PluginsDialog::reloadRequested, this, [this, &dialog] {
        refreshLanguages();
        refreshThemes();
        applyTheme();
        dialog.setReport(pluginReport());
    });
    connect(&dialog, &PluginsDialog::loadPluginUrlRequested, this, [this](const QString &url) {
        loadPluginFromUrl(url);
    });
    connect(&dialog, &PluginsDialog::loadPluginFileRequested, this, [this, &dialog](const QString &path) {
        loadPluginFile(path);
        dialog.setReport(pluginReport());
    });
    dialog.exec();
}

QString MainWindow::pluginReport() const
{
    return Languages::report(m_languages, m_pluginDirectories, m_pluginErrors)
        + QLatin1Char('\n')
        + Themes::report(m_themes, m_themeDirectories, m_themeErrors);
}

