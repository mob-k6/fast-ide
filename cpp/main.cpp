#include <QApplication>
#include <QTimer>

#include "Icons.h"
#include "MainWindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Fast IDE"));
    QApplication::setOrganizationName(QStringLiteral("fast-ide"));
    QApplication::setWindowIcon(Icons::app());

    MainWindow window;
    window.show();
    if (argc > 1)
        window.openPath(QString::fromLocal8Bit(argv[1]));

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
