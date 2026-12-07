#include "LoginWindow.h"
#include "CreateModpackDialog.h"
#include "LauncherUpdater.h"
#include "MinecraftLauncher.h"
#include "ModpackCard.h"
#include "ModrinthModsPage.h"
#include "GoatThemedDialog.h"
#include "Skin.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QSettings>
#include <QSlider>
#include <QStackedWidget>
#include <QStyle>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#endif

namespace {
QString getUsuariosJsonPath() {
    if (QFile::exists(QStringLiteral("usuarios.json")))
        return QStringLiteral("usuarios.json");
    const QString appPath = QCoreApplication::applicationDirPath() + QStringLiteral("/usuarios.json");
    if (QFile::exists(appPath))
        return appPath;
    return QStringLiteral("usuarios.json");
}

QStringList getDataStorePaths(const QString &fileName) {
    const QString currentPath = QDir::current().absoluteFilePath(fileName);
    const QString applicationPath = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(fileName);
    if (currentPath.compare(applicationPath, Qt::CaseInsensitive) == 0)
        return {currentPath};
    return {currentPath, applicationPath};
}

bool writeEmptyJsonArray(const QString &filePath) {
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly))
        return false;

    const QByteArray emptyArray = QJsonDocument(QJsonArray()).toJson(QJsonDocument::Indented);
    if (file.write(emptyArray) != emptyArray.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

void applyDarkTitleBar(QWidget *widget) {
#ifdef Q_OS_WIN
    const HWND handle = reinterpret_cast<HWND>(static_cast<quintptr>(widget->winId()));
    const BOOL darkMode = TRUE;
    if (FAILED(DwmSetWindowAttribute(handle, 20, &darkMode, sizeof(darkMode))))
        DwmSetWindowAttribute(handle, 19, &darkMode, sizeof(darkMode));
#else
    Q_UNUSED(widget);
#endif
}

void addNeonGlow(QWidget *widget, const QColor &color, int blur = 20) {
    auto *glow = new QGraphicsDropShadowEffect(widget);
    glow->setBlurRadius(blur);
    glow->setColor(color);
    glow->setOffset(0, 0);
    widget->setGraphicsEffect(glow);
}
} // namespace

LoginWindow::LoginWindow(QWidget *parent) : QWidget(parent) {
    setWindowTitle(QStringLiteral("Goat Launcher"));
    setWindowIcon(QIcon(":/images/logo.png"));
    setMinimumSize(980, 650);
    resize(1120, 710);
    applyDarkTitleBar(this);

    logoPixmap.load(":/images/logo.png");

    QSettings settings(QStringLiteral("Goat"), QStringLiteral("Launcher"));
    selectedMemoryGb = qBound(2, settings.value(QStringLiteral("minecraft/memoryGb"), 4).toInt(), 16);
    rememberUsername = settings.value(QStringLiteral("launcher/rememberUser"), true).toBool();
    openFullScreen = settings.value(QStringLiteral("launcher/fullScreen"), false).toBool();

    networkManager = new QNetworkAccessManager(this);
    connect(networkManager, &QNetworkAccessManager::finished, this, &LoginWindow::onAvatarDownloaded);
    modrinthImageManager = new QNetworkAccessManager(this);

    setupUi();
    applyTheme();

    minecraftWorkerThread = new QThread(this);
    minecraftWorkerThread->setObjectName(QStringLiteral("Minecraft launcher worker"));
    minecraftWorkerThread->start();

    if (openFullScreen) {
        QTimer::singleShot(0, this, [this]() {
            if (openFullScreen)
                showFullScreen();
        });
    }

    updater = new LauncherUpdater(this);
    connect(updater, &LauncherUpdater::statusChanged, this, [this](const QString &message) {
        if (updatesStatusLabel)
            updatesStatusLabel->setText(message);
    });
    connect(updater, &LauncherUpdater::updateAvailable, this, [this](const QString &version) {
        const bool answer = GoatUi::showThemedConfirm(
            this, QStringLiteral("Atualização disponível"),
            QStringLiteral("A versão %1 do Goat Launcher está disponível. Deseja baixar e instalar agora?").arg(version),
            QStringLiteral("Instalar agora"), QStringLiteral("Depois"));
        if (answer)
            updater->installAvailableUpdate();
        else if (updatesStatusLabel)
            updatesStatusLabel->setText(QStringLiteral("Atualização %1 disponível.").arg(version));
    });
    connect(updater, &LauncherUpdater::updateFailed, this, [this](const QString &message) {
        GoatUi::showThemedMessage(this, QStringLiteral("Atualização"), message);
        if (updatesStatusLabel)
            updatesStatusLabel->setText(QStringLiteral("Sem novas atualizações."));
    });
    QTimer::singleShot(900, updater, &LauncherUpdater::checkForUpdates);

    const QString lastUser = loadLastUserFromJson();
    if (rememberUsername && !lastUser.isEmpty()) {
        usernameLineEdit->setText(lastUser);
        handleLogin();
    }
}

LoginWindow::~LoginWindow() {
    if (activeMinecraftLauncher && minecraftWorkerThread && minecraftWorkerThread->isRunning()) {
        MinecraftLauncher *launcher = activeMinecraftLauncher.data();
        QMetaObject::invokeMethod(launcher, [launcher]() {
            launcher->stop();
            delete launcher;
        }, Qt::BlockingQueuedConnection);
        activeMinecraftLauncher = nullptr;
    }

    if (minecraftWorkerThread && minecraftWorkerThread->isRunning()) {
        minecraftWorkerThread->quit();
        minecraftWorkerThread->wait();
    }
}

void LoginWindow::paintEvent(QPaintEvent * /*event*/) {
    QPainter painter(this);
    const int mode = (pages && pages->currentIndex() == 0) ? 0 : 1;
    if (cachedBgPixmap.isNull() || cachedBgSize != size() || cachedBgMode != mode) {
        cachedBgPixmap = renderBackgroundForSize(size(), mode == 0);
        cachedBgSize = size();
        cachedBgMode = mode;
    }
    painter.drawPixmap(0, 0, cachedBgPixmap);
}

QPixmap LoginWindow::renderBackgroundForSize(const QSize &size, bool isLogin) {
    QPixmap bg(size);
    bg.fill(QColor(6, 9, 26));
    QPainter p(&bg);
    p.setRenderHint(QPainter::Antialiasing);

    const int w = size.width();
    const int h = size.height();

    // 1. Gradiente noturno
    QLinearGradient sky(0, 0, 0, h);
    if (isLogin) {
        sky.setColorAt(0.0, QColor(9, 8, 36));
        sky.setColorAt(0.55, QColor(24, 17, 68));
        sky.setColorAt(0.85, QColor(54, 24, 92));
        sky.setColorAt(1.0, QColor(14, 12, 34));
    } else {
        sky.setColorAt(0.0, QColor(5, 8, 28));
        sky.setColorAt(0.55, QColor(10, 14, 42));
        sky.setColorAt(1.0, QColor(7, 10, 28));
    }
    p.fillRect(bg.rect(), sky);

    // 2. Nebulosa roxa decorativa no canto superior direito (pós-login) ou difusa
    QRadialGradient nebula(w * (isLogin ? 0.65 : 0.85), h * (isLogin ? 0.25 : 0.08), w * 0.45);
    nebula.setColorAt(0.0, QColor(124, 58, 237, isLogin ? 55 : 90));
    nebula.setColorAt(0.5, QColor(88, 28, 135, isLogin ? 25 : 40));
    nebula.setColorAt(1.0, QColor(0, 0, 0, 0));
    p.fillRect(bg.rect(), nebula);

    // 3. Estrelas determinísticas
    QRandomGenerator rng(isLogin ? 202611u : 909112u);
    p.setPen(Qt::NoPen);
    const int starCount = isLogin ? 75 : 55;
    for (int i = 0; i < starCount; ++i) {
        const qreal sx = rng.bounded(w);
        const qreal sy = rng.bounded(static_cast<int>(h * 0.68));
        const int alpha = rng.bounded(80, 220);
        const qreal radius = (i % 7 == 0) ? 1.8 : 1.0;
        p.setBrush(QColor(224, 231, 255, alpha));
        p.drawEllipse(QPointF(sx, sy), radius, radius);
        if (i % 15 == 0) {
            p.setPen(QPen(QColor(255, 255, 255, alpha), 1.0));
            p.drawLine(QPointF(sx - 4, sy), QPointF(sx + 4, sy));
            p.drawLine(QPointF(sx, sy - 4), QPointF(sx, sy + 4));
            p.setPen(Qt::NoPen);
        }
    }

    // 4. Lua crescente (somente na tela inicial, igual Tela_de_inicio.png)
    if (isLogin) {
        const QPointF moonCenter(w * 0.635, h * 0.245);
        const qreal moonR = qMin(w, h) * 0.068;

        QRadialGradient moonGlow(moonCenter, moonR * 2.2);
        moonGlow.setColorAt(0.0, QColor(226, 232, 240, 80));
        moonGlow.setColorAt(1.0, QColor(226, 232, 240, 0));
        p.setBrush(moonGlow);
        p.drawEllipse(moonCenter, moonR * 2.2, moonR * 2.2);

        QPainterPath outerCircle;
        outerCircle.addEllipse(moonCenter, moonR, moonR);
        QPainterPath innerCut;
        innerCut.addEllipse(moonCenter + QPointF(moonR * 0.36, -moonR * 0.22), moonR * 0.85, moonR * 0.85);
        p.setBrush(QColor(235, 240, 255));
        p.drawPath(outerCircle.subtracted(innerCut));
    }

    // 5. Nuvens estilizadas roxas
    auto drawCloud = [&p](qreal cx, qreal cy, qreal cw, qreal ch, const QColor &col) {
        p.setBrush(col);
        p.drawRoundedRect(QRectF(cx - cw * 0.5, cy, cw, ch), ch * 0.5, ch * 0.5);
        p.drawEllipse(QPointF(cx - cw * 0.22, cy), ch * 0.65, ch * 0.65);
        p.drawEllipse(QPointF(cx + cw * 0.08, cy - ch * 0.12), ch * 0.8, ch * 0.8);
    };

    if (isLogin) {
        drawCloud(w * 0.31, h * 0.23, w * 0.22, 26, QColor(88, 42, 132, 135));
        drawCloud(w * 0.84, h * 0.28, w * 0.28, 30, QColor(96, 48, 146, 145));
        drawCloud(w * 0.16, h * 0.45, w * 0.26, 32, QColor(78, 34, 124, 110));
    } else {
        drawCloud(w * 0.86, h * 0.14, w * 0.24, 34, QColor(109, 40, 217, 70));
        drawCloud(w * 0.14, h * 0.18, w * 0.22, 28, QColor(76, 29, 149, 50));
    }

    // 6. Silhueta de montanhas e pinheiros no rodapé
    const QColor hillBack(isLogin ? QColor(24, 19, 54, 210) : QColor(10, 14, 40, 180));
    p.setBrush(hillBack);
    QPainterPath ridge;
    ridge.moveTo(0, h);
    ridge.lineTo(0, h * 0.72);
    ridge.lineTo(w * 0.12, h * 0.66);
    ridge.lineTo(w * 0.28, h * 0.75);
    ridge.lineTo(w * 0.48, h * 0.67);
    ridge.lineTo(w * 0.68, h * 0.74);
    ridge.lineTo(w * 0.88, h * 0.64);
    ridge.lineTo(w, h * 0.70);
    ridge.lineTo(w, h);
    ridge.closeSubpath();
    p.drawPath(ridge);

    // Pinheiros pixelados na base
    const QColor treeCol(isLogin ? QColor(8, 10, 24, 235) : QColor(5, 8, 22, 215));
    p.setBrush(treeCol);
    const int treePositions[] = {35, 95, 160, 240, 345, 760, 845, 930, 1015, 1085};
    for (int i = 0; i < 10; ++i) {
        const qreal tx = (treePositions[i] / 1120.0) * w;
        const qreal treeH = ((i % 3) * 26 + 74) * (isLogin ? 1.0 : 0.78);
        const qreal baseY = h - (isLogin ? 36 : 24);
        const qreal halfW = treeH * 0.34;
        for (int tier = 0; tier < 3; ++tier) {
            const qreal topY = baseY - treeH + tier * (treeH * 0.24);
            const qreal botY = topY + treeH * 0.42;
            const qreal tierW = halfW * (0.55 + tier * 0.24);
            QPolygonF tri;
            tri << QPointF(tx, topY) << QPointF(tx - tierW, botY) << QPointF(tx + tierW, botY);
            p.drawPolygon(tri);
        }
    }

    p.fillRect(QRectF(0, h - (isLogin ? 46 : 32), w, isLogin ? 46 : 32), QColor(5, 8, 20, 235));
    return bg;
}

