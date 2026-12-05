#include "CreateModpackDialog.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyle>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>

CreateModpackDialog::CreateModpackDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Criar Modpack | Goat Launcher"));
    setWindowIcon(QIcon(":/images/logo.png"));
    setModal(true);
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAcceptDrops(true);
    setFixedWidth(700);

    applyTheme();

    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(14, 14, 14, 14);

    auto *modalFrame = new QWidget(this);
    modalFrame->setObjectName("modalFrame");

    auto *frameShadow = new QGraphicsDropShadowEffect(modalFrame);
    frameShadow->setBlurRadius(28);
    frameShadow->setColor(QColor(0, 212, 255, 95));
    frameShadow->setOffset(0, 0);
    modalFrame->setGraphicsEffect(frameShadow);

    auto *rootLayout = new QVBoxLayout(modalFrame);
    rootLayout->setContentsMargins(26, 22, 26, 24);
    rootLayout->setSpacing(14);

    // =====================================================
    // CABEÇALHO DO MODAL
    // =====================================================
    auto *headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(12);

    auto *iconLbl = new QLabel(modalFrame);
    iconLbl->setPixmap(renderCraftingIcon(34));
    iconLbl->setFixedSize(36, 36);
    headerLayout->addWidget(iconLbl);

    auto *titleLbl = new QLabel(QStringLiteral("Criar Modpack"), modalFrame);
    titleLbl->setObjectName("modalTitle");
    headerLayout->addWidget(titleLbl);
    headerLayout->addStretch();

    auto *closeBtn = new QPushButton(QStringLiteral("✕"), modalFrame);
    closeBtn->setObjectName("closeBtn");
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setFixedSize(34, 34);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
    headerLayout->addWidget(closeBtn);

    rootLayout->addLayout(headerLayout);

    // =====================================================
    // CORPO PRINCIPAL (2 COLUNAS: IMAGEM + CAMPOS)
    // =====================================================
    auto *bodyLayout = new QHBoxLayout();
    bodyLayout->setSpacing(20);

    // Coluna Esquerda: Dropzone de Imagem
    auto *leftCol = new QVBoxLayout();
    leftCol->setSpacing(6);

    imageDropBtn = new QPushButton(modalFrame);
    imageDropBtn->setObjectName("dropZone");
    imageDropBtn->setCursor(Qt::PointingHandCursor);
    imageDropBtn->setFixedSize(228, 214);
    connect(imageDropBtn, &QPushButton::clicked, this, &CreateModpackDialog::handleChooseImage);

    auto *dropLayout = new QVBoxLayout(imageDropBtn);
    dropLayout->setContentsMargins(12, 12, 12, 12);
    dropLayout->setSpacing(8);
    dropLayout->setAlignment(Qt::AlignCenter);

    dropPreviewLabel = new QLabel(imageDropBtn);
    dropPreviewLabel->setAlignment(Qt::AlignCenter);
    dropPreviewLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    dropLayout->addWidget(dropPreviewLabel, 0, Qt::AlignCenter);

    dropHintLabel = new QLabel(QStringLiteral("<b>Selecionar Imagem</b><br><span style='color:#94a3b8;font-size:11px;'>ou arraste uma imagem aqui</span>"), imageDropBtn);
    dropHintLabel->setObjectName("dropHint");
    dropHintLabel->setAlignment(Qt::AlignCenter);
    dropHintLabel->setWordWrap(true);
    dropHintLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    dropLayout->addWidget(dropHintLabel);

    leftCol->addWidget(imageDropBtn);

    resetImgBtn = new QPushButton(QStringLiteral("↺ Usar imagem padrão"), modalFrame);
    resetImgBtn->setObjectName("resetImgBtn");
    resetImgBtn->setCursor(Qt::PointingHandCursor);
    resetImgBtn->setVisible(false);
    connect(resetImgBtn, &QPushButton::clicked, this, &CreateModpackDialog::handleResetImage);
    leftCol->addWidget(resetImgBtn);
    leftCol->addStretch();

    bodyLayout->addLayout(leftCol);

    // Coluna Direita: Nome + Descrição
    auto *rightCol = new QVBoxLayout();
    rightCol->setSpacing(6);

    auto *nameHeader = new QLabel(QStringLiteral("✏  Nome do Modpack"), modalFrame);
    nameHeader->setObjectName("fieldLabel");
    rightCol->addWidget(nameHeader);

    nameEdit = new QLineEdit(modalFrame);
    nameEdit->setPlaceholderText(QStringLiteral("Digite o nome do seu modpack..."));
    nameEdit->setMaxLength(50);
    nameEdit->setFixedHeight(42);
    rightCol->addWidget(nameEdit);

    nameCounterLabel = new QLabel(QStringLiteral("0/50"), modalFrame);
    nameCounterLabel->setObjectName("counterLabel");
    nameCounterLabel->setAlignment(Qt::AlignRight);
    rightCol->addWidget(nameCounterLabel);

    connect(nameEdit, &QLineEdit::textChanged, this, [this](const QString &text) {
        nameCounterLabel->setText(QStringLiteral("%1/50").arg(text.length()));
    });

    auto *descHeader = new QLabel(QStringLiteral("💬  Descrição"), modalFrame);
    descHeader->setObjectName("fieldLabel");
    rightCol->addWidget(descHeader);

    descEdit = new QTextEdit(modalFrame);
    descEdit->setPlaceholderText(QStringLiteral("Descreva seu modpack aqui..."));
    descEdit->setFixedHeight(96);
    rightCol->addWidget(descEdit);

    descCounterLabel = new QLabel(QStringLiteral("0/200"), modalFrame);
    descCounterLabel->setObjectName("counterLabel");
    descCounterLabel->setAlignment(Qt::AlignRight);
    rightCol->addWidget(descCounterLabel);

    connect(descEdit, &QTextEdit::textChanged, this, [this]() {
        QString text = descEdit->toPlainText();
        if (text.length() > 200) {
            text.truncate(200);
            const QSignalBlocker blocker(descEdit);
            descEdit->setPlainText(text);
            QTextCursor cursor = descEdit->textCursor();
            cursor.movePosition(QTextCursor::End);
            descEdit->setTextCursor(cursor);
        }
        descCounterLabel->setText(QStringLiteral("%1/200").arg(text.length()));
    });

    bodyLayout->addLayout(rightCol, 1);
    rootLayout->addLayout(bodyLayout);

    // =====================================================
    // MODO (LOADER)
    // =====================================================
    auto *loaderLabel = new QLabel(QStringLiteral("⚙  Modo"), modalFrame);
    loaderLabel->setObjectName("fieldLabel");
    rootLayout->addWidget(loaderLabel);

    auto *loaderLayout = new QHBoxLayout();
    loaderLayout->setSpacing(10);

    btnFabric = new QPushButton(QStringLiteral("📜  Fabric"), modalFrame);
    btnFabric->setCursor(Qt::PointingHandCursor);
    btnFabric->setFixedHeight(42);
    connect(btnFabric, &QPushButton::clicked, this, [this]() { selectLoader(QStringLiteral("Fabric")); });
    loaderLayout->addWidget(btnFabric, 1);

    btnForge = new QPushButton(QStringLiteral("🔨  Forge"), modalFrame);
    btnForge->setFixedHeight(42);
    btnForge->setEnabled(false);
    btnForge->setToolTip(QStringLiteral("Em breve — apenas Fabric está ativo no momento."));
    loaderLayout->addWidget(btnForge, 1);

    btnNeoForge = new QPushButton(QStringLiteral("🔶  NeoForge"), modalFrame);
    btnNeoForge->setFixedHeight(42);
    btnNeoForge->setEnabled(false);
    btnNeoForge->setToolTip(QStringLiteral("Em breve — apenas Fabric está ativo no momento."));
    loaderLayout->addWidget(btnNeoForge, 1);

    btnVanilla = new QPushButton(QStringLiteral("🟩  Vanilla"), modalFrame);
    btnVanilla->setFixedHeight(42);
    connect(btnVanilla, &QPushButton::clicked, this, [this]() { selectLoader(QStringLiteral("Vanilla")); });
    loaderLayout->addWidget(btnVanilla, 1);

    rootLayout->addLayout(loaderLayout);

    // =====================================================
    // VERSÃO & PERFIL DE MODS (ESSENCIAL PARA INICIAR O JOGO)
    // =====================================================
    auto *metaRow = new QHBoxLayout();
    metaRow->setSpacing(12);

    auto *verCol = new QVBoxLayout();
    verCol->setSpacing(4);
    auto *verLbl = new QLabel(QStringLiteral("🧊  Versão do Minecraft"), modalFrame);
    verLbl->setObjectName("fieldLabel");
    verCol->addWidget(verLbl);

    versionCombo = new QComboBox(modalFrame);
    versionCombo->addItem(QStringLiteral("Carregando versões oficiais..."), QString());
    versionCombo->setFixedHeight(36);
    verCol->addWidget(versionCombo);
    auto *versionReply = versionNetwork.get(QNetworkRequest(QUrl(QStringLiteral("https://piston-meta.mojang.com/mc/game/version_manifest_v2.json"))));
    connect(versionReply, &QNetworkReply::finished, this, [this, versionReply]() {
        const QByteArray data = versionReply->readAll();
        const bool ok = versionReply->error() == QNetworkReply::NoError;
        versionReply->deleteLater();
        if (!ok) {
            versionCombo->clear();
            versionCombo->addItem(QStringLiteral("Não foi possível carregar versões"), QString());
            return;
        }
        const QJsonDocument manifest = QJsonDocument::fromJson(data);
        const QJsonObject manifestObj = manifest.object();
        const QString latestRelease = manifestObj.value(QStringLiteral("latest")).toObject().value(QStringLiteral("release")).toString();
        const QJsonArray versions = manifestObj.value(QStringLiteral("versions")).toArray();
        versionCombo->clear();
        int defaultIndex = 0;
        for (const QJsonValue &value : versions) {
            const QJsonObject version = value.toObject();
            const QString id = version.value(QStringLiteral("id")).toString();
            if (id.isEmpty()) continue;
            const QString type = version.value(QStringLiteral("type")).toString();
            QString label = id;
            if (type == QStringLiteral("snapshot")) label += QStringLiteral(" (snapshot)");
            else if (type == QStringLiteral("old_beta")) label += QStringLiteral(" (beta antiga)");
            else if (type == QStringLiteral("old_alpha")) label += QStringLiteral(" (alpha antiga)");
            else if (type == QStringLiteral("pending")) label += QStringLiteral(" (pré-lançamento)");
            if (id == latestRelease || (defaultIndex == 0 && type == QStringLiteral("release")))
                defaultIndex = versionCombo->count();
            versionCombo->addItem(label, id);
        }
        if (versionCombo->count() > 0)
            versionCombo->setCurrentIndex(defaultIndex);
    });
    metaRow->addLayout(verCol, 1);

    rootLayout->addLayout(metaRow);

    errorLabel = new QLabel(QString(), modalFrame);
    errorLabel->setObjectName("errorLabel");
    errorLabel->setAlignment(Qt::AlignCenter);
    errorLabel->setWordWrap(true);
    rootLayout->addWidget(errorLabel);

    // =====================================================
    // BOTÕES FINAIS (< Cancelar | ✔ Criar Modpack)
    // =====================================================
    auto *actionLayout = new QHBoxLayout();
    actionLayout->setSpacing(18);
    actionLayout->addStretch();

    auto *cancelBtn = new QPushButton(QStringLiteral("‹  Cancelar"), modalFrame);
    cancelBtn->setObjectName("cancelBtn");
    cancelBtn->setCursor(Qt::PointingHandCursor);
    cancelBtn->setFixedSize(170, 44);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    actionLayout->addWidget(cancelBtn);

    auto *createBtn = new QPushButton(QStringLiteral("✔  Criar Modpack"), modalFrame);
    createBtn->setObjectName("primaryBtn");
    createBtn->setCursor(Qt::PointingHandCursor);
    createBtn->setFixedSize(196, 44);
    connect(createBtn, &QPushButton::clicked, this, &CreateModpackDialog::handleCreate);
    actionLayout->addWidget(createBtn);

    actionLayout->addStretch();
    rootLayout->addLayout(actionLayout);

    outerLayout->addWidget(modalFrame);

    updateLoaderButtons();
    updatePreview();
}

