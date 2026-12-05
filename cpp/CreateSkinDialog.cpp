#include "CreateSkinDialog.h"

#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>

CreateSkinDialog::CreateSkinDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Adicionar Nova Skin | Goat Launcher");
    setWindowIcon(QIcon(":/images/logo.png"));
    setModal(true);
    setFixedWidth(520);

    applyTheme();

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(30, 24, 30, 24);
    rootLayout->setSpacing(11);

    // Título
    auto *title = new QLabel("ADICIONAR NOVA SKIN", this);
    title->setObjectName("modalTitle");
    rootLayout->addWidget(title);

    auto *subtitle = new QLabel("Cadastre sua skin do Minecraft e vincule sua URL do SkinsRestorer.", this);
    subtitle->setObjectName("modalSubtitle");
    subtitle->setWordWrap(true);
    rootLayout->addWidget(subtitle);

    rootLayout->addSpacing(2);

    // 1. Campo Nome (Obrigatório)
    auto *nameLabel = new QLabel("NOME DA SKIN  *", this);
    nameLabel->setObjectName("fieldLabel");
    rootLayout->addWidget(nameLabel);

    nameEdit = new QLineEdit(this);
    nameEdit->setPlaceholderText("Ex: Elfo Noturno, Mago Celestial...");
    nameEdit->setMaxLength(60);
    nameEdit->setClearButtonEnabled(true);
    rootLayout->addWidget(nameEdit);

    // 2. Linha com Raça (Opcional) e Favorita
    auto *rowRaceFav = new QHBoxLayout();
    rowRaceFav->setSpacing(12);

    auto *raceBox = new QVBoxLayout();
    raceBox->setSpacing(4);
    auto *racaLabel = new QLabel("RAÇA (OPCIONAL)", this);
    racaLabel->setObjectName("fieldLabel");
    raceBox->addWidget(racaLabel);

    racaCombo = new QComboBox(this);
    racaCombo->addItem("Nenhuma / Indefinida", "");
    racaCombo->addItem("Raça-Ghoul", "Ghoul");
    racaCombo->addItem("Raça-Lich", "Lich");
    racaCombo->addItem("Raça-Kemono", "Kemono");
    racaCombo->addItem("Raça-Fada", "Fada");
    racaCombo->addItem("Raça-Elfo", "Elfo");
    racaCombo->addItem("Raça-Celestial", "Celestial");
    racaCombo->addItem("Raça-Autômato", "Autômato");
    racaCombo->addItem("Raça-Abissal", "Abissal");
    racaCombo->addItem("Raça-Draconato", "Draconato");
    racaCombo->addItem("Raça-Sereia", "Sereia");
    raceBox->addWidget(racaCombo);
    rowRaceFav->addLayout(raceBox, 1);

    auto *favBox = new QVBoxLayout();
    favBox->setSpacing(4);
    auto *favLabel = new QLabel("FAVORITO", this);
    favLabel->setObjectName("fieldLabel");
    favBox->addWidget(favLabel);

    favoriteCheck = new QCheckBox("⭐ Skin Favorita", this);
    favBox->addWidget(favoriteCheck);
    rowRaceFav->addLayout(favBox, 1);

    rootLayout->addLayout(rowRaceFav);

    // 3. Descrição (Opcional)
    auto *descLabel = new QLabel("DESCRIÇÃO (OPCIONAL)", this);
    descLabel->setObjectName("fieldLabel");
    rootLayout->addWidget(descLabel);

    descEdit = new QTextEdit(this);
    descEdit->setPlaceholderText("Anotações, lore do personagem ou vestimenta...");
    descEdit->setFixedHeight(48);
    rootLayout->addWidget(descEdit);

    // 4. Foto da Skin (.png)
    auto *imgSectionLabel = new QLabel("FOTO DA SKIN (.PNG)", this);
    imgSectionLabel->setObjectName("fieldLabel");
    rootLayout->addWidget(imgSectionLabel);

    auto *imgRow = new QHBoxLayout();
    imgRow->setSpacing(12);

    previewLabel = new QLabel(this);
    previewLabel->setObjectName("previewBox");
    previewLabel->setFixedSize(68, 68);
    previewLabel->setAlignment(Qt::AlignCenter);
    imgRow->addWidget(previewLabel);

    auto *imgControls = new QVBoxLayout();
    imgControls->setSpacing(6);

    auto *btnRow = new QHBoxLayout();
    btnRow->setSpacing(8);

    auto *btnSelectImg = new QPushButton("📁 Escolher Skin (.png)...", this);
    btnSelectImg->setObjectName("secondary");
    btnSelectImg->setCursor(Qt::PointingHandCursor);
    connect(btnSelectImg, &QPushButton::clicked, this, &CreateSkinDialog::handleChooseImage);
    btnRow->addWidget(btnSelectImg);

    auto *btnResetImg = new QPushButton("↺ Padrão", this);
    btnResetImg->setObjectName("secondary");
    btnResetImg->setCursor(Qt::PointingHandCursor);
    connect(btnResetImg, &QPushButton::clicked, this, &CreateSkinDialog::handleResetImage);
    btnRow->addWidget(btnResetImg);
    btnRow->addStretch();

    imgControls->addLayout(btnRow);

    imagePathLabel = new QLabel("Nenhum arquivo selecionado (usando ícone padrão)", this);
    imagePathLabel->setObjectName("pathLabel");
    imgControls->addWidget(imagePathLabel);

    imgRow->addLayout(imgControls);
    rootLayout->addLayout(imgRow);

    // 5. URL da Skin (SkinsRestorer)
    auto *urlLabel = new QLabel("URL DA SKIN (SKINSRESTORER)  *", this);
    urlLabel->setObjectName("fieldLabel");
    rootLayout->addWidget(urlLabel);

    urlEdit = new QLineEdit(this);
    urlEdit->setPlaceholderText("Cole aqui a URL gerada (ex: https://skinsrestorer.net/skin/...)");
    urlEdit->setClearButtonEnabled(true);
    rootLayout->addWidget(urlEdit);

    // Link para obter a URL
    auto *linkBtn = new QPushButton("🔗 Não tem a URL? Gere no site oficial do SkinsRestorer (Clique aqui) ↗", this);
    linkBtn->setObjectName("linkBtn");
    linkBtn->setCursor(Qt::PointingHandCursor);
    linkBtn->setStyleSheet("text-align: left; padding: 0px;");
    connect(linkBtn, &QPushButton::clicked, this, &CreateSkinDialog::handleOpenSkinsRestorer);
    rootLayout->addWidget(linkBtn);

    // Mensagem de Erro
    errorLabel = new QLabel("", this);
    errorLabel->setObjectName("errorLabel");
    errorLabel->setWordWrap(true);
    rootLayout->addWidget(errorLabel);

    rootLayout->addSpacing(4);

    // Ações
    auto *actionLayout = new QHBoxLayout();
    actionLayout->setSpacing(12);

    auto *cancelBtn = new QPushButton("Cancelar", this);
    cancelBtn->setObjectName("secondary");
    cancelBtn->setCursor(Qt::PointingHandCursor);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    actionLayout->addWidget(cancelBtn);

    auto *saveBtn = new QPushButton("SALVAR SKIN  ✔", this);
    saveBtn->setObjectName("primary");
    saveBtn->setCursor(Qt::PointingHandCursor);
    connect(saveBtn, &QPushButton::clicked, this, &CreateSkinDialog::handleSave);
    actionLayout->addWidget(saveBtn);

    rootLayout->addLayout(actionLayout);

    updatePreview();
}