void LoginWindow::applyTheme() {
    setStyleSheet(R"(
        QWidget#root {
            color: #f8fafc;
            font-family: "Segoe UI", "Inter", sans-serif;
        }

        /* Painel Atualizações (Tela Inicial) */
        QWidget#updatesPanel {
            background-color: rgba(12, 18, 38, 0.84);
            border: 1.5px solid #22d3ee;
            border-radius: 12px;
        }
        QLabel#updatesHeader {
            color: #22d3ee;
            font-size: 16px;
            font-weight: 800;
            letter-spacing: 1px;
        }
        QLabel#updateItem {
            color: #e2e8f0;
            font-size: 12px;
            font-weight: 600;
        }
        QLabel#updatesStatus {
            color: #94a3b8;
            font-size: 11px;
        }

        /* Login Central */
        QLabel#loginHeading {
            color: #ffffff;
            font-size: 26px;
            font-weight: 800;
            letter-spacing: 0.5px;
        }
        QLineEdit#loginInput {
            background-color: rgba(6, 10, 26, 0.94);
            color: #ffffff;
            border: 1.5px solid #22d3ee;
            border-radius: 10px;
            padding: 10px 16px;
            font-size: 15px;
            font-weight: 600;
            selection-background-color: #06b6d4;
        }
        QLineEdit#loginInput:focus {
            border: 2px solid #67e8f9;
            background-color: rgba(8, 14, 36, 0.98);
        }
        QPushButton#enterBtn {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #0b1c3c, stop:0.5 #0e4f6e, stop:1 #0b2447);
            color: #ffffff;
            border: 1.5px solid #22d3ee;
            border-radius: 10px;
            font-size: 18px;
            font-weight: 800;
            letter-spacing: 2px;
        }
        QPushButton#enterBtn:hover {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #0e7490, stop:1 #06b6d4);
            border-color: #67e8f9;
        }
        QPushButton#enterBtn:pressed {
            background: #083344;
        }
        QPushButton#enterBtn:disabled {
            background-color: rgba(15, 23, 42, 0.6);
            color: rgba(148, 163, 184, 0.55);
            border-color: rgba(34, 211, 238, 0.25);
        }
        QPushButton#stopBtn {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #7f1d1d, stop:1 #991b1b);
            color: #ffffff;
            border: 1.5px solid #f87171;
            border-radius: 10px;
            font-size: 16px;
            font-weight: 800;
        }
        QPushButton#stopBtn:hover {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #dc2626, stop:1 #ef4444);
            border-color: #fca5a5;
        }
        QPushButton#cancelPlayBtn {
            background-color: rgba(8, 28, 22, 0.9);
            color: #ffffff;
            border: 1.5px solid #4ade80;
            border-radius: 10px;
            font-size: 15px;
            font-weight: 700;
        }
        QPushButton#cancelPlayBtn:hover {
            background-color: rgba(20, 56, 40, 0.95);
            border-color: #86efac;
        }
        QWidget#detailProgressBox {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 rgba(8, 48, 26, 0.9), stop:1 rgba(10, 72, 36, 0.9));
            border: 1.5px solid #22c55e;
            border-radius: 10px;
        }
        QProgressBar#detailProgressBar {
            background-color: rgba(4, 20, 12, 0.9);
            border: 1px solid rgba(74, 222, 128, 0.35);
            border-radius: 4px;
        }
        QProgressBar#detailProgressBar::chunk {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #16a34a, stop:1 #4ade80);
            border-radius: 3px;
        }
        QLabel#status {
            color: #f87171;
            font-size: 12px;
            font-weight: 600;
        }

        /* Card Discord */
        QPushButton#discordCard {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 rgba(20, 18, 56, 0.9), stop:1 rgba(40, 22, 82, 0.9));
            border: 1.5px solid #8b5cf6;
            border-radius: 14px;
            text-align: left;
        }
        QPushButton#discordCard:hover {
            border-color: #a78bfa;
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 rgba(30, 24, 78, 0.95), stop:1 rgba(58, 30, 114, 0.95));
        }

        /* Rodapé (Login & Home) */
        QWidget#bottomBar {
            background-color: rgba(5, 8, 22, 0.92);
            border-top: 1px solid rgba(56, 189, 248, 0.18);
        }
        QPushButton#footerLinkBtn {
            background: transparent;
            color: #cbd5e1;
            border: none;
            font-size: 12px;
            font-weight: 700;
            letter-spacing: 0.8px;
            padding: 6px 12px;
        }
        QPushButton#footerLinkBtn:hover {
            color: #22d3ee;
        }

        /* Abas de Navegação Pós-Login */
        QPushButton#navTabActive {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 rgba(14, 116, 144, 0.42), stop:1 rgba(8, 51, 68, 0.72));
            color: #ffffff;
            border: 1.5px solid #22d3ee;
            border-radius: 11px;
            padding: 8px 18px;
            font-size: 13px;
            font-weight: 700;
        }
        QPushButton#navTabLocked {
            background-color: rgba(12, 16, 40, 0.62);
            color: rgba(148, 163, 184, 0.62);
            border: 1px solid rgba(139, 92, 246, 0.28);
            border-radius: 11px;
            padding: 8px 16px;
            font-size: 13px;
            font-weight: 600;
        }
        QPushButton#navTabLocked:hover {
            border-color: rgba(139, 92, 246, 0.48);
            color: rgba(203, 213, 225, 0.8);
        }
        QPushButton#navTabInactive {
            background-color: rgba(12, 16, 40, 0.78);
            color: #cbd5e1;
            border: 1px solid rgba(139, 92, 246, 0.45);
            border-radius: 11px;
            padding: 8px 18px;
            font-size: 13px;
            font-weight: 700;
        }
        QPushButton#navTabInactive:hover {
            border-color: #22d3ee;
            color: #ffffff;
        }

        QPushButton#createModpackBtn {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 rgba(12, 74, 110, 0.6), stop:1 rgba(8, 51, 68, 0.8));
            color: #ffffff;
            border: 1.5px solid #22d3ee;
            border-radius: 11px;
            padding: 8px 18px;
            font-size: 13px;
            font-weight: 700;
        }
        QPushButton#createModpackBtn:hover {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #0e7490, stop:1 #06b6d4);
            border-color: #67e8f9;
        }

        QPushButton#iconToolBtn {
            background-color: rgba(12, 16, 40, 0.78);
            color: #cbd5e1;
            border: 1px solid rgba(139, 92, 246, 0.45);
            border-radius: 10px;
            font-size: 15px;
        }
        QPushButton#iconToolBtn:hover {
            border-color: #22d3ee;
            color: #ffffff;
        }

        QWidget#userPill {
            background-color: rgba(10, 16, 40, 0.82);
            border: 1px solid rgba(34, 211, 238, 0.35);
            border-radius: 16px;
        }
        QLabel#userNick {
            color: #f8fafc;
            font-size: 12px;
            font-weight: 700;
        }
        QPushButton#logoutBtn {
            background: transparent;
            color: #94a3b8;
            border: none;
            font-size: 11px;
            font-weight: 700;
            padding: 2px 6px;
        }
        QPushButton#logoutBtn:hover {
            color: #f87171;
        }

        /* Painel Dicas Diárias */
        QWidget#dailyTipsCard {
            background-color: rgba(10, 16, 40, 0.85);
            border: 1.5px solid #22d3ee;
            border-radius: 16px;
        }
        QLabel#tipsTitle {
            color: #22d3ee;
            font-size: 18px;
            font-weight: 800;
        }
        QLabel#tipsSubtitle {
            color: #fbbf24;
            font-size: 15px;
            font-weight: 700;
        }
        QLabel#tipsBody {
            color: #e2e8f0;
            font-size: 13px;
        }
        QPushButton#tipArrowBtn {
            background-color: rgba(20, 22, 58, 0.85);
            color: #e2e8f0;
            border: 1px solid rgba(139, 92, 246, 0.55);
            border-radius: 8px;
            font-size: 16px;
            font-weight: 700;
        }
        QPushButton#tipArrowBtn:hover {
            border-color: #22d3ee;
            color: #ffffff;
        }

        /* Tela de Detalhes do Modpack (Tela_modcks) */
        QWidget#detailCard {
            background-color: rgba(10, 16, 40, 0.86);
            border: 1.5px solid #22d3ee;
            border-radius: 16px;
        }
        QPushButton#backBtn {
            background-color: rgba(18, 20, 52, 0.85);
            color: #f8fafc;
            border: 1.5px solid #8b5cf6;
            border-radius: 11px;
            padding: 8px 18px;
            font-size: 13px;
            font-weight: 700;
        }
        QPushButton#backBtn:hover {
            border-color: #a78bfa;
            background-color: rgba(124, 58, 237, 0.25);
        }
        QWidget#modRowCard {
            background-color: rgba(15, 22, 50, 0.72);
            border-bottom: 1px solid rgba(56, 189, 248, 0.16);
            border-radius: 8px;
        }
        QLabel#modRowTitle {
            color: #ffffff;
            font-size: 14px;
            font-weight: 700;
        }
        QLabel#modRowVersion {
            color: #94a3b8;
            font-size: 11px;
        }
        QLabel#modRowLoaderPill {
            background-color: rgba(22, 163, 74, 0.22);
            color: #86efac;
            border: 1px solid rgba(34, 197, 94, 0.55);
            border-radius: 7px;
            padding: 2px 9px;
            font-size: 11px;
            font-weight: 700;
        }

        /* ScrollArea */
        QScrollArea {
            background: transparent;
            border: none;
        }
        QScrollBar:vertical {
            background: rgba(10, 16, 40, 0.45);
            width: 7px;
            border-radius: 3px;
        }
        QScrollBar::handle:vertical {
            background: rgba(56, 189, 248, 0.48);
            border-radius: 3px;
            min-height: 24px;
        }
        QScrollBar::handle:vertical:hover {
            background: #22d3ee;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0px;
        }
    )");
    setObjectName("root");
}

void LoginWindow::setupUi() {
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    pages = new QStackedWidget(this);
    rootLayout->addWidget(pages, 1);

    setupLoginPage();
    setupHomePage();

    pages->setCurrentIndex(0);
}

