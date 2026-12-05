#include "ModpackCard.h"

#include <QFile>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

ModpackCard::ModpackCard(const Modpack &pack, QWidget *parent)
    : QWidget(parent), m_pack(pack) {
    setMinimumHeight(114);
    setMaximumHeight(122);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);

    setupUi();
    applyTheme();
}

void ModpackCard::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        emit detailsRequested(m_pack);
    }
    QWidget::mousePressEvent(event);
}

void ModpackCard::setupUi() {
    auto *cardLayout = new QVBoxLayout(this);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(0);

    m_inner = new QWidget(this);
    m_inner->setObjectName("cardInner");
    auto *innerLayout = new QHBoxLayout(m_inner);
    innerLayout->setContentsMargins(12, 11, 16, 11);
    innerLayout->setSpacing(14);

    // 1. Banner da imagem (esquerda)
    QPixmap bannerPix;
    if (!m_pack.imagePath.isEmpty() && QFile::exists(m_pack.imagePath)) {
        bannerPix.load(m_pack.imagePath);
    }
    if (bannerPix.isNull()) {
        bannerPix.load(":/images/default_modpack.png");
    }

    auto *bannerLabel = new QLabel(m_inner);
    bannerLabel->setFixedSize(166, 90);
    bannerLabel->setPixmap(createRoundedBanner(bannerPix, 166, 90, 10));
    innerLayout->addWidget(bannerLabel, 0, Qt::AlignVCenter);

    // 2. Informações centrais (Título, Descrição, Chips OU Barra de Progresso)
    auto *infoLayout = new QVBoxLayout();
    infoLayout->setContentsMargins(0, 2, 0, 2);
    infoLayout->setSpacing(4);

    auto *titleLabel = new QLabel(m_pack.name, m_inner);
    titleLabel->setObjectName("cardTitle");
    infoLayout->addWidget(titleLabel);

    QString descText = m_pack.description.trimmed();
    if (descText.isEmpty()) {
        descText = QStringLiteral("Instância independente do Minecraft.");
    }
    auto *descLabel = new QLabel(descText, m_inner);
    descLabel->setObjectName("cardDesc");
    descLabel->setWordWrap(true);
    descLabel->setMaximumHeight(32);
    infoLayout->addWidget(descLabel);

    infoLayout->addStretch();

    // Container padrão de chips
    m_metaContainer = new QWidget(m_inner);
    m_metaContainer->setStyleSheet("background: transparent;");
    auto *metaLayout = new QHBoxLayout(m_metaContainer);
    metaLayout->setContentsMargins(0, 2, 0, 0);
    metaLayout->setSpacing(8);

    const QString versionText = m_pack.gameVersion.isEmpty() ? QStringLiteral("1.21.4") : m_pack.gameVersion;
    auto *versionChip = new QLabel(QStringLiteral("🧊 Versão: %1").arg(versionText), m_metaContainer);
    versionChip->setObjectName("cardVersionChip");
    metaLayout->addWidget(versionChip);

    const QString loaderText = m_pack.modLoader.isEmpty() ? QStringLiteral("Fabric") : m_pack.modLoader;
    auto *loaderChip = new QLabel(QStringLiteral("🏷 %1").arg(loaderText), m_metaContainer);
    if (loaderText.compare(QStringLiteral("Forge"), Qt::CaseInsensitive) == 0) {
        loaderChip->setObjectName("cardLoaderForge");
    } else if (loaderText.compare(QStringLiteral("Vanilla"), Qt::CaseInsensitive) == 0) {
        loaderChip->setObjectName("cardLoaderVanilla");
    } else {
        loaderChip->setObjectName("cardLoaderFabric");
    }
    metaLayout->addWidget(loaderChip);

    auto *typeChip = new QLabel(m_pack.isOfficial ? QStringLiteral("⭐ Oficial") : QStringLiteral("🎮 Modpack"), m_metaContainer);
    typeChip->setObjectName(m_pack.isOfficial ? "cardOfficialChip" : "cardModpackChip");
    metaLayout->addWidget(typeChip);

    metaLayout->addStretch();
    infoLayout->addWidget(m_metaContainer);

    // Container inline de progresso (estilo verde neon dentro do card)
    m_progressContainer = new QWidget(m_inner);
    m_progressContainer->setStyleSheet("background: transparent;");
    m_progressContainer->setVisible(false);
    auto *progLayout = new QVBoxLayout(m_progressContainer);
    progLayout->setContentsMargins(0, 2, 0, 0);
    progLayout->setSpacing(5);

    auto *progHeader = new QHBoxLayout();
    progHeader->setContentsMargins(0, 0, 0, 0);
    progHeader->setSpacing(8);

    m_progressStatusLabel = new QLabel(QStringLiteral("⬇  Preparando..."), m_progressContainer);
    m_progressStatusLabel->setObjectName("cardProgressStatus");
    progHeader->addWidget(m_progressStatusLabel, 1);

    m_progressPercentLabel = new QLabel(QStringLiteral("0%"), m_progressContainer);
    m_progressPercentLabel->setObjectName("cardProgressPercent");
    m_progressPercentLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    progHeader->addWidget(m_progressPercentLabel);

    progLayout->addLayout(progHeader);

    m_progressBar = new QProgressBar(m_progressContainer);
    m_progressBar->setObjectName("cardProgressBar");
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_progressBar->setTextVisible(false);
    m_progressBar->setFixedHeight(8);
    progLayout->addWidget(m_progressBar);

    infoLayout->addWidget(m_progressContainer);
    innerLayout->addLayout(infoLayout, 1);

    // 3. Ações à direita (Botão Jogar / Cancelar / Stop + Excluir opcional)
    auto *actionLayout = new QHBoxLayout();
    actionLayout->setSpacing(8);

    m_playButton = new QPushButton(QStringLiteral("▶  Jogar"), m_inner);
    m_playButton->setObjectName("cardPlayBtn");
    m_playButton->setCursor(Qt::PointingHandCursor);
    m_playButton->setFixedSize(128, 42);
    connect(m_playButton, &QPushButton::clicked, this, [this]() {
        emit playRequested(m_pack);
    });
    actionLayout->addWidget(m_playButton);

    if (!m_pack.isOfficial) {
        m_deleteButton = new QPushButton(QStringLiteral("🗑"), m_inner);
        m_deleteButton->setObjectName("cardDeleteBtn");
        m_deleteButton->setToolTip(QStringLiteral("Excluir modpack"));
        m_deleteButton->setCursor(Qt::PointingHandCursor);
        m_deleteButton->setFixedSize(38, 42);
        connect(m_deleteButton, &QPushButton::clicked, this, [this]() {
            emit deleteRequested(m_pack.id);
        });
        actionLayout->addWidget(m_deleteButton);
    }

    innerLayout->addLayout(actionLayout, 0);
    cardLayout->addWidget(m_inner);

    m_shadow = new QGraphicsDropShadowEffect(this);
    m_shadow->setBlurRadius(18);
    m_shadow->setColor(QColor(0, 180, 255, 55));
    m_shadow->setOffset(0, 2);
    setGraphicsEffect(m_shadow);
}

