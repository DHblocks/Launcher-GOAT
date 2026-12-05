#include "SkinCard.h"
#include "SkinViewer3D.h"

#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

SkinCard::SkinCard(const Skin &skin, QWidget *parent)
    : QWidget(parent), m_skin(skin) {
    setFixedWidth(240);
    setFixedHeight(350);
    setCursor(Qt::PointingHandCursor);

    setupUi();
    applyTheme();
}

void SkinCard::setupUi() {
    auto *cardLayout = new QVBoxLayout(this);
    cardLayout->setContentsMargins(0, 0, 0, 0);

    auto *inner = new QWidget(this);
    inner->setObjectName(m_skin.isFavorite ? "cardInnerFavorite" : "cardInner");
    auto *innerLayout = new QVBoxLayout(inner);
    innerLayout->setContentsMargins(14, 12, 14, 14);
    innerLayout->setSpacing(8);

    // Top Bar do Card: Raça (esquerda) e Estrela de Favorito (direita)
    auto *topRow = new QHBoxLayout();
    topRow->setSpacing(6);

    if (!m_skin.raca.isEmpty()) {
        auto *raceChip = new QLabel(m_skin.raca, inner);
        raceChip->setObjectName("raceChip");
        topRow->addWidget(raceChip);
    } else {
        auto *genChip = new QLabel("Skin", inner);
        genChip->setObjectName("raceChip");
        topRow->addWidget(genChip);
    }

    topRow->addStretch();

    favBtn = new QPushButton(m_skin.isFavorite ? "★" : "☆", inner);
    favBtn->setObjectName(m_skin.isFavorite ? "favBtnActive" : "favBtnInactive");
    favBtn->setFixedSize(28, 28);
    favBtn->setCursor(Qt::PointingHandCursor);
    favBtn->setToolTip(m_skin.isFavorite ? "Remover dos favoritos" : "Favoritar skin");
    connect(favBtn, &QPushButton::clicked, this, &SkinCard::handleFavorite);
    topRow->addWidget(favBtn);

    innerLayout->addLayout(topRow);

    // Exibe o personagem inteiro em 3D para que a skin fique legivel no card.
    auto *viewer = new SkinViewer3D(inner);
    viewer->setFixedSize(190, 180);
    viewer->setSkinImage(m_skin.skinImagePath);
    innerLayout->addWidget(viewer, 0, Qt::AlignHCenter);

    // Nome da Skin
    auto *nameLabel = new QLabel(m_skin.name, inner);
    nameLabel->setObjectName("skinName");
    nameLabel->setAlignment(Qt::AlignCenter);
    nameLabel->setWordWrap(true);
    innerLayout->addWidget(nameLabel);

    // Descrição curta (se houver)
    if (!m_skin.description.isEmpty()) {
        auto *descLabel = new QLabel(m_skin.description, inner);
        descLabel->setObjectName("skinDesc");
        descLabel->setAlignment(Qt::AlignCenter);
        descLabel->setWordWrap(true);
        descLabel->setFixedHeight(24);
        innerLayout->addWidget(descLabel);
    } else {
        auto *dummy = new QLabel("Pronta para uso no servidor", inner);
        dummy->setObjectName("skinDesc");
        dummy->setAlignment(Qt::AlignCenter);
        dummy->setFixedHeight(24);
        innerLayout->addWidget(dummy);
    }

    innerLayout->addStretch();

    // Ações: Perfil Padrão | Copiar URL | Lixeira
    auto *actionRow = new QHBoxLayout();
    actionRow->setSpacing(6);

    // Botão "Perfil Padrão" (ícone de face)
    profileBtn = new QPushButton(m_skin.isProfileDefault ? "👤 Perfil ✔" : "👤 Perfil", inner);
    profileBtn->setObjectName(m_skin.isProfileDefault ? "profileBtnActive" : "profileBtnInactive");
    profileBtn->setCursor(Qt::PointingHandCursor);
    profileBtn->setToolTip(m_skin.isProfileDefault ? "Esta é sua skin de perfil atual" : "Usar como foto de perfil do launcher");
    connect(profileBtn, &QPushButton::clicked, this, &SkinCard::handleProfile);
    actionRow->addWidget(profileBtn, 1);

    copyBtn = new QPushButton("📋 URL", inner);
    copyBtn->setObjectName("copyBtn");
    copyBtn->setCursor(Qt::PointingHandCursor);
    connect(copyBtn, &QPushButton::clicked, this, &SkinCard::handleCopy);
    actionRow->addWidget(copyBtn, 1);

    auto *deleteBtn = new QPushButton("🗑", inner);
    deleteBtn->setObjectName("deleteBtn");
    deleteBtn->setFixedSize(30, 30);
    deleteBtn->setCursor(Qt::PointingHandCursor);
    deleteBtn->setToolTip("Excluir skin");
    connect(deleteBtn, &QPushButton::clicked, this, [this]() {
        emit deleteRequested(m_skin.id);
    });
    actionRow->addWidget(deleteBtn);

    innerLayout->addLayout(actionRow);
    cardLayout->addWidget(inner);

    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(16);
    shadow->setColor(QColor(0, 0, 0, 130));
    shadow->setOffset(0, 3);
    setGraphicsEffect(shadow);
}

