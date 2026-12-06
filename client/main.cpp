#include "clientwindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ChatClient"));

    ClientWindow window;
    window.show();

    return app.exec();
}