void ModpackCard::setLaunchPhase(LaunchPhase phase, bool launcherBusy, const QString &message, int percent) {
    const bool isActive = (phase != LaunchPhase::Idle);

    if (m_inner) {
        m_inner->setObjectName(isActive ? QStringLiteral("cardInnerActive") : QStringLiteral("cardInner"));
        m_inner->style()->unpolish(m_inner);
        m_inner->style()->polish(m_inner);
    }
    if (m_shadow) {
        m_shadow->setColor(isActive ? QColor(34, 197, 94, 115) : QColor(0, 180, 255, 55));
        m_shadow->setBlurRadius(isActive ? 22 : 18);
    }

    if (m_metaContainer)
        m_metaContainer->setVisible(!isActive);
    if (m_progressContainer)
        m_progressContainer->setVisible(isActive);

    if (isActive) {
        const int clamped = qBound(0, percent, 100);
        if (phase == LaunchPhase::Running) {
            if (m_progressStatusLabel)
                m_progressStatusLabel->setText(QStringLiteral("🎮  Minecraft em execução"));
            if (m_progressPercentLabel)
                m_progressPercentLabel->setText(QStringLiteral("100%"));
            if (m_progressBar)
                m_progressBar->setValue(100);
        } else {
            const QString statusText = message.isEmpty() ? QStringLiteral("Baixando...") : message;
            if (m_progressStatusLabel)
                m_progressStatusLabel->setText(QStringLiteral("⬇  %1").arg(statusText));
            if (m_progressPercentLabel)
                m_progressPercentLabel->setText(QStringLiteral("%1%").arg(clamped));
            if (m_progressBar)
                m_progressBar->setValue(clamped);
        }
    }

    if (m_playButton) {
        if (phase == LaunchPhase::Running) {
            m_playButton->setText(QStringLiteral("⏹  Stop"));
            m_playButton->setObjectName("cardStopBtn");
            m_playButton->setEnabled(true);
        } else if (phase == LaunchPhase::Preparing) {
            m_playButton->setText(QStringLiteral("⏹  Cancelar"));
            m_playButton->setObjectName("cardCancelBtn");
            m_playButton->setEnabled(true);
        } else {
            m_playButton->setText(QStringLiteral("▶  Jogar"));
            m_playButton->setObjectName("cardPlayBtn");
            m_playButton->setEnabled(!launcherBusy);
        }
        m_playButton->style()->unpolish(m_playButton);
        m_playButton->style()->polish(m_playButton);
    }

    if (m_deleteButton)
        m_deleteButton->setEnabled(!isActive);
}