void CreateModpackDialog::dragEnterEvent(QDragEnterEvent *event) {
    if (event->mimeData()->hasUrls()) {
        const QList<QUrl> urls = event->mimeData()->urls();
        if (!urls.isEmpty()) {
            const QString path = urls.first().toLocalFile().toLower();
            if (path.endsWith(".png") || path.endsWith(".jpg") || path.endsWith(".jpeg")) {
                event->acceptProposedAction();
                return;
            }
        }
    }
    QDialog::dragEnterEvent(event);
}

void CreateModpackDialog::dropEvent(QDropEvent *event) {
    const QList<QUrl> urls = event->mimeData()->urls();
    if (!urls.isEmpty()) {
        const QString filePath = urls.first().toLocalFile();
        if (!filePath.isEmpty()) {
            selectedImagePath = filePath;
            updatePreview();
            event->acceptProposedAction();
        }
    }
}

void CreateModpackDialog::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && event->position().y() < 70) {
        dragging = true;
        dragOffset = event->globalPosition().toPoint() - frameGeometry().topLeft();
    }
    QDialog::mousePressEvent(event);
}

void CreateModpackDialog::mouseMoveEvent(QMouseEvent *event) {
    if (dragging) {
        move(event->globalPosition().toPoint() - dragOffset);
    }
    QDialog::mouseMoveEvent(event);
}

