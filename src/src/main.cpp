#include "gui/main_window.h"
#include "gui/theme.h"

#include <QApplication>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setStyleSheet(b3::gui::kDarkThemeQss);

    b3::gui::MainWindow window(argv[0]);
    window.show();

    return app.exec();
}
