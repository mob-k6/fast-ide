#include <QApplication>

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
    return app.exec();
}