void CreateModpackDialog::mouseReleaseEvent(QMouseEvent *event) {
    dragging = false;
    QDialog::mouseReleaseEvent(event);
}

void CreateModpackDialog::applyTheme() {
    setStyleSheet(R"(
        QWidget#modalFrame {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #0b112c, stop:1 #06091c);
            border: 1.5px solid #22d3ee;
            border-radius: 18px;
            color: #f8fafc;
            font-family: "Segoe UI", "Inter", sans-serif;
        }
        QLabel#modalTitle {
            color: #22d3ee;
            font-size: 22px;
            font-weight: 800;
        }
        QPushButton#closeBtn {
            background-color: rgba(30, 27, 75, 0.75);
            color: #e2e8f0;
            border: 1.5px solid #7c3aed;
            border-radius: 8px;
            font-size: 15px;
            font-weight: 700;
        }
        QPushButton#closeBtn:hover {
            background-color: rgba(124, 58, 237, 0.38);
            color: #ffffff;
        }
        QPushButton#dropZone {
            background-color: rgba(15, 21, 52, 0.72);
            border: 2px dashed rgba(139, 92, 246, 0.58);
            border-radius: 14px;
            color: #e2e8f0;
        }
        QPushButton#dropZone:hover {
            border-color: #22d3ee;
            background-color: rgba(18, 28, 66, 0.88);
        }
        QLabel#dropHint {
            color: #e2e8f0;
            font-size: 13px;
        }
        QPushButton#resetImgBtn {
            background: transparent;
            color: #38bdf8;
            border: none;
            font-size: 11px;
            font-weight: 600;
            padding: 2px;
        }
        QPushButton#resetImgBtn:hover {
            color: #67e8f9;
            text-decoration: underline;
        }
        QLabel#fieldLabel {
            color: #22d3ee;
            font-size: 13px;
            font-weight: 700;
        }
        QLabel#counterLabel {
            color: #64748b;
            font-size: 11px;
            font-weight: 600;
        }
        QLabel#errorLabel {
            color: #f87171;
            font-size: 12px;
            font-weight: 600;
        }
        QLineEdit, QTextEdit, QComboBox {
            background-color: rgba(8, 12, 32, 0.92);
            color: #ffffff;
            border: 1.5px solid rgba(139, 92, 246, 0.5);
            border-radius: 10px;
            padding: 8px 12px;
            font-size: 13px;
            selection-background-color: #06b6d4;
        }
        QLineEdit:focus, QTextEdit:focus, QComboBox:focus {
            border: 1.5px solid #22d3ee;
            background-color: rgba(10, 16, 42, 0.98);
        }
        QComboBox::drop-down {
            border: none;
            width: 24px;
        }
        QComboBox QAbstractItemView {
            background-color: #0b112c;
            border: 1px solid #22d3ee;
            selection-background-color: #0891b2;
            color: #ffffff;
            padding: 4px;
        }

        /* Botões de Modo (Loader) */
        QPushButton#loaderBtnActive {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 rgba(88, 28, 135, 0.55), stop:1 rgba(59, 7, 100, 0.65));
            color: #ffffff;
            border: 1.5px solid #a855f7;
            border-radius: 10px;
            font-size: 13px;
            font-weight: 700;
        }
        QPushButton#loaderBtnInactive, QPushButton#loaderBtnInactive:disabled {
            background-color: rgba(12, 16, 40, 0.72);
            color: #94a3b8;
            border: 1px solid rgba(99, 102, 241, 0.3);
            border-radius: 10px;
            font-size: 13px;
            font-weight: 600;
        }
        QPushButton#loaderBtnInactive:disabled {
            color: #64748b;
            border-color: rgba(99, 102, 241, 0.18);
        }

        QPushButton#categoryBtn {
            background-color: rgba(12, 16, 40, 0.78);
            color: #cbd5e1;
            border: 1px solid rgba(139, 92, 246, 0.38);
            border-radius: 9px;
            font-size: 12px;
            font-weight: 600;
        }
        QPushButton#categoryBtn:hover {
            border-color: #22d3ee;
            color: #ffffff;
        }
        QPushButton#categoryBtn:checked {
            background-color: rgba(14, 116, 144, 0.45);
            color: #ffffff;
            border: 1.5px solid #22d3ee;
        }

        QPushButton#cancelBtn {
            background-color: rgba(20, 18, 54, 0.85);
            color: #e2e8f0;
            border: 1.5px solid #7c3aed;
            border-radius: 11px;
            font-size: 14px;
            font-weight: 700;
        }
        QPushButton#cancelBtn:hover {
            background-color: rgba(124, 58, 237, 0.25);
            color: #ffffff;
        }
        QPushButton#primaryBtn {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #0b2447, stop:0.5 #0e5a78, stop:1 #0b2c52);
            color: #ffffff;
            border: 1.5px solid #22d3ee;
            border-radius: 11px;
            font-size: 14px;
            font-weight: 800;
        }
        QPushButton#primaryBtn:hover {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #0e7490, stop:1 #06b6d4);
            border-color: #67e8f9;
        }
        QPushButton#primaryBtn:pressed {
            background: #083344;
        }
    )");
}