void LoginWindow::setupLoginPage() {
    auto *loginPage = new QWidget(this);
    auto *outerLayout = new QVBoxLayout(loginPage);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    auto *canvasLayout = new QVBoxLayout();
    canvasLayout->setContentsMargins(24, 22, 24, 18);
    canvasLayout->setSpacing(12);

    // Linha superior: Painel ATUALIZAÇÕES à esquerda
    auto *topRow = new QHBoxLayout();
    auto *updatesPanel = new QWidget(loginPage);
    updatesPanel->setObjectName("updatesPanel");
    updatesPanel->setFixedSize(256, 224);
    addNeonGlow(updatesPanel, QColor(34, 211, 238, 95), 20);

    auto *updLayout = new QVBoxLayout(updatesPanel);
    updLayout->setContentsMargins(16, 12, 14, 12);
    updLayout->setSpacing(8);

    auto *updHeader = new QLabel(QStringLiteral("ATUALIZAÇÕES"), updatesPanel);
    updHeader->setObjectName("updatesHeader");
    updHeader->setAlignment(Qt::AlignCenter);
    updLayout->addWidget(updHeader);

    auto *updScroll = new QScrollArea(updatesPanel);
    updScroll->setWidgetResizable(true);
    updScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *updListContainer = new QWidget(updScroll);
    updListContainer->setStyleSheet("background: transparent;");
    auto *updListLayout = new QVBoxLayout(updListContainer);
    updListLayout->setContentsMargins(0, 0, 4, 0);
    updListLayout->setSpacing(7);

    const QStringList versionNotes = {
        QStringLiteral("v%1 (Recente)").arg(QStringLiteral(GOAT_VERSION)),
        QStringLiteral("v2.0.0 — Novo visual"),
        QStringLiteral("Versões oficiais do Minecraft"),
        QStringLiteral("v1.1.0 — Fabric 1.21.4"),
        QStringLiteral("v1.0.0 — Lançamento")
    };
    for (const QString &note : versionNotes) {
        auto *row = new QHBoxLayout();
        row->setSpacing(8);
        auto *dot = new QLabel(QStringLiteral("●"), updListContainer);
        dot->setStyleSheet("color: #22d3ee; font-size: 9px;");
        row->addWidget(dot);
        auto *lbl = new QLabel(note, updListContainer);
        lbl->setObjectName("updateItem");
        row->addWidget(lbl, 1);
        updListLayout->addLayout(row);
    }
    updListLayout->addStretch();
    updScroll->setWidget(updListContainer);
    updLayout->addWidget(updScroll, 1);

    updatesStatusLabel = new QLabel(QStringLiteral("Verificando atualizações..."), updatesPanel);
    updatesStatusLabel->setObjectName("updatesStatus");
    updatesStatusLabel->setAlignment(Qt::AlignCenter);
    updLayout->addWidget(updatesStatusLabel);

    topRow->addWidget(updatesPanel, 0, Qt::AlignTop | Qt::AlignLeft);
    topRow->addStretch();
    canvasLayout->addLayout(topRow);

    canvasLayout->addStretch();

    // Centro: Nome de usuário + Input + ENTRAR
    auto *centerBox = new QWidget(loginPage);
    centerBox->setStyleSheet("background: transparent;");
    auto *centerLayout = new QVBoxLayout(centerBox);
    centerLayout->setContentsMargins(0, 0, 0, 0);
    centerLayout->setSpacing(12);
    centerLayout->setAlignment(Qt::AlignCenter);

    auto *heading = new QLabel(QStringLiteral("Nome de usuário"), centerBox);
    heading->setObjectName("loginHeading");
    heading->setAlignment(Qt::AlignCenter);
    centerLayout->addWidget(heading);

    usernameLineEdit = new QLineEdit(centerBox);
    usernameLineEdit->setObjectName("loginInput");
    usernameLineEdit->setPlaceholderText(QStringLiteral("Seu nome aqui"));
    usernameLineEdit->setAlignment(Qt::AlignCenter);
    usernameLineEdit->setMaxLength(16);
    usernameLineEdit->setFixedSize(330, 48);
    addNeonGlow(usernameLineEdit, QColor(34, 211, 238, 100), 18);
    centerLayout->addWidget(usernameLineEdit, 0, Qt::AlignHCenter);

    auto *enterBtn = new QPushButton(QStringLiteral("ENTRAR"), centerBox);
    enterBtn->setObjectName("enterBtn");
    enterBtn->setCursor(Qt::PointingHandCursor);
    enterBtn->setFixedSize(232, 48);
    addNeonGlow(enterBtn, QColor(34, 211, 238, 115), 22);
    centerLayout->addWidget(enterBtn, 0, Qt::AlignHCenter);

    statusLabel = new QLabel(QString(), centerBox);
    statusLabel->setObjectName("status");
    statusLabel->setAlignment(Qt::AlignCenter);
    statusLabel->setWordWrap(true);
    centerLayout->addWidget(statusLabel);

    canvasLayout->addWidget(centerBox, 0, Qt::AlignHCenter);
    canvasLayout->addStretch();

    // Linha inferior acima do footer: Card Discord à direita
    auto *discordRow = new QHBoxLayout();
    discordRow->addStretch();
    discordRow->addWidget(createDiscordCard(loginPage, false));
    canvasLayout->addLayout(discordRow);

    outerLayout->addLayout(canvasLayout, 1);

    // Barra inferior: CONFIGURAÇÕES | PERFIS
    auto *bottomBar = new QWidget(loginPage);
    bottomBar->setObjectName("bottomBar");
    bottomBar->setFixedHeight(44);
    auto *barLayout = new QHBoxLayout(bottomBar);
    barLayout->setContentsMargins(16, 0, 18, 0);
    barLayout->setSpacing(10);

    auto *settingsBtn = new QPushButton(QStringLiteral("⚙  CONFIGURAÇÕES"), bottomBar);
    settingsBtn->setObjectName("footerLinkBtn");
    settingsBtn->setCursor(Qt::PointingHandCursor);
    connect(settingsBtn, &QPushButton::clicked, this, &LoginWindow::openSettingsDialog);
    barLayout->addWidget(settingsBtn);

    auto *profilesBtn = new QPushButton(QStringLiteral("👤  PERFIS"), bottomBar);
    profilesBtn->setObjectName("footerLinkBtn");
    profilesBtn->setCursor(Qt::PointingHandCursor);
    connect(profilesBtn, &QPushButton::clicked, this, &LoginWindow::openProfilesDialog);
    barLayout->addWidget(profilesBtn);

    barLayout->addStretch();

    auto *versionLbl = new QLabel(QStringLiteral("Goat Launcher • v%1").arg(QStringLiteral(GOAT_VERSION)), bottomBar);
    versionLbl->setStyleSheet("color: #64748b; font-size: 11px; font-weight: 600;");
    barLayout->addWidget(versionLbl);

    outerLayout->addWidget(bottomBar);
    pages->addWidget(loginPage);

    connect(enterBtn, &QPushButton::clicked, this, &LoginWindow::handleLogin);
    connect(usernameLineEdit, &QLineEdit::returnPressed, this, &LoginWindow::handleLogin);
}

QWidget *LoginWindow::createDiscordCard(QWidget *parent, bool compact) {
    auto *card = new QPushButton(parent);
    card->setObjectName("discordCard");
    card->setCursor(Qt::PointingHandCursor);
    card->setFixedSize(compact ? QSize(236, 52) : QSize(258, 72));
    addNeonGlow(card, QColor(139, 92, 246, 120), 20);

    auto *layout = new QHBoxLayout(card);
    layout->setContentsMargins(compact ? 10 : 14, 6, 14, 6);
    layout->setSpacing(12);

    auto *iconLbl = new QLabel(card);
    const int iconSize = compact ? 38 : 48;
    iconLbl->setPixmap(renderDiscordIcon(iconSize));
    iconLbl->setFixedSize(iconSize, iconSize);
    iconLbl->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(iconLbl);

    auto *textCol = new QVBoxLayout();
    textCol->setSpacing(1);
    textCol->setAlignment(Qt::AlignVCenter);

    auto *title = new QLabel(compact ? QStringLiteral("Discord") : QStringLiteral("DISCORD"), card);
    title->setStyleSheet(compact
                           ? "color: #a78bfa; font-size: 14px; font-weight: 800;"
                           : "color: #ffffff; font-size: 17px; font-weight: 800; letter-spacing: 1px;");
    title->setAttribute(Qt::WA_TransparentForMouseEvents);
    textCol->addWidget(title);

    auto *sub = new QLabel(QStringLiteral("Junte-se à comunidade!"), card);
    sub->setStyleSheet("color: #cbd5e1; font-size: 11px; font-weight: 500;");
    sub->setAttribute(Qt::WA_TransparentForMouseEvents);
    textCol->addWidget(sub);

    layout->addLayout(textCol, 1);

    connect(card, &QPushButton::clicked, this, []() {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://discord.gg/PXBSPr5PuB")));
    });
    return card;
}

void LoginWindow::setupHomePage() {
    homeViews = new QStackedWidget(this);
    homeViews->addWidget(createMainDashboardView());
    homeViews->addWidget(createModpackDetailView());
    pages->addWidget(homeViews);
}

