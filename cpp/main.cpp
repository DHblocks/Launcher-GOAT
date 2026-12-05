#include <QApplication>
#include <QIcon>
#include <QLineEdit>
#include <QTimer>
#include "CreateModpackDialog.h"
#include "LoginWindow.h"
#include "Modpack.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(":/images/app.ico"));

    LoginWindow window;
    window.show();

    if (app.arguments().contains("--screenshot")) {
        QTimer::singleShot(300, [&window, &app]() {
            window.returnToLogin();
            QTimer::singleShot(250, [&window, &app]() {
                window.grab().save("screenshot_login.png");
                app.quit();
            });
        });
    }

    if (app.arguments().contains("--screenshot-home")) {
        QTimer::singleShot(300, [&window, &app]() {
            if (auto *edit = window.findChild<QLineEdit *>()) {
                edit->setText("Dracula");
            }
            window.handleLogin();
            window.switchDashboardTab(0);
            QTimer::singleShot(700, [&window, &app]() {
                window.grab().save("screenshot_home.png");
                app.quit();
            });
        });
    }

    if (app.arguments().contains("--screenshot-modpack-detail")) {
        QTimer::singleShot(300, [&window, &app]() {
            if (auto *edit = window.findChild<QLineEdit *>()) {
                edit->setText("Dracula");
            }
            window.handleLogin();
            const QVector<Modpack> packs = ModpackManager::loadModpacks();
            if (!packs.isEmpty()) {
                window.openModpackDetails(packs.first());
            }
            QTimer::singleShot(700, [&window, &app]() {
                window.grab().save("screenshot_modpack_detail.png");
                app.quit();
            });
        });
    }

    if (app.arguments().contains("--screenshot-dialog")) {
        QTimer::singleShot(250, [&window, &app]() {
            if (auto *edit = window.findChild<QLineEdit *>()) {
                edit->setText("Dracula");
            }
            window.handleLogin();
            auto *dlg = new CreateModpackDialog(&window);
            dlg->show();
            QTimer::singleShot(450, [dlg, &app]() {
                dlg->grab().save("screenshot_dialog.png");
                app.quit();
            });
        });
    }

    return app.exec();
}