void CreateSkinDialog::applyTheme() {
    setStyleSheet(R"(
        QDialog {
            background-color: #0b1517;
            border: 1.5px solid rgba(0, 229, 163, 0.4);
            border-radius: 18px;
            color: #f1fbf7;
            font-family: "Segoe UI", "Inter", sans-serif;
        }
        QLabel#modalTitle {
            color: #fbbf24;
            font-size: 15px;
            font-weight: 800;
            letter-spacing: 1.5px;
        }
        QLabel#modalSubtitle {
            color: #94d2bd;
            font-size: 12px;
        }
        QLabel#fieldLabel {
            color: #fbbf24;
            font-size: 11px;
            font-weight: 700;
            letter-spacing: 1px;
        }
        QLabel#pathLabel {
            color: #6ee7b7;
            font-size: 11px;
            font-style: italic;
        }
        QLabel#errorLabel {
            color: #f87171;
            font-size: 12px;
            font-weight: 600;
        }
        QLabel#previewBox {
            background-color: rgba(5, 11, 13, 0.9);
            border: 1.5px solid #1a3c35;
            border-radius: 10px;
        }
        QLineEdit, QTextEdit, QComboBox {
            background-color: rgba(5, 11, 13, 0.92);
            color: #ffffff;
            border: 1.5px solid #1a3c35;
            border-radius: 9px;
            padding: 8px 12px;
            font-size: 13px;
            selection-background-color: #10b981;
        }
        QLineEdit:focus, QTextEdit:focus, QComboBox:focus {
            border: 1.5px solid #00e5a3;
            background-color: rgba(7, 15, 18, 0.98);
        }
        QComboBox::drop-down {
            border: none;
            width: 24px;
        }
        QComboBox QAbstractItemView {
            background-color: #0e1e21;
            border: 1px solid #1a3c35;
            selection-background-color: #10b981;
            color: #ffffff;
            padding: 4px;
        }
        QCheckBox {
            color: #fbbf24;
            font-size: 12px;
            font-weight: 700;
            spacing: 8px;
        }
        QCheckBox::indicator {
            width: 17px;
            height: 17px;
            border-radius: 4px;
            border: 1.5px solid #1a3c35;
            background-color: rgba(5, 11, 13, 0.9);
        }
        QCheckBox::indicator:hover {
            border-color: #00e5a3;
        }
        QCheckBox::indicator:checked {
            background-color: #10b981;
            border-color: #34d399;
            image: url(:/images/check.svg);
            padding: 2px;
        }
        QPushButton#primary {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #059669, stop:0.55 #10b981, stop:1 #f59e0b);
            color: #ffffff;
            border: 1px solid rgba(255, 255, 255, 0.22);
            border-radius: 10px;
            padding: 10px 18px;
            font-size: 13px;
            font-weight: 800;
            letter-spacing: 0.5px;
        }
        QPushButton#primary:hover {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #10b981, stop:0.55 #34d399, stop:1 #fbbf24);
        }
        QPushButton#primary:pressed {
            background: #047857;
        }
        QPushButton#secondary {
            background-color: rgba(14, 28, 30, 0.7);
            color: #a7f3d0;
            border: 1px solid #1e453e;
            border-radius: 9px;
            padding: 7px 14px;
            font-size: 12px;
            font-weight: 600;
        }
        QPushButton#secondary:hover {
            background-color: rgba(22, 45, 48, 0.9);
            border-color: #00e5a3;
            color: #ffffff;
        }
        QPushButton#linkBtn {
            background: transparent;
            color: #34d399;
            border: none;
            font-size: 11px;
            font-weight: 600;
        }
        QPushButton#linkBtn:hover {
            color: #fbbf24;
            text-decoration: underline;
        }
    )");
}