QWidget *LoginWindow::createMainDashboardView() {
    auto *container = new QWidget(this);
    auto *mainLayout = new QVBoxLayout(container);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    auto *contentArea = new QWidget(container);
    auto *contentLayout = new QVBoxLayout(contentArea);
    contentLayout->setContentsMargins(24, 18, 24, 14);
    contentLayout->setSpacing(16);

    // =====================================================
    // TOP NAV BAR: Inicio | Saves | Mods | Skin | + Criar Modpack
    // =====================================================
    auto *topBar = new QHBoxLayout();
    topBar->setSpacing(10);

    tabInicioBtn = new QPushButton(QStringLiteral("🏠  Início"), contentArea);
    tabInicioBtn->setObjectName("navTabActive");
    tabInicioBtn->setCursor(Qt::PointingHandCursor);
    tabInicioBtn->setFixedHeight(40);
    addNeonGlow(tabInicioBtn, QColor(34, 211, 238, 100), 16);
    connect(tabInicioBtn, &QPushButton::clicked, this, [this]() { switchDashboardTab(0); });
    topBar->addWidget(tabInicioBtn);

    const QString lockedTip = QStringLiteral("Em breve — será adicionado futuramente.");

    tabSavesBtn = new QPushButton(QStringLiteral("💾  Saves"), contentArea);
    styleLockedTab(tabSavesBtn, lockedTip);
    topBar->addWidget(tabSavesBtn);

    tabModsBtn = new QPushButton(QStringLiteral("🧩  Mods"), contentArea);
    tabModsBtn->setObjectName("navTabInactive");
    tabModsBtn->setCursor(Qt::PointingHandCursor);
    tabModsBtn->setFixedHeight(40);
    connect(tabModsBtn, &QPushButton::clicked, this, [this]() { switchDashboardTab(1); });
    topBar->addWidget(tabModsBtn);

    tabSkinBtn = new QPushButton(QStringLiteral("👕  Skin"), contentArea);
    styleLockedTab(tabSkinBtn, lockedTip);
    topBar->addWidget(tabSkinBtn);

    topBar->addStretch();

    auto *createModpackBtn = new QPushButton(QStringLiteral("⊕  Criar Modpack"), contentArea);
    createModpackBtn->setObjectName("createModpackBtn");
    createModpackBtn->setCursor(Qt::PointingHandCursor);
    createModpackBtn->setFixedHeight(40);
    addNeonGlow(createModpackBtn, QColor(34, 211, 238, 95), 16);
    connect(createModpackBtn, &QPushButton::clicked, this, &LoginWindow::handleOpenCreateModpack);
    topBar->addWidget(createModpackBtn);

    auto *settingsBtn = new QPushButton(QStringLiteral("⚙"), contentArea);
    settingsBtn->setObjectName("iconToolBtn");
    settingsBtn->setCursor(Qt::PointingHandCursor);
    settingsBtn->setFixedSize(40, 40);
    settingsBtn->setToolTip(QStringLiteral("Configurações (Memória RAM e Dados)"));
    connect(settingsBtn, &QPushButton::clicked, this, &LoginWindow::openSettingsDialog);
    topBar->addWidget(settingsBtn);

    auto *userPill = new QWidget(contentArea);
    userPill->setObjectName("userPill");
    userPill->setFixedHeight(40);
    auto *pillLayout = new QHBoxLayout(userPill);
    pillLayout->setContentsMargins(8, 4, 10, 4);
    pillLayout->setSpacing(8);

    headerUserAvatar = new QLabel(userPill);
    headerUserAvatar->setFixedSize(28, 28);
    if (!logoPixmap.isNull()) {
        headerUserAvatar->setPixmap(createCircularPixmap(logoPixmap, 28));
    }
    pillLayout->addWidget(headerUserAvatar);

    headerUserName = new QLabel(QStringLiteral("Jogador"), userPill);
    headerUserName->setObjectName("userNick");
    pillLayout->addWidget(headerUserName);

    auto *logoutBtn = new QPushButton(QStringLiteral("Sair"), userPill);
    logoutBtn->setObjectName("logoutBtn");
    logoutBtn->setCursor(Qt::PointingHandCursor);
    logoutBtn->setToolTip(QStringLiteral("Trocar usuário"));
    connect(logoutBtn, &QPushButton::clicked, this, &LoginWindow::returnToLogin);
    pillLayout->addWidget(logoutBtn);

    topBar->addWidget(userPill);
    contentLayout->addLayout(topBar);

    // =====================================================
    // CORPO (ESQUERDA: MEUS MODPACKS | DIREITA: DICAS DIÁRIAS)
    // =====================================================
    auto *bodyRow = new QHBoxLayout();
    bodyRow->setSpacing(20);

    // Coluna Esquerda
    auto *leftCol = new QVBoxLayout();
    leftCol->setSpacing(10);

    auto *secHeader = new QHBoxLayout();
    secHeader->setSpacing(8);

    auto *starLbl = new QLabel(QStringLiteral("⭐"), contentArea);
    starLbl->setStyleSheet("font-size: 20px;");
    secHeader->addWidget(starLbl);

    auto *secTitle = new QLabel(QStringLiteral("Meus Modpacks"), contentArea);
    secTitle->setStyleSheet("color: #ffffff; font-size: 21px; font-weight: 800;");
    secHeader->addWidget(secTitle);

    modpackCountLabel = new QLabel(contentArea);
    modpackCountLabel->setStyleSheet("color: #94a3b8; font-size: 12px; font-weight: 600; margin-left: 6px;");
    secHeader->addWidget(modpackCountLabel);
    secHeader->addStretch();

    leftCol->addLayout(secHeader);

    modpackScrollArea = new QScrollArea(contentArea);
    modpackScrollArea->setWidgetResizable(true);
    modpackScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    modpackScrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    modpackListWidget = new QWidget(modpackScrollArea);
    modpackListWidget->setStyleSheet("background: transparent;");
    modpackListLayout = new QVBoxLayout(modpackListWidget);
    modpackListLayout->setContentsMargins(2, 4, 8, 8);
    modpackListLayout->setSpacing(12);
    modpackListLayout->setAlignment(Qt::AlignTop);

    modpackScrollArea->setWidget(modpackListWidget);
    leftCol->addWidget(modpackScrollArea, 1);

    bodyRow->addLayout(leftCol, 7);

    // Coluna Direita: Dicas Diárias
    auto *tipsCard = new QWidget(contentArea);
    tipsCard->setObjectName("dailyTipsCard");
    tipsCard->setMinimumWidth(265);
    tipsCard->setMaximumWidth(315);
    addNeonGlow(tipsCard, QColor(34, 211, 238, 70), 20);

    auto *tipsLayout = new QVBoxLayout(tipsCard);
    tipsLayout->setContentsMargins(18, 18, 18, 16);
    tipsLayout->setSpacing(12);

    auto *tipsHeader = new QLabel(QStringLiteral("💡  Dicas Diárias"), tipsCard);
    tipsHeader->setObjectName("tipsTitle");
    tipsHeader->setAlignment(Qt::AlignCenter);
    tipsLayout->addWidget(tipsHeader);

    tipsLayout->addStretch(1);

    auto *bookLbl = new QLabel(tipsCard);
    bookLbl->setPixmap(renderEnchantedBookIcon(108));
    bookLbl->setAlignment(Qt::AlignCenter);
    tipsLayout->addWidget(bookLbl, 0, Qt::AlignCenter);

    auto *tipsSub = new QLabel(QStringLiteral("Você sabia?"), tipsCard);
    tipsSub->setObjectName("tipsSubtitle");
    tipsSub->setAlignment(Qt::AlignCenter);
    tipsLayout->addWidget(tipsSub);

    tipTextLabel = new QLabel(tipsCard);
    tipTextLabel->setObjectName("tipsBody");
    tipTextLabel->setAlignment(Qt::AlignCenter);
    tipTextLabel->setWordWrap(true);
    tipsLayout->addWidget(tipTextLabel);

    tipsLayout->addStretch(1);

    auto *divider = new QFrame(tipsCard);
    divider->setFrameShape(QFrame::HLine);
    divider->setStyleSheet("background-color: rgba(148, 163, 184, 0.25); max-height: 1px;");
    tipsLayout->addWidget(divider);

    auto *carouselRow = new QHBoxLayout();
    carouselRow->setSpacing(8);

    auto *prevBtn = new QPushButton(QStringLiteral("‹"), tipsCard);
    prevBtn->setObjectName("tipArrowBtn");
    prevBtn->setCursor(Qt::PointingHandCursor);
    prevBtn->setFixedSize(36, 36);
    connect(prevBtn, &QPushButton::clicked, this, &LoginWindow::prevDailyTip);
    carouselRow->addWidget(prevBtn);

    carouselRow->addStretch();
    tipDots.clear();
    for (int i = 0; i < 5; ++i) {
        auto *dot = new QLabel(QStringLiteral("●"), tipsCard);
        dot->setAlignment(Qt::AlignCenter);
        tipDots.append(dot);
        carouselRow->addWidget(dot);
    }
    carouselRow->addStretch();

    auto *nextBtn = new QPushButton(QStringLiteral("›"), tipsCard);
    nextBtn->setObjectName("tipArrowBtn");
    nextBtn->setCursor(Qt::PointingHandCursor);
    nextBtn->setFixedSize(36, 36);
    connect(nextBtn, &QPushButton::clicked, this, &LoginWindow::nextDailyTip);
    carouselRow->addWidget(nextBtn);

    tipsLayout->addLayout(carouselRow);
    bodyRow->addWidget(tipsCard, 3);

    dashboardContent = new QStackedWidget(contentArea);
    auto *homeBody = new QWidget(dashboardContent);
    homeBody->setLayout(bodyRow);
    dashboardContent->addWidget(homeBody);
    modrinthModsPage = new ModrinthModsPage(dashboardContent);
    dashboardContent->addWidget(modrinthModsPage);
    connect(modrinthModsPage, &ModrinthModsPage::modpackImported, this, [this]() { refreshModpacksList(); });
    contentLayout->addWidget(dashboardContent, 1);
    mainLayout->addWidget(contentArea, 1);

    // =====================================================
    // BARRA INFERIOR DE STATUS + DISCORD
    // =====================================================
    auto *bottomBar = new QWidget(container);
    bottomBar->setObjectName("bottomBar");
    bottomBar->setFixedHeight(72);
    auto *barLayout = new QHBoxLayout(bottomBar);
    barLayout->setContentsMargins(24, 8, 24, 8);
    barLayout->setSpacing(12);

    auto *statusDot = new QLabel(QStringLiteral("●"), bottomBar);
    statusDot->setStyleSheet("color: #22c55e; font-size: 13px;");
    barLayout->addWidget(statusDot);

    footerStatusLabel = new QLabel(QStringLiteral("Pronto para jogar!"), bottomBar);
    footerStatusLabel->setStyleSheet("color: #f8fafc; font-size: 13px; font-weight: 600;");
    barLayout->addWidget(footerStatusLabel);

    auto *sep1 = new QLabel(QStringLiteral("|"), bottomBar);
    sep1->setStyleSheet("color: rgba(148, 163, 184, 0.45);");
    barLayout->addWidget(sep1);

    auto *verLabel = new QLabel(QStringLiteral("Versão do Launcher: %1").arg(QStringLiteral(GOAT_VERSION)), bottomBar);
    verLabel->setStyleSheet("color: #cbd5e1; font-size: 12px;");
    barLayout->addWidget(verLabel);

    auto *sep2 = new QLabel(QStringLiteral("|"), bottomBar);
    sep2->setStyleSheet("color: rgba(148, 163, 184, 0.45);");
    barLayout->addWidget(sep2);

    ramStatusBtn = new QPushButton(QStringLiteral("RAM: %1 GB").arg(selectedMemoryGb), bottomBar);
    ramStatusBtn->setObjectName("footerLinkBtn");
    ramStatusBtn->setCursor(Qt::PointingHandCursor);
    ramStatusBtn->setToolTip(QStringLiteral("Clique para ajustar a memória do Minecraft"));
    connect(ramStatusBtn, &QPushButton::clicked, this, &LoginWindow::openSettingsDialog);
    barLayout->addWidget(ramStatusBtn);

    barLayout->addStretch();
    barLayout->addWidget(createDiscordCard(bottomBar, true));

    mainLayout->addWidget(bottomBar);

    updateDailyTip();
    return container;
}

