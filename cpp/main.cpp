#include <QApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTimer>

#include "Icons.h"
#include "MainWindow.h"

namespace
{
// One Fast IDE window per user: a second launch forwards its file paths to
// the running instance (which opens and raises them) instead of opening
// another window.
const char *const kServerName = "fast-ide-single-instance-v1";
} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Fast IDE"));
    QApplication::setOrganizationName(QStringLiteral("fast-ide"));
    QApplication::setWindowIcon(Icons::app());

    QStringList paths;
    for (int i = 1; i < argc; ++i)
        paths.append(QString::fromLocal8Bit(argv[i]));

    // Secondary instance? Hand our paths to the running window and exit.
    {
        QLocalSocket probe;
        probe.connectToServer(QString::fromLatin1(kServerName));
        if (probe.waitForConnected(300)) {
            for (const QString &path : paths)
                probe.write((path + QLatin1Char('\n')).toUtf8());
            probe.flush();
            probe.waitForBytesWritten(1000);
            return 0;
        }
    }
    QLocalServer::removeServer(QString::fromLatin1(kServerName)); // stale socket, if any

    MainWindow window;
    QLocalServer server;
    if (server.listen(QString::fromLatin1(kServerName))) {
        QObject::connect(&server, &QLocalServer::newConnection, &window,
                         [&server, &window] {
                             while (server.hasPendingConnections()) {
                                 QLocalSocket *socket = server.nextPendingConnection();
                                 QObject::connect(socket, &QLocalSocket::readyRead, &window,
                                                  [socket, &window] {
                                                      const QString data =
                                                          QString::fromUtf8(socket->readAll());
                                                      for (const QString &line :
                                                           data.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                                                          window.openPath(line.trimmed());
                                                      window.show();
                                                      window.raise();
                                                      window.activateWindow();
                                                  });
                                 QObject::connect(socket, &QLocalSocket::disconnected, socket,
                                                  &QObject::deleteLater);
                             }
                         });
    }

    window.show();
    for (const QString &path : paths)
        window.openPath(path);

    // Audit hook: IDE_SCREENSHOT=/path.png grabs the window and exits.
    const QString shot = qEnvironmentVariable("IDE_SCREENSHOT");
    if (!shot.isEmpty()) {
        QTimer::singleShot(700, &window, [&window, shot] {
            const bool ok = window.grab().save(shot);
            QCoreApplication::exit(ok ? 0 : 1);
        });
    }
    return app.exec();
}