QPixmap CreateModpackDialog::renderCraftingIcon(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);

    QRect box(2, 2, size - 4, size - 4);
    p.setPen(QPen(QColor(217, 119, 6), 1.5));
    p.setBrush(QColor(180, 110, 52));
    p.drawRoundedRect(box, 5, 5);

    // Top crafting grid
    QRect topRect(4, 4, size - 8, (size - 8) / 2);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(228, 165, 102));
    p.drawRoundedRect(topRect, 3, 3);

    p.setPen(QPen(QColor(92, 52, 24), 1.2));
    for (int i = 1; i <= 2; ++i) {
        int x = topRect.left() + (topRect.width() * i) / 3;
        p.drawLine(x, topRect.top() + 1, x, topRect.bottom() - 1);
    }
    int midY = topRect.top() + topRect.height() / 2;
    p.drawLine(topRect.left() + 1, midY, topRect.right() - 1, midY);

    return pix;
}

QPixmap CreateModpackDialog::renderImagePlaceholderIcon(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);

    QColor iconColor(129, 140, 208);
    p.setPen(QPen(iconColor, 2.5));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(8, 12, size - 24, size - 24, 6, 6);

    // Mountain silhouette inside frame
    QPainterPath mountain;
    mountain.moveTo(12, size - 16);
    mountain.lineTo(24, size - 32);
    mountain.lineTo(32, size - 23);
    mountain.lineTo(40, size - 30);
    mountain.lineTo(size - 20, size - 16);
    mountain.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(iconColor);
    p.drawPath(mountain);

    // Sun dot
    p.drawEllipse(QPoint(20, 22), 3, 3);

    // Plus badge bottom right
    p.setPen(QPen(iconColor, 3.2, Qt::SolidLine, Qt::RoundCap));
    int cx = size - 14;
    int cy = size - 14;
    p.drawLine(cx - 7, cy, cx + 7, cy);
    p.drawLine(cx, cy - 7, cx, cy + 7);

    return pix;
}