QWidget *LoginWindow::createModpackDetailView() {
    auto *container = new QWidget(this);
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(24, 18, 24, 20);
    layout->setSpacing(16);

    // Barra superior: < Meus Modpacks | Modpack
    auto *topBar = new QHBoxLayout();
    topBar->setSpacing(12);

    auto *backTopBtn = new QPushButton(QStringLiteral("‹  Meus Modpacks"), container);
    backTopBtn->setObjectName("backBtn");
    backTopBtn->setCursor(Qt::PointingHandCursor);
    backTopBtn->setFixedHeight(40);
    connect(backTopBtn, &QPushButton::clicked, this, &LoginWindow::closeModpackDetails);
    topBar->addWidget(backTopBtn);

    auto *modsTabBtn = new QPushButton(QStringLiteral("📦  Modpack"), container);
    modsTabBtn->setObjectName("navTabActive");
    modsTabBtn->setFixedHeight(40);
    addNeonGlow(modsTabBtn, QColor(34, 211, 238, 100), 16);
    topBar->addWidget(modsTabBtn);

    topBar->addStretch();
    layout->addLayout(topBar);

    // Corpo em 2 colunas
    auto *bodyRow = new QHBoxLayout();
    bodyRow->setSpacing(20);

    // Esquerda: Capa + Nome + Informações
    auto *leftCol = new QVBoxLayout();
    leftCol->setSpacing(14);

    auto *previewCard = new QWidget(container);
    previewCard->setObjectName("detailCard");
    addNeonGlow(previewCard, QColor(34, 211, 238, 70), 18);
    auto *previewLayout = new QVBoxLayout(previewCard);
    previewLayout->setContentsMargins(16, 16, 16, 16);
    previewLayout->setSpacing(12);

    detailBannerLabel = new QLabel(previewCard);
    detailBannerLabel->setFixedHeight(200);
    detailBannerLabel->setAlignment(Qt::AlignCenter);
    previewLayout->addWidget(detailBannerLabel);

    detailTitleLabel = new QLabel(previewCard);
    detailTitleLabel->setStyleSheet("color: #ffffff; font-size: 24px; font-weight: 800;");
    detailTitleLabel->setAlignment(Qt::AlignCenter);
    detailTitleLabel->setWordWrap(true);
    previewLayout->addWidget(detailTitleLabel);

    auto *chipsRow = new QHBoxLayout();
    chipsRow->setSpacing(8);
    chipsRow->addStretch();

    detailVersionChip = new QLabel(previewCard);
    detailVersionChip->setStyleSheet("color: #bae6fd; background-color: rgba(15, 23, 42, 0.75); border: 1px solid rgba(56, 189, 248, 0.35); border-radius: 10px; padding: 4px 10px; font-size: 12px; font-weight: 600;");
    chipsRow->addWidget(detailVersionChip);

    detailLoaderChip = new QLabel(previewCard);
    detailLoaderChip->setStyleSheet("background-color: rgba(147, 51, 234, 0.3); color: #e9d5ff; border: 1px solid #a855f7; border-radius: 10px; padding: 4px 10px; font-size: 12px; font-weight: 700;");
    chipsRow->addWidget(detailLoaderChip);

    detailTypeChip = new QLabel(previewCard);
    detailTypeChip->setStyleSheet("background-color: rgba(99, 102, 241, 0.25); color: #c7d2fe; border: 1px solid #818cf8; border-radius: 10px; padding: 4px 10px; font-size: 12px; font-weight: 700;");
    chipsRow->addWidget(detailTypeChip);

    chipsRow->addStretch();
    previewLayout->addLayout(chipsRow);
    leftCol->addWidget(previewCard);

    auto *infoCard = new QWidget(container);
    infoCard->setObjectName("detailCard");
    auto *infoLayout = new QVBoxLayout(infoCard);
    infoLayout->setContentsMargins(18, 14, 18, 14);
    infoLayout->setSpacing(8);

    auto *infoHeader = new QLabel(QStringLiteral("ℹ  Informações"), infoCard);
    infoHeader->setStyleSheet("color: #22d3ee; font-size: 16px; font-weight: 800;");
    infoLayout->addWidget(infoHeader);

    detailInfoLoaderLabel = new QLabel(infoCard);
    detailInfoLoaderLabel->setStyleSheet("color: #e2e8f0; font-size: 13px;");
    infoLayout->addWidget(detailInfoLoaderLabel);

    detailInfoVersionLabel = new QLabel(infoCard);
    detailInfoVersionLabel->setStyleSheet("color: #e2e8f0; font-size: 13px;");
    infoLayout->addWidget(detailInfoVersionLabel);

    detailInfoProfileLabel = new QLabel(infoCard);
    detailInfoProfileLabel->setStyleSheet("color: #94a3b8; font-size: 12px;");
    infoLayout->addWidget(detailInfoProfileLabel);

    auto *instanceFolders = new QHBoxLayout();
    instanceFolders->setSpacing(8);
    auto *openModsFolder = new QPushButton(QStringLiteral("📂  Abrir Mods"), infoCard);
    auto *openTexturesFolder = new QPushButton(QStringLiteral("🖼  Abrir Texturas"), infoCard);
    for (QPushButton *button : {openModsFolder, openTexturesFolder}) {
        button->setCursor(Qt::PointingHandCursor);
        button->setMinimumHeight(34);
        button->setStyleSheet(QStringLiteral(
            "QPushButton{color:#e7e6f4;background:rgba(43,38,72,0.68);border:1px solid rgba(143,120,230,0.48);border-radius:9px;padding:6px 10px;font-size:11px;font-weight:700;}"
            "QPushButton:hover{color:#fff;background:rgba(86,65,153,0.78);border-color:#a891ff;}"));
        instanceFolders->addWidget(button, 1);
    }
    connect(openModsFolder, &QPushButton::clicked, this, [this]() {
        const QString instance = ModpackManager::instanceDirectoryForId(inspectedModpack.id.isEmpty() ? inspectedModpack.name : inspectedModpack.id);
        const QString path = QDir(instance).filePath(QStringLiteral("mods"));
        if (!QDir().mkpath(path)) {
            GoatUi::showThemedMessage(this, QStringLiteral("Pasta indisponível"), QStringLiteral("Não consegui abrir a pasta de mods desta instância."));
            return;
        }
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    connect(openTexturesFolder, &QPushButton::clicked, this, [this]() {
        const QString instance = ModpackManager::instanceDirectoryForId(inspectedModpack.id.isEmpty() ? inspectedModpack.name : inspectedModpack.id);
        const QString path = QDir(instance).filePath(QStringLiteral("resourcepacks"));
        if (!QDir().mkpath(path)) {
            GoatUi::showThemedMessage(this, QStringLiteral("Pasta indisponível"), QStringLiteral("Não consegui abrir a pasta de texturas desta instância."));
            return;
        }
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    infoLayout->addLayout(instanceFolders);

    leftCol->addWidget(infoCard);
    leftCol->addStretch();
    bodyRow->addLayout(leftCol, 5);

    // Direita: Mods do Modpack
    auto *modsCard = new QWidget(container);
    modsCard->setObjectName("detailCard");
    addNeonGlow(modsCard, QColor(34, 211, 238, 70), 18);
    auto *modsCardLayout = new QVBoxLayout(modsCard);
    modsCardLayout->setContentsMargins(18, 16, 18, 14);
    modsCardLayout->setSpacing(12);

    auto *modsHeader = new QLabel(QStringLiteral("🧩  Mods do Modpack"), modsCard);
    modsHeader->setStyleSheet("color: #ffffff; font-size: 17px; font-weight: 800;");
    modsCardLayout->addWidget(modsHeader);

    auto *modsScroll = new QScrollArea(modsCard);
    modsScroll->setWidgetResizable(true);
    modsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    detailModsListWidget = new QWidget(modsScroll);
    detailModsListWidget->setStyleSheet("background: transparent;");
    detailModsListLayout = new QVBoxLayout(detailModsListWidget);
    detailModsListLayout->setContentsMargins(0, 0, 6, 0);
    detailModsListLayout->setSpacing(8);
    detailModsListLayout->setAlignment(Qt::AlignTop);

    modsScroll->setWidget(detailModsListWidget);
    modsCardLayout->addWidget(modsScroll, 1);

    bodyRow->addWidget(modsCard, 6);
    layout->addLayout(bodyRow, 1);

    // Barra inferior: < Voltar | Progresso | ▶ Jogar
    auto *bottomRow = new QHBoxLayout();
    bottomRow->setSpacing(14);
    auto *backBottomBtn = new QPushButton(QStringLiteral("‹  Voltar"), container);
    backBottomBtn->setObjectName("backBtn");
    backBottomBtn->setCursor(Qt::PointingHandCursor);
    backBottomBtn->setFixedSize(160, 44);
    connect(backBottomBtn, &QPushButton::clicked, this, &LoginWindow::closeModpackDetails);
    bottomRow->addWidget(backBottomBtn);

    detailProgressWidget = new QWidget(container);
    detailProgressWidget->setObjectName("detailProgressBox");
    detailProgressWidget->setFixedHeight(44);
    detailProgressWidget->setVisible(false);
    auto *dpLayout = new QVBoxLayout(detailProgressWidget);
    dpLayout->setContentsMargins(14, 6, 14, 6);
    dpLayout->setSpacing(4);
    auto *dpTop = new QHBoxLayout();
    dpTop->setContentsMargins(0, 0, 0, 0);
    detailProgressStatusLabel = new QLabel(QStringLiteral("⬇  Preparando..."), detailProgressWidget);
    detailProgressStatusLabel->setStyleSheet("color: #ecfdf5; font-size: 12px; font-weight: 700;");
    dpTop->addWidget(detailProgressStatusLabel, 1);
    detailProgressPercentLabel = new QLabel(QStringLiteral("0%"), detailProgressWidget);
    detailProgressPercentLabel->setStyleSheet("color: #ffffff; font-size: 12px; font-weight: 800;");
    dpTop->addWidget(detailProgressPercentLabel);
    dpLayout->addLayout(dpTop);

    detailProgressBar = new QProgressBar(detailProgressWidget);
    detailProgressBar->setObjectName("detailProgressBar");
    detailProgressBar->setRange(0, 100);
    detailProgressBar->setValue(0);
    detailProgressBar->setTextVisible(false);
    detailProgressBar->setFixedHeight(7);
    dpLayout->addWidget(detailProgressBar);
    bottomRow->addWidget(detailProgressWidget, 1);

    bottomRow->addStretch();

    detailPlayBtn = new QPushButton(QStringLiteral("▶  Jogar"), container);
    detailPlayBtn->setObjectName("enterBtn");
    detailPlayBtn->setCursor(Qt::PointingHandCursor);
    detailPlayBtn->setFixedSize(210, 44);
    addNeonGlow(detailPlayBtn, QColor(34, 211, 238, 110), 18);
    connect(detailPlayBtn, &QPushButton::clicked, this, [this]() {
        handlePlayModpack(inspectedModpack);
    });
    bottomRow->addWidget(detailPlayBtn);

    layout->addLayout(bottomRow);
    return container;
}

void LoginWindow::styleLockedTab(QPushButton *btn, const QString &tooltipText) {
    if (!btn) return;
    btn->setObjectName("navTabLocked");
    btn->setFixedHeight(40);
    btn->setCursor(Qt::ForbiddenCursor);
    btn->setToolTip(tooltipText);
    btn->setFocusPolicy(Qt::NoFocus);
    btn->setText(btn->text() + QStringLiteral("  🔒"));
}

void LoginWindow::switchDashboardTab(int index) {
    const int dashboardIndex = index == 1 ? 1 : 0;
    if (homeViews)
        homeViews->setCurrentIndex(0);
    if (dashboardContent)
        dashboardContent->setCurrentIndex(dashboardIndex);
    if (dashboardIndex == 1 && modrinthModsPage)
        modrinthModsPage->refreshCatalog();
    const bool showMods = dashboardIndex == 1;
    if (tabInicioBtn) {
        tabInicioBtn->setObjectName(showMods ? "navTabInactive" : "navTabActive");
        tabInicioBtn->style()->unpolish(tabInicioBtn);
        tabInicioBtn->style()->polish(tabInicioBtn);
    }
    if (tabModsBtn) {
        tabModsBtn->setObjectName(showMods ? "navTabActive" : "navTabInactive");
        tabModsBtn->style()->unpolish(tabModsBtn);
        tabModsBtn->style()->polish(tabModsBtn);
    }
}

void LoginWindow::openModpackDetails(const Modpack &pack) {
    inspectedModpack = pack;

    QPixmap bannerPix;
    if (!pack.imagePath.isEmpty() && QFile::exists(pack.imagePath))
        bannerPix.load(pack.imagePath);
    if (bannerPix.isNull())
        bannerPix.load(":/images/default_modpack.png");

    detailBannerLabel->setPixmap(createRoundedPixmap(bannerPix, 380, 194, 12));
    detailTitleLabel->setText(pack.name);

    const QString ver = pack.gameVersion.isEmpty() ? QStringLiteral("1.21.4") : pack.gameVersion;
    const QString loader = pack.modLoader.isEmpty() ? QStringLiteral("Fabric") : pack.modLoader;

    detailVersionChip->setText(QStringLiteral("🧊 Versão: %1").arg(ver));
    detailLoaderChip->setText(QStringLiteral("🏷 %1").arg(loader));
    detailTypeChip->setText(pack.isOfficial ? QStringLiteral("⭐ Oficial") : QStringLiteral("🎮 Modpack"));

    detailInfoLoaderLabel->setText(QStringLiteral("📦  Loader: <b style='color:#4ade80;'>%1</b>").arg(loader));
    detailInfoVersionLabel->setText(QStringLiteral("📅  Versão: <b>%1</b>").arg(ver));
    detailInfoProfileLabel->setText(QStringLiteral("⚙  Mods adicionados nesta instância"));

    populateModpackMods(pack);
    updateMinecraftControls();

    if (homeViews)
        homeViews->setCurrentIndex(1);
}

void LoginWindow::closeModpackDetails() {
    if (homeViews)
        homeViews->setCurrentIndex(0);
}

void LoginWindow::populateModpackMods(const Modpack &pack) {
    QLayoutItem *child;
    while ((child = detailModsListLayout->takeAt(0)) != nullptr) {
        if (child->widget())
            child->widget()->deleteLater();
        delete child;
    }

    const QString instanceDirectory = ModpackManager::instanceDirectoryForId(pack.id.isEmpty() ? pack.name : pack.id);
    const QString modsDirectory = QDir(instanceDirectory).filePath(QStringLiteral("mods"));
    const QStringList mods = QDir(modsDirectory).entryList({QStringLiteral("*.jar")}, QDir::Files, QDir::Name);
    if (mods.isEmpty()) {
        auto *emptyLbl = new QLabel(QStringLiteral("Nenhum mod instalado. Coloque os arquivos .jar na pasta mods desta instância."), detailModsListWidget);
        emptyLbl->setStyleSheet("color: #94a3b8; font-size: 13px; padding: 12px;");
        detailModsListLayout->addWidget(emptyLbl);
        return;
    }

    QJsonObject downloadedFileMetadata;
    QFile metadataFile(QDir(instanceDirectory).filePath(QStringLiteral(".goat-modrinth-downloads.json")));
    if (metadataFile.open(QIODevice::ReadOnly)) {
        const QJsonDocument metadataDocument = QJsonDocument::fromJson(metadataFile.readAll());
        if (metadataDocument.isObject())
            downloadedFileMetadata = metadataDocument.object().value(QStringLiteral("files")).toObject();
    }

    const QString loaderName = pack.modLoader.isEmpty() ? QStringLiteral("Fabric") : pack.modLoader;
    for (int i = 0; i < mods.size(); ++i) {
        const QString fileName = mods.at(i);
        const QJsonObject savedMetadata = downloadedFileMetadata.value(QStringLiteral("mods/") + fileName).toObject();
        const QString title = savedMetadata.value(QStringLiteral("title")).toString().trimmed().isEmpty()
            ? QFileInfo(fileName).completeBaseName()
            : savedMetadata.value(QStringLiteral("title")).toString().trimmed();

        auto *row = new QWidget(detailModsListWidget);
        row->setObjectName("modRowCard");
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(12, 9, 12, 9);
        rowLayout->setSpacing(12);

        auto *badge = new QLabel(title.left(1).toUpper(), row);
        badge->setFixedSize(36, 36);
        badge->setAlignment(Qt::AlignCenter);
        badge->setToolTip(title);
        const QString accent = (i % 3 == 0) ? QStringLiteral("#22c55e") : (i % 3 == 1 ? QStringLiteral("#a855f7") : QStringLiteral("#06b6d4"));
        badge->setStyleSheet(QStringLiteral("background-color: rgba(15, 23, 42, 0.9); color: %1; border: 1.5px solid %1; border-radius: 9px; font-size: 15px; font-weight: 800;").arg(accent));
        rowLayout->addWidget(badge);

        auto fetchAndApplyIcon = [this, accent, safeBadge = QPointer<QLabel>(badge)](const QString &iconAddress) {
            const QUrl iconUrl(iconAddress);
            if (!safeBadge || !iconUrl.isValid() || iconUrl.scheme() != QStringLiteral("https")) return;
            QNetworkRequest request(iconUrl);
            request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
            request.setTransferTimeout(20000);
            request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DHblocks-GoatLauncher/2.1.0"));
            QNetworkReply *reply = modrinthImageManager->get(request);
            connect(reply, &QNetworkReply::finished, this, [reply, safeBadge, accent]() {
                const QByteArray bytes = reply->readAll();
                const bool ok = reply->error() == QNetworkReply::NoError;
                reply->deleteLater();
                if (!ok || !safeBadge) return;
                QPixmap image;
                if (!image.loadFromData(bytes)) return;
                safeBadge->setText(QString());
                safeBadge->setPixmap(image.scaled(36, 36, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
                safeBadge->setStyleSheet(QStringLiteral("background:rgba(15,23,42,0.8);border:1.5px solid %1;border-radius:9px;").arg(accent));
            });
        };

        const QString savedIcon = savedMetadata.value(QStringLiteral("icon_url")).toString();
        if (!savedIcon.isEmpty()) {
            fetchAndApplyIcon(savedIcon);
        } else {
            QUrl searchUrl(QStringLiteral("https://api.modrinth.com/v2/search"));
            QUrlQuery query;
            QString searchTerms = QFileInfo(fileName).completeBaseName();
            searchTerms.replace(QRegularExpression(QStringLiteral("(?i)[-_]?(fabric|forge|neoforge|quilt)")), QStringLiteral(" "));
            searchTerms.replace(QRegularExpression(QStringLiteral("(?i)[-_+]?(mc)?\\d+(?:\\.\\d+)+(?:[-+].*)?$")), QString());
            searchTerms.replace(QRegularExpression(QStringLiteral("[._+_-]+")), QStringLiteral(" "));
            query.addQueryItem(QStringLiteral("query"), searchTerms.trimmed());
            query.addQueryItem(QStringLiteral("facets"), QStringLiteral("[[\"project_type:mod\"]]"));
            query.addQueryItem(QStringLiteral("limit"), QStringLiteral("1"));
            searchUrl.setQuery(query);
            QNetworkRequest request(searchUrl);
            request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
            request.setTransferTimeout(20000);
            request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DHblocks-GoatLauncher/2.1.0"));
            QNetworkReply *reply = modrinthImageManager->get(request);
            connect(reply, &QNetworkReply::finished, this, [reply, fetchAndApplyIcon]() {
                const QByteArray data = reply->readAll();
                const bool ok = reply->error() == QNetworkReply::NoError;
                reply->deleteLater();
                if (!ok) return;
                const QJsonDocument document = QJsonDocument::fromJson(data);
                const QJsonArray hits = document.object().value(QStringLiteral("hits")).toArray();
                if (!hits.isEmpty())
                    fetchAndApplyIcon(hits.first().toObject().value(QStringLiteral("icon_url")).toString());
            });
        }

        auto *textCol = new QVBoxLayout();
        textCol->setSpacing(2);

        auto *nameLbl = new QLabel(title, row);
        nameLbl->setObjectName("modRowTitle");
        textCol->addWidget(nameLbl);

        auto *metaRow = new QHBoxLayout();
        metaRow->setSpacing(10);
        auto *verLbl = new QLabel(QStringLiteral("Arquivo instalado"), row);
        verLbl->setObjectName("modRowVersion");
        metaRow->addWidget(verLbl);

        auto *ldrLbl = new QLabel(QStringLiteral("🏷 %1").arg(loaderName), row);
        ldrLbl->setObjectName("modRowLoaderPill");
        metaRow->addWidget(ldrLbl);
        metaRow->addStretch();

        textCol->addLayout(metaRow);
        rowLayout->addLayout(textCol, 1);

        detailModsListLayout->addWidget(row);
    }
}

void LoginWindow::updateDailyTip() {
    static const QStringList tips = {
        QStringLiteral("Encantamentos como \"Eficiência\" ajudam a quebrar blocos mais rapidamente!"),
        QStringLiteral("Use o botão \"+ Criar Modpack\" para montar perfis diferentes de desempenho."),
        QStringLiteral("Ajuste a Memória RAM nas Configurações (⚙) caso o jogo precise de mais folga."),
        QStringLiteral("Clique em qualquer card de Modpack para ver os mods instalados na instância."),
        QStringLiteral("Adicione arquivos .jar à pasta mods da instância para usar seus mods locais.")
    };

    if (tipTextLabel)
        tipTextLabel->setText(tips.at(currentTipIndex % tips.size()));

    for (int i = 0; i < tipDots.size(); ++i) {
        const bool active = (i == currentTipIndex);
        tipDots[i]->setStyleSheet(active
                                      ? "color: #22d3ee; font-size: 13px;"
                                      : "color: rgba(139, 92, 246, 0.45); font-size: 11px;");
    }
}

void LoginWindow::prevDailyTip() {
    currentTipIndex = (currentTipIndex + 4) % 5;
    updateDailyTip();
}

void LoginWindow::nextDailyTip() {
    currentTipIndex = (currentTipIndex + 1) % 5;
    updateDailyTip();
}

void LoginWindow::openSettingsDialog() {
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Configurações | Goat Launcher"));
    dlg.setWindowFlag(Qt::FramelessWindowHint, true);
    dlg.setWindowIcon(QIcon(":/images/logo.png"));
    dlg.setModal(true);
    dlg.setFixedWidth(450);
    dlg.setStyleSheet(R"(
        QDialog {
            background-color: #090e26;
            border: 1.5px solid #22d3ee;
            border-radius: 16px;
            color: #f8fafc;
            font-family: "Segoe UI", "Inter", sans-serif;
        }
        QLabel#secTitle {
            color: #22d3ee;
            font-size: 14px;
            font-weight: 800;
        }
        QCheckBox {
            color: #e2e8f0;
            font-size: 13px;
            spacing: 8px;
        }
        QPushButton#saveBtn {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #0e7490, stop:1 #06b6d4);
            color: #ffffff;
            border: 1.5px solid #22d3ee;
            border-radius: 10px;
            padding: 8px 18px;
            font-size: 13px;
            font-weight: 700;
        }
        QPushButton#dangerBtn {
            background-color: rgba(239, 68, 68, 0.16);
            color: #fca5a5;
            border: 1px solid rgba(239, 68, 68, 0.5);
            border-radius: 10px;
            padding: 8px 14px;
            font-size: 12px;
            font-weight: 700;
        }
        QPushButton#dangerBtn:hover {
            background-color: rgba(239, 68, 68, 0.35);
            color: #ffffff;
        }
    )");

    auto *layout = new QVBoxLayout(&dlg);
    layout->setContentsMargins(24, 22, 24, 22);
    layout->setSpacing(14);

    auto *title = new QLabel(QStringLiteral("⚙  Configurações do Launcher"), &dlg);
    title->setStyleSheet("color: #ffffff; font-size: 18px; font-weight: 800;");
    layout->addWidget(title);

    auto *ramLabel = new QLabel(QStringLiteral("Memória RAM do Minecraft: %1 GB").arg(selectedMemoryGb), &dlg);
    ramLabel->setObjectName("secTitle");
    layout->addWidget(ramLabel);

    auto *slider = new QSlider(Qt::Horizontal, &dlg);
    slider->setRange(2, 16);
    slider->setSingleStep(1);
    slider->setTickPosition(QSlider::TicksBelow);
    slider->setTickInterval(2);
    slider->setValue(selectedMemoryGb);
    connect(slider, &QSlider::valueChanged, this, [this, ramLabel](int val) {
        selectedMemoryGb = val;
        ramLabel->setText(QStringLiteral("Memória RAM do Minecraft: %1 GB").arg(val));
        QSettings(QStringLiteral("Goat"), QStringLiteral("Launcher")).setValue(QStringLiteral("minecraft/memoryGb"), val);
        if (ramStatusBtn)
            ramStatusBtn->setText(QStringLiteral("RAM: %1 GB").arg(val));
    });
    layout->addWidget(slider);

    auto *rememberBox = new QCheckBox(QStringLiteral("Lembrar meu usuário ao abrir o launcher"), &dlg);
    rememberBox->setChecked(rememberUsername);
    connect(rememberBox, &QCheckBox::toggled, this, [this](bool checked) {
        rememberUsername = checked;
        QSettings(QStringLiteral("Goat"), QStringLiteral("Launcher")).setValue(QStringLiteral("launcher/rememberUser"), checked);
    });
    layout->addWidget(rememberBox);

    auto *fullScreenBox = new QCheckBox(QStringLiteral("Tela cheia"), &dlg);
    fullScreenBox->setToolTip(QStringLiteral("Abrir o Goat Launcher em tela cheia também nas próximas vezes."));
    fullScreenBox->setChecked(openFullScreen);
    connect(fullScreenBox, &QCheckBox::toggled, this, [this](bool enabled) {
        openFullScreen = enabled;
        QSettings(QStringLiteral("Goat"), QStringLiteral("Launcher")).setValue(QStringLiteral("launcher/fullScreen"), enabled);
        if (enabled)
            showFullScreen();
        else
            showNormal();
    });
    layout->addWidget(fullScreenBox);

    auto *btnRow = new QHBoxLayout();
    auto *resetBtn = new QPushButton(QStringLiteral("🗑  Resetar dados locais"), &dlg);
    resetBtn->setObjectName("dangerBtn");
    resetBtn->setCursor(Qt::PointingHandCursor);
    connect(resetBtn, &QPushButton::clicked, this, [this, &dlg]() {
        const bool confirm = GoatUi::showThemedConfirm(
            &dlg, QStringLiteral("Confirmar reset"),
            QStringLiteral("Apagar modpacks customizados, usuários salvos e dados locais?"),
            QStringLiteral("Apagar dados"), QStringLiteral("Manter"));
        if (confirm) {
            dlg.accept();
            handleResetData();
        }
    });
    btnRow->addWidget(resetBtn);
    btnRow->addStretch();

    auto *okBtn = new QPushButton(QStringLiteral("Concluir"), &dlg);
    okBtn->setObjectName("saveBtn");
    okBtn->setCursor(Qt::PointingHandCursor);
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    btnRow->addWidget(okBtn);

    layout->addLayout(btnRow);
    dlg.exec();
}

void LoginWindow::openProfilesDialog() {
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Perfis Salvos | Goat Launcher"));
    dlg.setWindowIcon(QIcon(":/images/logo.png"));
    dlg.setModal(true);
    dlg.setFixedWidth(380);
    dlg.setStyleSheet(R"(
        QDialog {
            background-color: #090e26;
            border: 1.5px solid #22d3ee;
            border-radius: 16px;
            color: #f8fafc;
            font-family: "Segoe UI", "Inter", sans-serif;
        }
        QPushButton#profileItem {
            background-color: rgba(15, 23, 52, 0.85);
            color: #ffffff;
            border: 1px solid rgba(139, 92, 246, 0.5);
            border-radius: 10px;
            padding: 10px 14px;
            font-size: 13px;
            font-weight: 700;
            text-align: left;
        }
        QPushButton#profileItem:hover {
            border-color: #22d3ee;
            background-color: rgba(14, 116, 144, 0.35);
        }
    )");

    auto *layout = new QVBoxLayout(&dlg);
    layout->setContentsMargins(22, 20, 22, 20);
    layout->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("👤  Perfis Salvos"), &dlg);
    title->setStyleSheet("color: #22d3ee; font-size: 17px; font-weight: 800;");
    layout->addWidget(title);

    const QStringList users = loadSavedUsersFromJson();
    if (users.isEmpty()) {
        auto *empty = new QLabel(QStringLiteral("Nenhum perfil salvo ainda. Entre com um nome de usuário para salvá-lo."), &dlg);
        empty->setStyleSheet("color: #94a3b8; font-size: 12px;");
        empty->setWordWrap(true);
        layout->addWidget(empty);
    } else {
        for (const QString &user : users) {
            auto *btn = new QPushButton(QStringLiteral("👤  %1").arg(user), &dlg);
            btn->setObjectName("profileItem");
            btn->setCursor(Qt::PointingHandCursor);
            connect(btn, &QPushButton::clicked, this, [this, &dlg, user]() {
                usernameLineEdit->setText(user);
                dlg.accept();
                handleLogin();
            });
            layout->addWidget(btn);
        }
    }

    auto *closeBtn = new QPushButton(QStringLiteral("Fechar"), &dlg);
    closeBtn->setStyleSheet("background-color: rgba(20, 18, 54, 0.9); color: #e2e8f0; border: 1px solid #7c3aed; border-radius: 9px; padding: 8px 14px; font-weight: 700;");
    closeBtn->setCursor(Qt::PointingHandCursor);
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    layout->addWidget(closeBtn);

    dlg.exec();
}