void CreateSkinDialog::handleChooseImage() {
    const QString filter = "Imagens PNG (*.png);;Todas as Imagens (*.png *.jpg *.jpeg)";
    const QString fileName = QFileDialog::getOpenFileName(this, "Selecionar Arquivo da Skin", "", filter);
    if (!fileName.isEmpty()) {
        selectedImagePath = fileName;
        QFileInfo fi(fileName);
        imagePathLabel->setText("Arquivo: " + fi.fileName());
        updatePreview();
    }
}

void CreateSkinDialog::handleResetImage() {
    selectedImagePath.clear();
    imagePathLabel->setText("Nenhum arquivo selecionado (usando ícone padrão)");
    updatePreview();
}

void CreateSkinDialog::handleOpenSkinsRestorer() {
    QDesktopServices::openUrl(QUrl("https://skinsrestorer.net/upload"));
}

void CreateSkinDialog::updatePreview() {
    QPixmap head = SkinManager::extractHeadPreview(selectedImagePath, 56);
    previewLabel->setPixmap(head);
}

void CreateSkinDialog::handleSave() {
    const QString name = nameEdit->text().trimmed();
    if (name.isEmpty()) {
        errorLabel->setText("⚠️ O nome da skin é obrigatório!");
        nameEdit->setFocus();
        return;
    }

    const QString url = urlEdit->text().trimmed();
    if (url.isEmpty()) {
        errorLabel->setText("⚠️ A URL do SkinsRestorer é obrigatória!");
        urlEdit->setFocus();
        return;
    }

    errorLabel->clear();

    const QString skinId = "skin_" + QString::number(QDateTime::currentMSecsSinceEpoch());

    QString storedImage = ":/images/logo.png";
    if (!selectedImagePath.isEmpty()) {
        storedImage = SkinManager::storeSkinImage(skinId, selectedImagePath);
    }

    createdSkin.id = skinId;
    createdSkin.name = name;
    createdSkin.description = descEdit->toPlainText().trimmed();
    createdSkin.raca = racaCombo->currentData().toString();
    createdSkin.skinImagePath = storedImage;
    createdSkin.url = url;
    createdSkin.isFavorite = favoriteCheck->isChecked();
    createdSkin.createdAt = QDateTime::currentDateTime().toString(Qt::ISODate);

    accept();
}