void CreateModpackDialog::selectLoader(const QString &loader) {
    selectedLoader = loader;
    updateLoaderButtons();
}

void CreateModpackDialog::updateLoaderButtons() {
    auto setStyle = [](QPushButton *btn, bool active) {
        if (!btn) return;
        btn->setObjectName(active ? "loaderBtnActive" : "loaderBtnInactive");
        btn->style()->unpolish(btn);
        btn->style()->polish(btn);
    };

    setStyle(btnFabric, selectedLoader == QStringLiteral("Fabric"));
    setStyle(btnForge, selectedLoader == QStringLiteral("Forge"));
    setStyle(btnNeoForge, selectedLoader == QStringLiteral("NeoForge"));
    setStyle(btnVanilla, selectedLoader == QStringLiteral("Vanilla"));
}

void CreateModpackDialog::handleChooseImage() {
    const QString filter = QStringLiteral("Imagens (*.png *.jpg *.jpeg)");
    const QString fileName = QFileDialog::getOpenFileName(this, QStringLiteral("Selecionar Capa do Modpack"), QString(), filter);
    if (!fileName.isEmpty()) {
        selectedImagePath = fileName;
        updatePreview();
    }
}

void CreateModpackDialog::handleResetImage() {
    selectedImagePath.clear();
    updatePreview();
}