void LoginWindow::handleLogin() {
    const QString username = usernameLineEdit->text().trimmed();
    if (username.isEmpty()) {
        statusLabel->setText(QStringLiteral("⚠ Informe seu nome de usuário para continuar."));
        usernameLineEdit->setFocus();
        return;
    }

    if (username.length() < 3) {
        statusLabel->setText(QStringLiteral("⚠ O nome deve ter pelo menos 3 caracteres."));
        usernameLineEdit->setFocus();
        return;
    }

    statusLabel->clear();
    currentUsername = username;

    if (rememberUsername)
        saveUserToJson(username);

    headerUserName->setText(username);
    updateHeaderAvatar();
    fetchPlayerAvatar(username);
    refreshModpacksList();

    switchDashboardTab(0);
    pages->setCurrentIndex(1);
    update();
}

void LoginWindow::returnToLogin() {
    pages->setCurrentIndex(0);
    usernameLineEdit->setFocus();
    update();
}

void LoginWindow::handleResetData() {
    bool cleared = true;
    const QStringList dataFiles = {"usuarios.json", "skins.json", "modpacks.json", "hospital_records.json"};
    for (const QString &fileName : dataFiles) {
        for (const QString &path : getDataStorePaths(fileName))
            cleared = writeEmptyJsonArray(path) && cleared;
    }

    const QString localDataPath = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("modpacks_data"));
    QDir localData(localDataPath);
    if (localData.exists() && !localData.removeRecursively())
        cleared = false;

    currentUsername.clear();
    currentAvatarPix = QPixmap();
    usernameLineEdit->clear();
    QSettings(QStringLiteral("Goat"), QStringLiteral("Launcher")).remove(QStringLiteral("launcher/lastUser"));
    statusLabel->setText(cleared ? QStringLiteral("Dados locais apagados.") : QStringLiteral("Não foi possível apagar todos os dados."));
    pages->setCurrentIndex(0);
    usernameLineEdit->setFocus();
    update();

    if (!cleared)
        GoatUi::showThemedMessage(this, QStringLiteral("Reset incompleto"), QStringLiteral("Alguns arquivos locais não puderam ser apagados."));
}