void SkinCard::applyTheme() {
    setStyleSheet(R"(
        QWidget#cardInner {
            background-color: rgba(9, 18, 20, 0.88);
            border: 1.5px solid rgba(0, 229, 163, 0.32);
            border-radius: 16px;
        }
        QWidget#cardInner:hover {
            border: 1.5px solid #00e5a3;
            background-color: rgba(12, 24, 26, 0.95);
        }
        QWidget#cardInnerFavorite {
            background-color: rgba(14, 22, 22, 0.92);
            border: 1.5px solid rgba(251, 191, 36, 0.6);
            border-radius: 16px;
        }
        QWidget#cardInnerFavorite:hover {
            border: 1.5px solid #fbbf24;
            background-color: rgba(18, 28, 28, 0.98);
        }
        QLabel#raceChip {
            background-color: rgba(0, 229, 163, 0.15);
            color: #34d399;
            border: 1px solid rgba(0, 229, 163, 0.35);
            border-radius: 6px;
            padding: 2px 7px;
            font-size: 10px;
            font-weight: 700;
        }
        QPushButton#favBtnActive {
            background: transparent;
            color: #fbbf24;
            font-size: 18px;
            border: none;
        }
        QPushButton#favBtnInactive {
            background: transparent;
            color: rgba(148, 210, 189, 0.4);
            font-size: 18px;
            border: none;
        }
        QPushButton#favBtnInactive:hover {
            color: #fbbf24;
        }
        QLabel#skinName {
            color: #ffffff;
            font-size: 13px;
            font-weight: 700;
        }
        QLabel#skinDesc {
            color: #94d2bd;
            font-size: 10px;
        }
        QPushButton#copyBtn {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #059669, stop:0.55 #10b981, stop:1 #f59e0b);
            color: #ffffff;
            border: 1px solid rgba(255, 255, 255, 0.2);
            border-radius: 8px;
            padding: 6px 10px;
            font-size: 11px;
            font-weight: 800;
        }
        QPushButton#copyBtn:hover {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #10b981, stop:0.55 #34d399, stop:1 #fbbf24);
        }
        QPushButton#deleteBtn {
            background-color: rgba(239, 68, 68, 0.15);
            color: #f87171;
            border: 1px solid rgba(239, 68, 68, 0.3);
            border-radius: 8px;
            font-size: 12px;
        }
        QPushButton#deleteBtn:hover {
            background-color: rgba(239, 68, 68, 0.35);
            border-color: #ef4444;
            color: #ffffff;
        }
        QPushButton#profileBtnActive {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #b45309, stop:1 #f59e0b);
            color: #ffffff;
            border: 1px solid rgba(251, 191, 36, 0.5);
            border-radius: 8px;
            padding: 6px 8px;
            font-size: 11px;
            font-weight: 800;
        }
        QPushButton#profileBtnInactive {
            background-color: rgba(0, 229, 163, 0.10);
            color: #94d2bd;
            border: 1px solid rgba(0, 229, 163, 0.25);
            border-radius: 8px;
            padding: 6px 8px;
            font-size: 11px;
            font-weight: 600;
        }
        QPushButton#profileBtnInactive:hover {
            background-color: rgba(0, 229, 163, 0.22);
            border-color: #00e5a3;
            color: #ffffff;
        }
    )");
}

void SkinCard::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        handleCopy();
    }
    QWidget::mousePressEvent(event);
}

void SkinCard::handleCopy() {
    if (!m_skin.url.isEmpty()) {
        QGuiApplication::clipboard()->setText(m_skin.url);
        copyBtn->setText("COPIADO! ✔");
        copyBtn->setStyleSheet("background: #059669; color: #ffffff; font-weight: bold; border-radius: 8px;");

        emit copiedToClipboard(m_skin.name);

        QTimer::singleShot(1800, this, [this]() {
            copyBtn->setText("📋 URL");
            copyBtn->setStyleSheet("");
        });
    }
}

void SkinCard::handleFavorite() {
    emit favoriteToggled(m_skin.id);
}

void SkinCard::handleProfile() {
    emit profileDefaultRequested(m_skin.id);
}

void SkinCard::updateProfileBtn() {
    if (!profileBtn) return;
    profileBtn->setText(m_skin.isProfileDefault ? "👤 Perfil ✔" : "👤 Perfil");
    profileBtn->setObjectName(m_skin.isProfileDefault ? "profileBtnActive" : "profileBtnInactive");
    profileBtn->setToolTip(m_skin.isProfileDefault ? "Esta é sua skin de perfil atual" : "Usar como foto de perfil do launcher");
    profileBtn->style()->unpolish(profileBtn);
    profileBtn->style()->polish(profileBtn);
}