void CreateModpackDialog::updatePreview() {
    QPixmap pix;
    if (!selectedImagePath.isEmpty() && QFile::exists(selectedImagePath)) {
        pix.load(selectedImagePath);
    }

    if (!pix.isNull()) {
        QPixmap rounded(204, 154);
        rounded.fill(Qt::transparent);
        QPainter painter(&rounded);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QPainterPath path;
        path.addRoundedRect(0, 0, 204, 154, 10, 10);
        painter.setClipPath(path);
        QPixmap scaled = pix.scaled(204, 154, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        painter.drawPixmap((204 - scaled.width()) / 2, (154 - scaled.height()) / 2, scaled);

        dropPreviewLabel->setPixmap(rounded);
        dropHintLabel->setText(QStringLiteral("<span style='color:#22d3ee;font-size:11px;'>Clique para trocar a capa</span>"));
        resetImgBtn->setVisible(true);
    } else {
        dropPreviewLabel->setPixmap(renderImagePlaceholderIcon(68));
        dropHintLabel->setText(QStringLiteral("<b>Selecionar Imagem</b><br><span style='color:#94a3b8;font-size:11px;'>ou arraste uma imagem aqui</span>"));
        resetImgBtn->setVisible(false);
    }
}

void CreateModpackDialog::handleCreate() {
    const QString name = nameEdit->text().trimmed();
    if (name.isEmpty()) {
        errorLabel->setText(QStringLiteral("⚠ O nome do modpack é obrigatório."));
        nameEdit->setFocus();
        return;
    }

    errorLabel->clear();

    const QString packId = ModpackManager::instanceFolderName(name);
    const QVector<Modpack> existingPacks = ModpackManager::loadModpacks();
    for (const Modpack &pack : existingPacks) {
        if (ModpackManager::instanceFolderName(pack.name).compare(packId, Qt::CaseInsensitive) == 0 ||
            ModpackManager::instanceFolderName(pack.id).compare(packId, Qt::CaseInsensitive) == 0) {
            errorLabel->setText(QStringLiteral("Já existe um modpack ou uma instância com esse nome."));
            nameEdit->setFocus();
            return;
        }
    }
    if (QFileInfo::exists(ModpackManager::instanceDirectoryForId(packId))) {
        errorLabel->setText(QStringLiteral("Já existe uma instância com esse nome em AppData."));
        nameEdit->setFocus();
        return;
    }

    QString storedImage = QStringLiteral(":/images/default_modpack.png");
    if (!selectedImagePath.isEmpty()) {
        storedImage = ModpackManager::storeModpackImage(packId, selectedImagePath);
    }

    createdModpack.id = packId;
    createdModpack.name = name;
    createdModpack.description = descEdit->toPlainText().trimmed();
    createdModpack.imagePath = storedImage;
    createdModpack.createdAt = QDateTime::currentDateTime().toString(Qt::ISODate);
    createdModpack.modLoader = selectedLoader;
    createdModpack.gameVersion = versionCombo->currentData().toString();
    if (createdModpack.gameVersion.isEmpty()) {
        errorLabel->setText(QStringLiteral("Selecione uma versão oficial do Minecraft."));
        return;
    }
    createdModpack.isOfficial = false;

    accept();
}