void ModpackCard::applyTheme() {
    setStyleSheet(R"(
        QWidget#cardInner {
            background-color: rgba(10, 16, 38, 0.84);
            border: 1.5px solid rgba(34, 211, 238, 0.55);
            border-radius: 14px;
        }
        QWidget#cardInner:hover {
            border: 1.5px solid #22d3ee;
            background-color: rgba(14, 22, 52, 0.92);
        }
        QWidget#cardInnerActive {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 rgba(8, 48, 26, 0.92), stop:1 rgba(10, 72, 36, 0.9));
            border: 1.8px solid #22c55e;
            border-radius: 14px;
        }
        QLabel#cardTitle {
            color: #ffffff;
            font-size: 16px;
            font-weight: 700;
        }
        QLabel#cardDesc {
            color: #cbd5e1;
            font-size: 12px;
        }
        QLabel#cardProgressStatus {
            color: #ecfdf5;
            font-size: 12px;
            font-weight: 700;
        }
        QLabel#cardProgressPercent {
            color: #ffffff;
            font-size: 13px;
            font-weight: 800;
        }
        QProgressBar#cardProgressBar {
            background-color: rgba(4, 20, 12, 0.9);
            border: 1px solid rgba(74, 222, 128, 0.35);
            border-radius: 4px;
        }
        QProgressBar#cardProgressBar::chunk {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #16a34a, stop:1 #4ade80);
            border-radius: 3px;
        }
        QLabel#cardVersionChip {
            color: #bae6fd;
            font-size: 11px;
            font-weight: 600;
            padding: 2px 6px 2px 0px;
        }
        QLabel#cardLoaderFabric {
            background-color: rgba(147, 51, 234, 0.28);
            color: #e9d5ff;
            border: 1px solid rgba(168, 85, 247, 0.65);
            border-radius: 8px;
            padding: 2px 10px;
            font-size: 11px;
            font-weight: 700;
        }
        QLabel#cardLoaderForge {
            background-color: rgba(217, 119, 6, 0.25);
            color: #fde68a;
            border: 1px solid rgba(245, 158, 11, 0.65);
            border-radius: 8px;
            padding: 2px 10px;
            font-size: 11px;
            font-weight: 700;
        }
        QLabel#cardLoaderVanilla {
            background-color: rgba(22, 163, 74, 0.25);
            color: #bbf7d0;
            border: 1px solid rgba(34, 197, 94, 0.65);
            border-radius: 8px;
            padding: 2px 10px;
            font-size: 11px;
            font-weight: 700;
        }
        QLabel#cardModpackChip {
            background-color: rgba(99, 102, 241, 0.24);
            color: #c7d2fe;
            border: 1px solid rgba(129, 140, 248, 0.6);
            border-radius: 8px;
            padding: 2px 10px;
            font-size: 11px;
            font-weight: 700;
        }
        QLabel#cardOfficialChip {
            background-color: rgba(245, 158, 11, 0.22);
            color: #fde047;
            border: 1px solid rgba(251, 191, 36, 0.7);
            border-radius: 8px;
            padding: 2px 10px;
            font-size: 11px;
            font-weight: 700;
        }
        QPushButton#cardPlayBtn {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #0b1c3c, stop:0.5 #0e3a5f, stop:1 #0b2447);
            color: #ffffff;
            border: 1.5px solid #22d3ee;
            border-radius: 10px;
            font-size: 14px;
            font-weight: 700;
        }
        QPushButton#cardPlayBtn:hover {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #0e7490, stop:1 #06b6d4);
            border: 1.5px solid #67e8f9;
        }
        QPushButton#cardPlayBtn:pressed {
            background: #083344;
        }
        QPushButton#cardPlayBtn:disabled {
            background-color: rgba(15, 23, 42, 0.6);
            color: rgba(148, 163, 184, 0.55);
            border-color: rgba(34, 211, 238, 0.25);
        }
        QPushButton#cardCancelBtn {
            background-color: rgba(8, 28, 22, 0.88);
            color: #ffffff;
            border: 1.5px solid rgba(226, 232, 240, 0.5);
            border-radius: 10px;
            font-size: 13px;
            font-weight: 700;
        }
        QPushButton#cardCancelBtn:hover {
            background-color: rgba(20, 56, 40, 0.95);
            border-color: #86efac;
        }
        QPushButton#cardStopBtn {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #7f1d1d, stop:1 #991b1b);
            color: #ffffff;
            border: 1.5px solid #f87171;
            border-radius: 10px;
            font-size: 14px;
            font-weight: 800;
        }
        QPushButton#cardStopBtn:hover {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #dc2626, stop:1 #ef4444);
            border-color: #fca5a5;
        }
        QPushButton#cardDeleteBtn {
            background-color: rgba(239, 68, 68, 0.14);
            color: #fca5a5;
            border: 1px solid rgba(239, 68, 68, 0.45);
            border-radius: 10px;
            font-size: 14px;
        }
        QPushButton#cardDeleteBtn:hover {
            background-color: rgba(239, 68, 68, 0.36);
            border-color: #f87171;
            color: #ffffff;
        }
        QPushButton#cardDeleteBtn:disabled {
            opacity: 0.4;
            color: rgba(252, 165, 165, 0.35);
            border-color: rgba(239, 68, 68, 0.2);
        }
    )");
}

QPixmap ModpackCard::createRoundedBanner(const QPixmap &src, int w, int h, int radius) {
    QPixmap result(w, h);
    result.fill(Qt::transparent);

    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    QPainterPath path;
    path.addRoundedRect(0, 0, w, h, radius, radius);
    painter.setClipPath(path);

    QPixmap scaled = src.scaled(w, h, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    int x = (w - scaled.width()) / 2;
    int y = (h - scaled.height()) / 2;
    painter.drawPixmap(x, y, scaled);

    if (m_pack.isOfficial) {
        painter.setClipping(false);
        QRect badgeRect(w - 64, 6, 58, 18);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(245, 158, 11, 230));
        painter.drawRoundedRect(badgeRect, 5, 5);

        painter.setPen(QColor(15, 23, 42));
        QFont f = painter.font();
        f.setPointSize(7);
        f.setBold(true);
        painter.setFont(f);
        painter.drawText(badgeRect, Qt::AlignCenter, QStringLiteral("★ OFICIAL"));
    }

    return result;
}