void LoginWindow::handleOpenCreateModpack() {
    CreateModpackDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        Modpack newPack = dlg.getCreatedModpack();
        if (!ModpackManager::saveModpack(newPack)) {
            GoatUi::showThemedMessage(this, QStringLiteral("Não foi possível criar o modpack"),
                                      QStringLiteral("O launcher não conseguiu salvar o modpack e criar a pasta da instância em AppData."));
            return;
        }
        refreshModpacksList();
    }
}

void LoginWindow::handlePlayModpack(const Modpack &pack) {
    if (minecraftLaunchInProgress) {
        if (pack.id == activeMinecraftPackId && activeMinecraftLauncher) {
            MinecraftLauncher *launcher = activeMinecraftLauncher.data();
            QMetaObject::invokeMethod(launcher, [launcher]() {
                launcher->stop();
            }, Qt::QueuedConnection);
        }
        return;
    }

    minecraftLaunchInProgress = true;
    minecraftGameStarted = false;
    activeMinecraftPackId = pack.id;
    activeProgressMessage = QStringLiteral("Preparando o Minecraft...");
    activeProgressPercent = 0;
    if (footerStatusLabel)
        footerStatusLabel->setText(QStringLiteral("Iniciando %1...").arg(pack.name));

    auto *launcher = new MinecraftLauncher();
    launcher->moveToThread(minecraftWorkerThread);
    activeMinecraftLauncher = launcher;
    updateMinecraftControls();

    connect(launcher, &MinecraftLauncher::progressChanged, this,
            [this, launcher](const QString &message, int percent) {
                if (activeMinecraftLauncher != launcher)
                    return;
                activeProgressMessage = message;
                activeProgressPercent = percent;
                updateMinecraftControls();
            });
    connect(launcher, &MinecraftLauncher::launchStarted, this, [this, launcher]() {
        if (activeMinecraftLauncher != launcher)
            return;
        minecraftGameStarted = true;
        activeProgressMessage = QStringLiteral("Minecraft em execução");
        activeProgressPercent = 100;
        updateMinecraftControls();
        if (footerStatusLabel)
            footerStatusLabel->setText(QStringLiteral("Minecraft em execução. Clique em Stop para encerrar."));
    });
    connect(launcher, &MinecraftLauncher::failed, this, [this, launcher](const QString &message) {
        if (activeMinecraftLauncher != launcher)
            return;
        resetMinecraftState(launcher);
        if (footerStatusLabel)
            footerStatusLabel->setText(QStringLiteral("Pronto para jogar!"));
        launcher->deleteLater();
        GoatUi::showThemedMessage(this, QStringLiteral("Não foi possível iniciar o Minecraft"), message);
    });
    connect(launcher, &MinecraftLauncher::stopped, this, [this, launcher]() {
        if (activeMinecraftLauncher != launcher)
            return;
        resetMinecraftState(launcher);
        if (footerStatusLabel)
            footerStatusLabel->setText(QStringLiteral("Minecraft encerrado."));
        launcher->deleteLater();
    });
    connect(launcher, &MinecraftLauncher::gameFinished, this, [this, launcher]() {
        if (activeMinecraftLauncher != launcher)
            return;
        resetMinecraftState(launcher);
        if (footerStatusLabel)
            footerStatusLabel->setText(QStringLiteral("Pronto para jogar!"));
        launcher->deleteLater();
    });
    const QString username = currentUsername;
    const int memoryGb = selectedMemoryGb;
    QMetaObject::invokeMethod(launcher, [launcher, pack, username, memoryGb]() {
        launcher->start(pack, username, memoryGb);
    }, Qt::QueuedConnection);
}

void LoginWindow::resetMinecraftState(MinecraftLauncher *launcher) {
    if (activeMinecraftLauncher != launcher)
        return;
    activeMinecraftLauncher = nullptr;
    activeMinecraftPackId.clear();
    activeProgressMessage.clear();
    activeProgressPercent = 0;
    minecraftGameStarted = false;
    minecraftLaunchInProgress = false;
    updateMinecraftControls();
}

