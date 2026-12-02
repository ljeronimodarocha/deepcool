/**
 * DeepCool Digital - GUI Version
 *
 * A native Linux Qt GUI for controlling the DeepCool MYSTIQUE AIO cooler's LCD
 * display. See PROTOCOL.md for the reverse-engineered USB protocol.
 */

#include <QApplication>
#include <QStyle>

#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("DeepCool MYSTIQUE Controller");
    QApplication::setApplicationVersion("1.0.0");
    QApplication::setOrganizationName("DeepCool");

    // Small inline style so the window looks reasonable out of the box.
    app.setStyle("Fusion");

    MainWindow window;
    window.show();

    return app.exec();
}