void LoginWindow::updateMinecraftControls() {
    const auto cards = findChildren<ModpackCard *>();
    for (ModpackCard *card : cards) {
        const bool isTarget = minecraftLaunchInProgress && card->getModpack().id == activeMinecraftPackId;
        ModpackCard::LaunchPhase phase = ModpackCard::LaunchPhase::Idle;
        if (isTarget) {
            phase = minecraftGameStarted ? ModpackCard::LaunchPhase::Running
                                         : ModpackCard::LaunchPhase::Preparing;
        }
        card->setLaunchPhase(phase, minecraftLaunchInProgress, activeProgressMessage, activeProgressPercent);
    }

    const bool detailIsTarget = minecraftLaunchInProgress && inspectedModpack.id == activeMinecraftPackId;
    if (detailProgressWidget) {
        detailProgressWidget->setVisible(detailIsTarget);
        if (detailIsTarget) {
            const int pct = minecraftGameStarted ? 100 : qBound(0, activeProgressPercent, 100);
            const QString msg = minecraftGameStarted
                ? QStringLiteral("🎮  Minecraft em execução")
                : QStringLiteral("⬇  %1").arg(activeProgressMessage.isEmpty() ? QStringLiteral("Baixando...") : activeProgressMessage);
            if (detailProgressStatusLabel)
                detailProgressStatusLabel->setText(msg);
            if (detailProgressPercentLabel)
                detailProgressPercentLabel->setText(QStringLiteral("%1%").arg(pct));
            if (detailProgressBar)
                detailProgressBar->setValue(pct);
        }
    }

    if (detailPlayBtn) {
        if (detailIsTarget && minecraftGameStarted) {
            detailPlayBtn->setText(QStringLiteral("⏹  Stop"));
            detailPlayBtn->setObjectName("stopBtn");
            detailPlayBtn->setEnabled(true);
        } else if (detailIsTarget) {
            detailPlayBtn->setText(QStringLiteral("⏹  Cancelar"));
            detailPlayBtn->setObjectName("cancelPlayBtn");
            detailPlayBtn->setEnabled(true);
        } else {
            detailPlayBtn->setText(QStringLiteral("▶  Jogar"));
            detailPlayBtn->setObjectName("enterBtn");
            detailPlayBtn->setEnabled(!minecraftLaunchInProgress);
        }
        detailPlayBtn->style()->unpolish(detailPlayBtn);
        detailPlayBtn->style()->polish(detailPlayBtn);
    }
}

void LoginWindow::handleDeleteModpack(const QString &packId) {
    const bool reply = GoatUi::showThemedConfirm(
        this, QStringLiteral("Excluir Modpack"),
        QStringLiteral("Tem certeza que deseja excluir este modpack e apagar os arquivos da instância em AppData? Esta ação não pode ser desfeita."),
        QStringLiteral("Excluir"), QStringLiteral("Manter"));

    if (reply) {
        if (!ModpackManager::deleteModpack(packId)) {
            GoatUi::showThemedMessage(this, QStringLiteral("Não foi possível excluir o modpack"),
                                      QStringLiteral("O launcher não conseguiu apagar a pasta da instância ou atualizar a lista de modpacks."));
        }
        refreshModpacksList();
    }
}

void LoginWindow::refreshModpacksList() {
    QLayoutItem *child;
    while ((child = modpackListLayout->takeAt(0)) != nullptr) {
        if (child->widget())
            child->widget()->deleteLater();
        delete child;
    }

    const QVector<Modpack> packs = ModpackManager::loadModpacks();
    modpackCountLabel->setText(QStringLiteral("(%1 %2)")
                                   .arg(packs.size())
                                   .arg(packs.size() == 1 ? QStringLiteral("instância") : QStringLiteral("instâncias")));

    for (const Modpack &pack : packs) {
        auto *card = new ModpackCard(pack, modpackListWidget);
        connect(card, &ModpackCard::playRequested, this, &LoginWindow::handlePlayModpack);
        connect(card, &ModpackCard::deleteRequested, this, &LoginWindow::handleDeleteModpack);
        connect(card, &ModpackCard::detailsRequested, this, &LoginWindow::openModpackDetails);
        modpackListLayout->addWidget(card);
    }
    updateMinecraftControls();
}

void LoginWindow::fetchPlayerAvatar(const QString &username) {
    const QString url = QStringLiteral("https://minotar.net/helm/%1/64.png").arg(username);
    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    networkManager->get(request);
}

void LoginWindow::onAvatarDownloaded(QNetworkReply *reply) {
    if (reply->error() == QNetworkReply::NoError) {
        QPixmap headPixmap;
        if (headPixmap.loadFromData(reply->readAll())) {
            currentAvatarPix = headPixmap;
            if (SkinManager::getProfileDefaultSkin().id.isEmpty())
                headerUserAvatar->setPixmap(createCircularPixmap(headPixmap, 28));
        }
    }
    reply->deleteLater();
}

void LoginWindow::updateHeaderAvatar() {
    const Skin profileSkin = SkinManager::getProfileDefaultSkin();
    if (!profileSkin.id.isEmpty()) {
        const QPixmap skinHead = SkinManager::extractHeadPreview(profileSkin.skinImagePath, 64);
        if (!skinHead.isNull()) {
            headerUserAvatar->setPixmap(createCircularPixmap(skinHead, 28));
            return;
        }
    }
    if (!currentAvatarPix.isNull())
        headerUserAvatar->setPixmap(createCircularPixmap(currentAvatarPix, 28));
    else if (!logoPixmap.isNull())
        headerUserAvatar->setPixmap(createCircularPixmap(logoPixmap, 28));
}

QPixmap LoginWindow::createCircularPixmap(const QPixmap &src, int size, int borderWidth, const QColor &borderColor) {
    QPixmap result(size, size);
    result.fill(Qt::transparent);

    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    QPainterPath clipPath;
    clipPath.addEllipse(borderWidth, borderWidth, size - 2 * borderWidth, size - 2 * borderWidth);

    painter.save();
    painter.setClipPath(clipPath);
    painter.drawPixmap(borderWidth, borderWidth, size - 2 * borderWidth, size - 2 * borderWidth,
                       src.scaled(size - 2 * borderWidth, size - 2 * borderWidth, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
    painter.restore();

    painter.setPen(QPen(borderColor, borderWidth));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(borderWidth / 2, borderWidth / 2, size - borderWidth, size - borderWidth);

    return result;
}

QPixmap LoginWindow::createRoundedPixmap(const QPixmap &src, int w, int h, int radius) {
    QPixmap result(w, h);
    result.fill(Qt::transparent);

    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    QPainterPath path;
    path.addRoundedRect(0, 0, w, h, radius, radius);
    painter.setClipPath(path);

    const QPixmap scaled = src.scaled(w, h, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    painter.drawPixmap((w - scaled.width()) / 2, (h - scaled.height()) / 2, scaled);
    return result;
}

QPixmap LoginWindow::renderDiscordIcon(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);

    QRadialGradient ring(size * 0.5, size * 0.5, size * 0.5);
    ring.setColorAt(0.0, QColor(124, 58, 237));
    ring.setColorAt(0.75, QColor(139, 92, 246));
    ring.setColorAt(1.0, QColor(167, 139, 250));
    p.setPen(QPen(QColor(221, 214, 254, 180), 1.5));
    p.setBrush(ring);
    p.drawEllipse(2, 2, size - 4, size - 4);

    // Emblema estilizado do controle Discord
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255));
    const qreal cx = size * 0.5;
    const qreal cy = size * 0.52;
    const qreal w = size * 0.54;
    const qreal h = size * 0.38;
    p.drawRoundedRect(QRectF(cx - w * 0.5, cy - h * 0.5, w, h), h * 0.42, h * 0.42);

    p.setBrush(QColor(124, 58, 237));
    p.drawEllipse(QPointF(cx - w * 0.19, cy), size * 0.065, size * 0.08);
    p.drawEllipse(QPointF(cx + w * 0.19, cy), size * 0.065, size * 0.08);

    return pix;
}

QPixmap LoginWindow::renderEnchantedBookIcon(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);

    const qreal cx = size * 0.5;
    const qreal cy = size * 0.52;

    // Aura roxa/azul
    QRadialGradient aura(cx, cy, size * 0.48);
    aura.setColorAt(0.0, QColor(168, 85, 247, 140));
    aura.setColorAt(0.6, QColor(59, 130, 246, 55));
    aura.setColorAt(1.0, QColor(0, 0, 0, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(aura);
    p.drawEllipse(QPointF(cx, cy), size * 0.48, size * 0.48);

    p.save();
    p.translate(cx, cy);
    p.rotate(-14);

    // Capa inferior
    p.setBrush(QColor(88, 28, 135));
    p.setPen(QPen(QColor(192, 132, 252), 2));
    p.drawRoundedRect(QRectF(-28, -22, 56, 46), 6, 6);

    // Páginas brancas/lilás
    p.setBrush(QColor(226, 232, 240));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(-22, -16, 46, 36), 4, 4);

    // Capa superior encantada
    QLinearGradient coverGrad(-26, -26, 26, 20);
    coverGrad.setColorAt(0.0, QColor(147, 51, 234));
    coverGrad.setColorAt(1.0, QColor(79, 70, 229));
    p.setBrush(coverGrad);
    p.setPen(QPen(QColor(216, 180, 254), 2));
    p.drawRoundedRect(QRectF(-26, -26, 52, 42), 6, 6);

    // Fita dourada
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(251, 191, 36));
    p.drawRect(QRectF(-3, -25, 6, 40));
    p.drawRect(QRectF(-25, -6, 50, 5));
    p.restore();

    // Estrelinhas mágicas ao redor
    const QPointF sparks[] = {
        QPointF(size * 0.2, size * 0.24),
        QPointF(size * 0.82, size * 0.28),
        QPointF(size * 0.78, size * 0.76),
        QPointF(size * 0.24, size * 0.78)
    };
    for (const QPointF &sp : sparks) {
        p.setPen(QPen(QColor(103, 232, 249), 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(sp - QPointF(4, 0), sp + QPointF(4, 0));
        p.drawLine(sp - QPointF(0, 4), sp + QPointF(0, 4));
    }

    return pix;
}

void LoginWindow::saveUserToJson(const QString &username) {
    const QString filePath = getUsuariosJsonPath();
    QJsonArray usersArray;
    QFile loadFile(filePath);
    if (loadFile.exists() && loadFile.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(loadFile.readAll());
        if (doc.isArray())
            usersArray = doc.array();
        loadFile.close();
    }

    const QString normalizedUsername = username.trimmed();
    QJsonArray uniqueUsers;
    for (const auto &value : usersArray) {
        const QJsonObject userObj = value.toObject();
        if (userObj.value(QStringLiteral("username")).toString().compare(normalizedUsername, Qt::CaseInsensitive) != 0)
            uniqueUsers.append(userObj);
    }

    QJsonObject activeUserObj;
    activeUserObj[QStringLiteral("username")] = normalizedUsername;
    activeUserObj[QStringLiteral("login_time")] = QDateTime::currentDateTime().toString(Qt::ISODate);
    uniqueUsers.append(activeUserObj);

    QFile saveFile(filePath);
    if (saveFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        saveFile.write(QJsonDocument(uniqueUsers).toJson(QJsonDocument::Indented));
        saveFile.close();
    }

    QSettings(QStringLiteral("Goat"), QStringLiteral("Launcher")).setValue(QStringLiteral("launcher/lastUser"), normalizedUsername);
}

QStringList LoginWindow::loadSavedUsersFromJson() const {
    QStringList users;
    QFile loadFile(getUsuariosJsonPath());
    if (loadFile.exists() && loadFile.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(loadFile.readAll());
        loadFile.close();
        if (doc.isArray()) {
            for (const auto &val : doc.array()) {
                const QString name = val.toObject().value(QStringLiteral("username")).toString().trimmed();
                if (!name.isEmpty() && !users.contains(name, Qt::CaseInsensitive))
                    users.append(name);
            }
        }
    }
    return users;
}

QString LoginWindow::loadLastUserFromJson() const {
    const QString savedActive = QSettings(QStringLiteral("Goat"), QStringLiteral("Launcher"))
                                    .value(QStringLiteral("launcher/lastUser"))
                                    .toString()
                                    .trimmed();
    const QStringList users = loadSavedUsersFromJson();
    if (!savedActive.isEmpty() && users.contains(savedActive, Qt::CaseInsensitive))
        return savedActive;
    return users.isEmpty() ? QString() : users.last();
}

