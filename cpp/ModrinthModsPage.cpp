#include "ModrinthModsPage.h"

#include "Modpack.h"
#include "ModrinthPackImporter.h"
#include "GoatThemedDialog.h"

#include <QComboBox>
#include <QColor>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPixmap>
#include <QPushButton>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QStackedWidget>
#include <QSet>
#include <QStandardPaths>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>
#include <memory>

namespace {
const QString kApiRoot = QStringLiteral("https://api.modrinth.com/v2");
const QString kUserAgent = QStringLiteral("DHblocks-GoatLauncher/2.1.0");

QString readableCount(qint64 count) {
    if (count >= 1000000)
        return QStringLiteral("%1 mi downloads").arg(QString::number(count / 1000000.0, 'f', 1));
    if (count >= 1000)
        return QStringLiteral("%1 mil downloads").arg(QString::number(count / 1000.0, 'f', 1));
    return QStringLiteral("%1 downloads").arg(count);
}

QStringList supportedMinecraftVersions(const QJsonArray &versions) {
    QStringList result;
    const int visibleCount = qMin(versions.size(), 4);
    for (int i = 0; i < visibleCount; ++i)
        result.append(versions.at(i).toString());
    if (versions.size() > visibleCount)
        result.append(QStringLiteral("+%1").arg(versions.size() - visibleCount));
    return result;
}

QString loaderId(const QString &loader) {
    const QString normalized = loader.trimmed().toLower();
    if (normalized == QStringLiteral("fabric")) return QStringLiteral("fabric");
    if (normalized == QStringLiteral("forge")) return QStringLiteral("forge");
    if (normalized == QStringLiteral("neoforge")) return QStringLiteral("neoforge");
    if (normalized == QStringLiteral("quilt")) return QStringLiteral("quilt");
    return QStringLiteral("minecraft");
}

QNetworkRequest apiRequest(const QUrl &url) {
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(30000);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    return request;
}

QString releaseMinecraftVersion(const QJsonObject &release) {
    const QJsonArray versions = release.value(QStringLiteral("game_versions")).toArray();
    if (!versions.isEmpty())
        return QStringLiteral("Minecraft %1").arg(versions.first().toString());
    return QStringLiteral("Versão do Minecraft indicada no pacote");
}

class ClickableProjectCard final : public QFrame {
public:
    explicit ClickableProjectCard(QWidget *parent = nullptr) : QFrame(parent) {
        setCursor(Qt::PointingHandCursor);
        setMouseTracking(true);
    }
    std::function<void()> clicked;

protected:
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()) && clicked)
            clicked();
        QFrame::mouseReleaseEvent(event);
    }
};

QPixmap projectIconPixmap(const QByteArray &bytes, const QSize &size) {
    QImage image = QImage::fromData(bytes).convertToFormat(QImage::Format_ARGB32);
    if (image.isNull())
        return {};

    const QPoint corners[] = {
        QPoint(0, 0), QPoint(image.width() - 1, 0),
        QPoint(0, image.height() - 1), QPoint(image.width() - 1, image.height() - 1)
    };
    int lightCorners = 0;
    for (const QPoint &point : corners) {
        const QColor color = image.pixelColor(point);
        const int spread = qMax(color.red(), qMax(color.green(), color.blue()))
                         - qMin(color.red(), qMin(color.green(), color.blue()));
        if (color.alpha() > 220 && color.red() > 232 && color.green() > 232 && color.blue() > 232 && spread < 18)
            ++lightCorners;
    }
    if (lightCorners >= 2) {
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const QColor color = QColor::fromRgba(line[x]);
                const int high = qMax(color.red(), qMax(color.green(), color.blue()));
                const int low = qMin(color.red(), qMin(color.green(), color.blue()));
                const int spread = high - low;
                const int lightness = (color.red() + color.green() + color.blue()) / 3;
                if (spread < 24 && lightness > 224) {
                    const int alpha = qBound(0, (248 - lightness) * 255 / 24, 255);
                    line[x] = qRgba(color.red(), color.green(), color.blue(), qMin(color.alpha(), alpha));
                }
            }
        }
    }
    return QPixmap::fromImage(image).scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

void saveDownloadedProjectMetadata(const QString &targetDirectory, const QString &fileName,
                                  const QJsonObject &project, const QJsonObject &version) {
    QDir instanceDirectory(targetDirectory);
    const QString category = instanceDirectory.dirName();
    if (!instanceDirectory.cdUp()) return;
    const QString metadataPath = instanceDirectory.filePath(QStringLiteral(".goat-modrinth-downloads.json"));
    QJsonObject root;
    QFile existing(metadataPath);
    if (existing.open(QIODevice::ReadOnly)) {
        const QJsonDocument document = QJsonDocument::fromJson(existing.readAll());
        if (document.isObject()) root = document.object();
    }
    QJsonObject files = root.value(QStringLiteral("files")).toObject();
    QJsonObject record;
    record.insert(QStringLiteral("title"), project.value(QStringLiteral("title")).toString());
    record.insert(QStringLiteral("icon_url"), project.value(QStringLiteral("icon_url")).toString());
    record.insert(QStringLiteral("project_id"), project.value(QStringLiteral("project_id")).toString(project.value(QStringLiteral("id")).toString()));
    record.insert(QStringLiteral("version_number"), version.value(QStringLiteral("version_number")).toString());
    files.insert(category + QLatin1Char('/') + fileName, record);
    root.insert(QStringLiteral("files"), files);
    QSaveFile output(metadataPath);
    if (!output.open(QIODevice::WriteOnly)) return;
    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (output.write(data) == data.size()) output.commit();
    else output.cancelWriting();
}
}

ModrinthModsPage::ModrinthModsPage(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("modrinthModsPage"));
    m_network = new QNetworkAccessManager(this);
    m_searchTimer = new QTimer(this);
    m_searchTimer->setSingleShot(true);

    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(12, 4, 12, 4);
    m_pageStack = new QStackedWidget(this);
    outerLayout->addWidget(m_pageStack);
    m_catalogPage = new QWidget(m_pageStack);
    auto *root = new QVBoxLayout(m_catalogPage);
    root->setContentsMargins(2, 2, 2, 2);
    root->setSpacing(12);

    auto *headingRow = new QHBoxLayout();
    headingRow->setSpacing(10);
    auto *headingText = new QVBoxLayout();
    headingText->setSpacing(3);
    auto *eyebrow = new QLabel(QStringLiteral("BIBLIOTECA DE CONTEÚDO"), m_catalogPage);
    eyebrow->setStyleSheet(QStringLiteral("color:#9e8cf5;font-size:9px;font-weight:800;letter-spacing:1.4px;"));
    headingText->addWidget(eyebrow);
    auto *heading = new QLabel(QStringLiteral("Explorar"), m_catalogPage);
    heading->setStyleSheet(QStringLiteral("color:#f8fafc;font-size:24px;font-weight:750;"));
    headingText->addWidget(heading);
    auto *subheading = new QLabel(QStringLiteral("Mods, texturas, modpacks e shaders do Modrinth"), m_catalogPage);
    subheading->setStyleSheet(QStringLiteral("color:#9ba8c1;font-size:11px;"));
    headingText->addWidget(subheading);
    headingRow->addLayout(headingText, 1);
    auto *sourcePill = new QLabel(QStringLiteral("MODRINTH  ·  CATÁLOGO"), m_catalogPage);
    sourcePill->setStyleSheet(QStringLiteral("color:#b4f4d5;background:rgba(23,67,53,0.35);border:1px solid rgba(69,177,130,0.45);border-radius:12px;padding:7px 11px;font-weight:750;font-size:9px;"));
    headingRow->addWidget(sourcePill);
    root->addLayout(headingRow);

    auto *toolbar = new QHBoxLayout();
    toolbar->setSpacing(7);
    const struct CategoryButton { const char *label; const char *type; } categories[] = {
        {"Mods", "mod"}, {"Texturas", "resourcepack"},
        {"Modpacks", "modpack"}, {"Shaders", "shader"}
    };
    for (const auto &category : categories) {
        auto *button = new QPushButton(QString::fromUtf8(category.label), m_catalogPage);
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(R"(
            QPushButton { color:#aab5ca; background:rgba(15,21,39,0.68); border:1px solid rgba(90,105,139,0.35); border-radius:9px; padding:8px 14px; font-weight:650; }
            QPushButton:hover { color:white; border-color:rgba(151,133,255,0.8); background:rgba(77,60,138,0.22); }
            QPushButton:checked { color:white; background:rgba(105,78,213,0.38); border:1px solid #9278ff; }
        )");
        toolbar->addWidget(button);
        if (QString::fromLatin1(category.type) == m_projectType)
            button->setChecked(true);
        connect(button, &QPushButton::clicked, this, [this, button, type = QString::fromLatin1(category.type)]() {
            setProjectType(type, button);
        });
    }
    toolbar->addStretch(1);

    m_sortCombo = new QComboBox(m_catalogPage);
    m_sortCombo->addItem(QStringLiteral("Mais baixados"), QStringLiteral("downloads"));
    m_sortCombo->addItem(QStringLiteral("Relevância"), QStringLiteral("relevance"));
    m_sortCombo->addItem(QStringLiteral("Mais recentes"), QStringLiteral("newest"));
    m_sortCombo->addItem(QStringLiteral("Atualizados"), QStringLiteral("updated"));
    m_sortCombo->setFixedWidth(150);
    m_sortCombo->setStyleSheet(QStringLiteral("QComboBox{color:#dbe2f0;background:rgba(18,24,42,0.88);border:1px solid rgba(90,105,139,0.45);border-radius:9px;padding:7px 9px;} QComboBox QAbstractItemView{color:#e2e8f0;background:#151a2b;selection-background-color:#5742a5;}"));
    toolbar->addWidget(m_sortCombo);
    root->addLayout(toolbar);

    auto *searchRow = new QHBoxLayout();
    m_searchEdit = new QLineEdit(m_catalogPage);
    m_searchEdit->setPlaceholderText(QStringLiteral("Buscar por nome, descrição ou palavra-chave…"));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setMinimumHeight(42);
    m_searchEdit->setStyleSheet(QStringLiteral("QLineEdit{color:#f1f4fa;background:rgba(15,20,36,0.76);border:1px solid rgba(90,105,139,0.4);border-radius:10px;padding:0 13px;font-size:12px;} QLineEdit:focus{border:1px solid #9278ff;}"));
    searchRow->addWidget(m_searchEdit, 1);
    m_statusLabel = new QLabel(m_catalogPage);
    m_statusLabel->setMinimumWidth(160);
    m_statusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_statusLabel->setStyleSheet(QStringLiteral("color:#8e9bb2;font-size:10px;"));
    searchRow->addWidget(m_statusLabel);
    root->addLayout(searchRow);

    auto *scroll = new QScrollArea(m_catalogPage);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(QStringLiteral("QScrollArea{background:transparent;} QScrollBar:vertical{background:transparent;width:8px;margin:3px;} QScrollBar::handle:vertical{background:rgba(133,145,174,0.35);border-radius:4px;min-height:24px;} QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}"));
    m_resultsWidget = new QWidget(scroll);
    m_resultsWidget->setStyleSheet(QStringLiteral("background:transparent;"));
    m_resultsLayout = new QGridLayout(m_resultsWidget);
    m_resultsLayout->setContentsMargins(2, 3, 8, 10);
    m_resultsLayout->setHorizontalSpacing(13);
    m_resultsLayout->setVerticalSpacing(13);
    m_resultsLayout->setAlignment(Qt::AlignTop);
    scroll->setWidget(m_resultsWidget);
    root->addWidget(scroll, 1);

    m_paginationWidget = new QWidget(m_catalogPage);
    m_paginationLayout = new QHBoxLayout(m_paginationWidget);
    m_paginationLayout->setContentsMargins(0, 2, 0, 2);
    m_paginationLayout->setSpacing(5);
    m_paginationLayout->setAlignment(Qt::AlignHCenter);
    root->addWidget(m_paginationWidget);

    connect(m_searchEdit, &QLineEdit::textChanged, this, [this]() { m_searchTimer->start(400); });
    connect(m_searchTimer, &QTimer::timeout, this, [this]() { m_currentPage = 1; searchProjects(); });
    connect(m_sortCombo, &QComboBox::currentIndexChanged, this, [this]() { m_currentPage = 1; searchProjects(); });

    m_pageStack->addWidget(m_catalogPage);
    setupDetailsPage();
    m_pageStack->setCurrentWidget(m_catalogPage);
}

void ModrinthModsPage::refreshCatalog() {
    m_currentPage = 1;
    searchProjects();
}

void ModrinthModsPage::setProjectType(const QString &projectType, QPushButton *activeButton) {
    m_projectType = projectType;
    const auto buttons = findChildren<QPushButton *>();
    for (QPushButton *button : buttons) {
        if (button->isCheckable())
            button->setChecked(button == activeButton);
    }
    m_currentPage = 1;
    searchProjects();
}

void ModrinthModsPage::goToCatalogPage(int page) {
    const int requested = qBound(1, page, m_totalPages);
    if (requested == m_currentPage && !m_resultsLayout->isEmpty()) return;
    m_currentPage = requested;
    searchProjects();
}

void ModrinthModsPage::rebuildPagination(int totalHits) {
    while (QLayoutItem *item = m_paginationLayout->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    constexpr int pageSize = 12;
    m_totalPages = qMax(1, (totalHits + pageSize - 1) / pageSize);
    QVector<int> pages;
    pages.append(1);
    for (int page = qMax(2, m_currentPage - 2); page <= qMin(m_totalPages - 1, m_currentPage + 2); ++page)
        pages.append(page);
    if (m_totalPages > 1 && !pages.contains(m_totalPages)) pages.append(m_totalPages);
    std::sort(pages.begin(), pages.end());

    auto addButton = [this](const QString &text, int page, bool active, bool enabled = true) {
        auto *button = new QPushButton(text, m_paginationWidget);
        button->setCursor(enabled ? Qt::PointingHandCursor : Qt::ArrowCursor);
        button->setFixedSize(text == QStringLiteral("‹") || text == QStringLiteral("›") ? 32 : 34, 31);
        button->setEnabled(enabled);
        button->setStyleSheet(active
            ? QStringLiteral("QPushButton{color:#fff;background:rgba(111,84,210,0.78);border:1px solid #a897ff;border-radius:8px;font-size:10px;font-weight:800;}")
            : QStringLiteral("QPushButton{color:#bdc5d5;background:rgba(18,24,40,0.72);border:1px solid rgba(98,110,138,0.3);border-radius:8px;font-size:10px;font-weight:650;} QPushButton:hover{color:#fff;border-color:#9278ff;} QPushButton:disabled{color:#596176;background:transparent;border-color:transparent;}"));
        if (enabled) connect(button, &QPushButton::clicked, this, [this, page]() { goToCatalogPage(page); });
        m_paginationLayout->addWidget(button);
    };
    addButton(QStringLiteral("‹"), m_currentPage - 1, false, m_currentPage > 1);
    int previous = 0;
    for (int page : pages) {
        if (previous && page - previous > 1) {
            auto *ellipsis = new QLabel(QStringLiteral("…"), m_paginationWidget);
            ellipsis->setStyleSheet(QStringLiteral("color:#768199;padding:0 2px;"));
            m_paginationLayout->addWidget(ellipsis);
        }
        addButton(QString::number(page), page, page == m_currentPage);
        previous = page;
    }
    addButton(QStringLiteral("›"), m_currentPage + 1, false, m_currentPage < m_totalPages);
    m_paginationWidget->setVisible(m_totalPages > 1);
}

void ModrinthModsPage::searchProjects() {
    if (m_searchReply) {
        QNetworkReply *previousReply = m_searchReply;
        m_searchReply = nullptr;
        m_loading = false;
        previousReply->abort();
    }
    m_offset = (m_currentPage - 1) * 12;
    while (QLayoutItem *item = m_resultsLayout->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }

    QJsonArray projectFacet;
    projectFacet.append(QStringLiteral("project_type:%1").arg(m_projectType));
    QJsonArray facets;
    facets.append(projectFacet);
    QUrl url(kApiRoot + QStringLiteral("/search"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("query"), m_searchEdit->text().trimmed());
    query.addQueryItem(QStringLiteral("facets"), QString::fromUtf8(QJsonDocument(facets).toJson(QJsonDocument::Compact)));
    query.addQueryItem(QStringLiteral("index"), m_sortCombo->currentData().toString());
    query.addQueryItem(QStringLiteral("limit"), QStringLiteral("12"));
    query.addQueryItem(QStringLiteral("offset"), QString::number(m_offset));
    url.setQuery(query);

    m_loading = true;
    m_paginationWidget->setEnabled(false);
    m_statusLabel->setText(QStringLiteral("Consultando o catálogo…"));
    const int requestedPage = m_currentPage;
    QNetworkReply *reply = m_network->get(apiRequest(url));
    m_searchReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, requestedPage]() {
        if (m_searchReply != reply) {
            reply->deleteLater();
            return;
        }
        const QByteArray body = reply->readAll();
        const auto error = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();
        if (m_searchReply == reply) m_searchReply = nullptr;
        m_loading = false;
        m_paginationWidget->setEnabled(true);
        if (error != QNetworkReply::NoError) {
            m_statusLabel->setText(QStringLiteral("Não foi possível acessar o Modrinth."));
            auto *errorLabel = new QLabel(QStringLiteral("Falha na conexão: %1").arg(errorText), m_resultsWidget);
            errorLabel->setWordWrap(true);
            errorLabel->setStyleSheet(QStringLiteral("color:#fca5a5;padding:20px;"));
            m_resultsLayout->addWidget(errorLabel, 0, 0, 1, 3);
            m_paginationWidget->hide();
            return;
        }
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            showApiError(QStringLiteral("O Modrinth retornou uma resposta que não consegui ler."));
            return;
        }
        const QJsonObject result = document.object();
        const QJsonArray hits = result.value(QStringLiteral("hits")).toArray();
        if (requestedPage != m_currentPage) return;
        for (int i = 0; i < hits.size(); ++i)
            addProjectCard(hits.at(i).toObject(), i);
        m_offset += hits.size();
        const int total = result.value(QStringLiteral("total_hits")).toInt();
        m_totalPages = qMax(1, (total + 11) / 12);
        if (m_currentPage > m_totalPages) m_currentPage = m_totalPages;
        m_statusLabel->setText(QStringLiteral("%1 resultados  ·  página %2 de %3").arg(total).arg(m_currentPage).arg(m_totalPages));
        rebuildPagination(total);
        if (hits.isEmpty()) {
            auto *empty = new QLabel(QStringLiteral("Nenhum resultado nesta categoria. Tente outra busca."), m_resultsWidget);
            empty->setAlignment(Qt::AlignCenter);
            empty->setStyleSheet(QStringLiteral("color:#a9b4d0;padding:30px;font-size:14px;"));
            m_resultsLayout->addWidget(empty, 0, 0, 1, 3);
        }
    });
}

void ModrinthModsPage::addProjectCard(const QJsonObject &project, int index) {
    const int row = index / 3;
    const int column = index % 3;
    auto *card = new ClickableProjectCard(m_resultsWidget);
    card->setObjectName(QStringLiteral("modrinthProjectCard"));
    card->setMinimumHeight(218);
    card->setStyleSheet(QStringLiteral("QFrame#modrinthProjectCard{background:rgba(19,24,40,0.47);border:1px solid rgba(112,124,151,0.25);border-radius:13px;} QFrame#modrinthProjectCard:hover{border:1px solid rgba(157,137,255,0.8);background:rgba(34,31,58,0.65);}"));
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(13, 12, 13, 11);
    layout->setSpacing(8);

    auto *top = new QHBoxLayout();
    top->setSpacing(11);
    auto *icon = new QLabel(card);
    icon->setFixedSize(52, 52);
    icon->setAlignment(Qt::AlignCenter);
    icon->setAttribute(Qt::WA_TransparentForMouseEvents);
    icon->setStyleSheet(QStringLiteral("background:rgba(10,13,25,0.42);border:1px solid rgba(128,111,197,0.23);border-radius:12px;color:#b7a7ff;font-size:9px;font-weight:800;"));
    const QString fallback = m_projectType == QStringLiteral("mod") ? QStringLiteral("MOD")
        : m_projectType == QStringLiteral("resourcepack") ? QStringLiteral("TEXT")
        : m_projectType == QStringLiteral("shader") ? QStringLiteral("SHDR") : QStringLiteral("PACK");
    icon->setText(fallback);
    top->addWidget(icon);

    auto *titleColumn = new QVBoxLayout();
    titleColumn->setSpacing(2);
    auto *title = new QLabel(project.value(QStringLiteral("title")).toString(), card);
    title->setAttribute(Qt::WA_TransparentForMouseEvents);
    title->setStyleSheet(QStringLiteral("color:#f4f5fa;font-size:13px;font-weight:750;"));
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    title->setMaximumHeight(38);
    titleColumn->addWidget(title);
    const QString author = project.value(QStringLiteral("author")).toString();
    auto *authorLabel = new QLabel(author.isEmpty() ? QStringLiteral("Projeto do Modrinth") : author, card);
    authorLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    authorLabel->setStyleSheet(QStringLiteral("color:#909bb1;font-size:10px;"));
    authorLabel->setTextFormat(Qt::PlainText);
    titleColumn->addWidget(authorLabel);
    top->addLayout(titleColumn, 1);
    layout->addLayout(top);

    auto *description = new QLabel(project.value(QStringLiteral("description")).toString(), card);
    description->setAttribute(Qt::WA_TransparentForMouseEvents);
    description->setWordWrap(true);
    description->setMaximumHeight(50);
    description->setStyleSheet(QStringLiteral("color:#c1c8d6;font-size:11px;"));
    description->setTextFormat(Qt::PlainText);
    layout->addWidget(description);

    const QStringList versions = supportedMinecraftVersions(project.value(QStringLiteral("versions")).toArray());
    auto *versionLabel = new QLabel(versions.isEmpty() ? QStringLiteral("Versões do Minecraft: veja detalhes")
                                                       : QStringLiteral("Minecraft: %1").arg(versions.join(QStringLiteral(", "))), card);
    versionLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    versionLabel->setStyleSheet(QStringLiteral("color:#9ea9bd;font-size:10px;"));
    versionLabel->setWordWrap(true);
    QStringList allVersions;
    for (const QJsonValue &version : project.value(QStringLiteral("versions")).toArray())
        allVersions.append(version.toString());
    versionLabel->setToolTip(QStringLiteral("Versões de Minecraft compatíveis: %1").arg(allVersions.join(QStringLiteral(", "))));
    layout->addWidget(versionLabel);

    auto *stats = new QLabel(readableCount(project.value(QStringLiteral("downloads")).toVariant().toLongLong()), card);
    stats->setAttribute(Qt::WA_TransparentForMouseEvents);
    stats->setStyleSheet(QStringLiteral("color:#94a3b8;font-size:10px;"));
    layout->addWidget(stats);
    layout->addStretch(1);

    auto *cardActions = new QHBoxLayout();
    cardActions->setSpacing(7);
    auto *detailsButton = new QPushButton(QStringLiteral("Ver detalhes"), card);
    detailsButton->setCursor(Qt::PointingHandCursor);
    detailsButton->setFixedHeight(32);
    detailsButton->setStyleSheet(QStringLiteral("QPushButton{color:#c7cce0;background:rgba(20,25,40,0.62);border:1px solid rgba(104,116,146,0.42);border-radius:8px;padding:0 10px;font-size:10px;font-weight:650;} QPushButton:hover{color:white;border-color:#9278ff;}"));
    connect(detailsButton, &QPushButton::clicked, this, [this, project, type = m_projectType]() { openProjectDetails(project, type); });
    cardActions->addWidget(detailsButton, 1);
    auto *downloadButton = new QPushButton(QStringLiteral("↓  Baixar"), card);
    downloadButton->setCursor(Qt::PointingHandCursor);
    downloadButton->setFixedHeight(32);
    downloadButton->setStyleSheet(QStringLiteral("QPushButton{color:#fff;background:rgba(100,74,190,0.72);border:1px solid rgba(167,145,255,0.64);border-radius:8px;padding:0 11px;font-size:10px;font-weight:750;} QPushButton:hover{background:rgba(125,94,220,0.9);border-color:#c5b8ff;}"));
    connect(downloadButton, &QPushButton::clicked, this, [this, project, type = m_projectType]() {
        if (type == QStringLiteral("modpack")) openModrinthPackVersionDialog(project);
        else openQuickDownloadDialog(project, type);
    });
    cardActions->addWidget(downloadButton);
    layout->addLayout(cardActions);
    m_resultsLayout->addWidget(card, row, column);

    const QString type = m_projectType;
    card->clicked = [this, project, type]() { openProjectDetails(project, type); };

    const QUrl iconUrl(project.value(QStringLiteral("icon_url")).toString());
    if (iconUrl.isValid() && iconUrl.scheme() == QStringLiteral("https")) {
        QNetworkReply *reply = m_network->get(apiRequest(iconUrl));
        const QPointer<QLabel> safeIcon(icon);
        connect(reply, &QNetworkReply::finished, this, [reply, safeIcon]() {
            const QByteArray bytes = reply->readAll();
            const bool ok = reply->error() == QNetworkReply::NoError;
            reply->deleteLater();
            if (ok && safeIcon) {
                const QPixmap pixmap = projectIconPixmap(bytes, safeIcon->size() - QSize(8, 8));
                if (!pixmap.isNull()) {
                    safeIcon->setText(QString());
                    safeIcon->setPixmap(pixmap);
                }
            }
        });
    }
}

void ModrinthModsPage::setupDetailsPage() {
    m_detailsPage = new QWidget(m_pageStack);
    m_detailsPage->setObjectName(QStringLiteral("modrinthDetailsPage"));
    auto *root = new QVBoxLayout(m_detailsPage);
    root->setContentsMargins(2, 1, 2, 2);
    root->setSpacing(12);

    auto *topbar = new QHBoxLayout();
    auto *backButton = new QPushButton(QStringLiteral("‹  Voltar ao catálogo"), m_detailsPage);
    backButton->setCursor(Qt::PointingHandCursor);
    backButton->setStyleSheet(QStringLiteral("QPushButton{color:#c5cce0;background:transparent;border:0;padding:5px 2px;font-size:11px;font-weight:650;text-align:left;} QPushButton:hover{color:#c5b7ff;}"));
    connect(backButton, &QPushButton::clicked, this, [this]() { m_pageStack->setCurrentWidget(m_catalogPage); });
    topbar->addWidget(backButton);
    topbar->addStretch(1);
    auto *openPageButton = new QPushButton(QStringLiteral("Abrir no Modrinth  ↗"), m_detailsPage);
    openPageButton->setCursor(Qt::PointingHandCursor);
    openPageButton->setStyleSheet(QStringLiteral("QPushButton{color:#b8addf;background:rgba(43,39,68,0.5);border:1px solid rgba(135,119,190,0.35);border-radius:8px;padding:7px 11px;font-size:10px;font-weight:650;} QPushButton:hover{color:white;border-color:#9278ff;}"));
    connect(openPageButton, &QPushButton::clicked, this, [this]() {
        const QString slug = m_activeProject.value(QStringLiteral("slug")).toString();
        if (!slug.isEmpty())
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://modrinth.com/%1/%2").arg(m_activeProjectType, slug)));
    });
    topbar->addWidget(openPageButton);
    root->addLayout(topbar);

    auto *hero = new QFrame(m_detailsPage);
    hero->setStyleSheet(QStringLiteral("QFrame{background:rgba(22,26,42,0.55);border:1px solid rgba(113,124,151,0.27);border-radius:14px;}"));
    auto *heroLayout = new QHBoxLayout(hero);
    heroLayout->setContentsMargins(17, 15, 17, 15);
    heroLayout->setSpacing(14);
    m_detailIcon = new QLabel(hero);
    m_detailIcon->setFixedSize(76, 76);
    m_detailIcon->setAlignment(Qt::AlignCenter);
    m_detailIcon->setStyleSheet(QStringLiteral("background:rgba(7,11,22,0.55);border:1px solid rgba(132,111,207,0.28);border-radius:15px;color:#b7a7ff;font-size:11px;font-weight:800;"));
    heroLayout->addWidget(m_detailIcon);
    auto *heroText = new QVBoxLayout();
    heroText->setSpacing(5);
    m_detailTitle = new QLabel(m_detailsPage);
    m_detailTitle->setWordWrap(true);
    m_detailTitle->setStyleSheet(QStringLiteral("color:#f7f7fb;font-size:20px;font-weight:750;"));
    heroText->addWidget(m_detailTitle);
    m_detailAuthor = new QLabel(m_detailsPage);
    m_detailAuthor->setStyleSheet(QStringLiteral("color:#a3aec2;font-size:11px;"));
    heroText->addWidget(m_detailAuthor);
    m_detailStats = new QLabel(m_detailsPage);
    m_detailStats->setStyleSheet(QStringLiteral("color:#8f9ab0;font-size:10px;"));
    heroText->addWidget(m_detailStats);
    heroLayout->addLayout(heroText, 1);
    root->addWidget(hero);

    auto *tabs = new QHBoxLayout();
    tabs->setSpacing(7);
    m_descriptionTab = new QPushButton(QStringLiteral("Descrição"), m_detailsPage);
    m_filesTab = new QPushButton(QStringLiteral("Files  ·  Versões"), m_detailsPage);
    for (QPushButton *tab : {m_descriptionTab, m_filesTab}) {
        tab->setCheckable(true);
        tab->setCursor(Qt::PointingHandCursor);
        tab->setStyleSheet(QStringLiteral("QPushButton{color:#aeb8cb;background:rgba(15,20,36,0.56);border:1px solid rgba(94,107,139,0.32);border-radius:8px;padding:8px 13px;font-size:11px;font-weight:650;} QPushButton:checked{color:#eeeaff;background:rgba(91,69,168,0.38);border-color:rgba(154,133,255,0.65);}"));
        tabs->addWidget(tab);
    }
    tabs->addStretch(1);
    root->addLayout(tabs);

    m_detailTabs = new QStackedWidget(m_detailsPage);
    m_detailDescription = new QTextBrowser(m_detailTabs);
    m_detailDescription->setOpenLinks(false);
    m_detailDescription->setOpenExternalLinks(false);
    m_detailDescription->setFrameShape(QFrame::NoFrame);
    m_detailDescription->setStyleSheet(QStringLiteral("QTextBrowser{color:#d3d8e4;background:rgba(17,21,35,0.46);border:1px solid rgba(106,117,143,0.22);border-radius:12px;padding:14px;font-size:12px;} QScrollBar:vertical{background:transparent;width:8px;margin:3px;} QScrollBar::handle:vertical{background:rgba(133,145,174,0.35);border-radius:4px;min-height:24px;} QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}"));
    m_detailDescription->document()->setDefaultStyleSheet(QStringLiteral("body{color:#d3d8e4;font-family:'Segoe UI';font-size:12px;} h1,h2,h3{color:#f0edff;} a{color:#ad9bff;} code,pre{background:#202338;color:#e6e1ff;}"));
    connect(m_detailDescription, &QTextBrowser::anchorClicked, this, [](const QUrl &url) {
        if (url.scheme() == QStringLiteral("https")) QDesktopServices::openUrl(url);
    });
    m_detailTabs->addWidget(m_detailDescription);

    auto *filesPage = new QWidget(m_detailTabs);
    auto *filesLayout = new QVBoxLayout(filesPage);
    filesLayout->setContentsMargins(0, 0, 0, 0);
    filesLayout->setSpacing(8);
    auto *fileHeading = new QLabel(QStringLiteral("Todas as versões  ·  mais recentes primeiro"), filesPage);
    fileHeading->setStyleSheet(QStringLiteral("color:#c7cde0;font-size:11px;font-weight:700;padding:2px 3px;"));
    filesLayout->addWidget(fileHeading);
    auto *filters = new QHBoxLayout();
    filters->setSpacing(8);
    m_loaderFilter = new QComboBox(filesPage);
    m_loaderFilter->setObjectName(QStringLiteral("versionLoaderFilter"));
    m_loaderFilter->setStyleSheet(QStringLiteral("QComboBox{color:#e5e7ef;background:rgba(21,26,42,0.82);border:1px solid rgba(99,110,137,0.4);border-radius:8px;padding:7px 9px;font-size:10px;} QComboBox QAbstractItemView{color:#e5e7ef;background:#1b2031;selection-background-color:#5742a5;}"));
    filters->addWidget(m_loaderFilter, 1);
    m_gameVersionFilter = new QComboBox(filesPage);
    m_gameVersionFilter->setObjectName(QStringLiteral("versionGameFilter"));
    m_gameVersionFilter->setStyleSheet(QStringLiteral("QComboBox{color:#e5e7ef;background:rgba(21,26,42,0.82);border:1px solid rgba(99,110,137,0.4);border-radius:8px;padding:7px 9px;font-size:10px;} QComboBox QAbstractItemView{color:#e5e7ef;background:#1b2031;selection-background-color:#5742a5;}"));
    filters->addWidget(m_gameVersionFilter, 1);
    filesLayout->addLayout(filters);
    connect(m_loaderFilter, &QComboBox::currentIndexChanged, this, [this]() { renderProjectFiles(true); });
    connect(m_gameVersionFilter, &QComboBox::currentIndexChanged, this, [this]() { renderProjectFiles(true); });
    auto *filesScroll = new QScrollArea(filesPage);
    filesScroll->setWidgetResizable(true);
    filesScroll->setFrameShape(QFrame::NoFrame);
    filesScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    filesScroll->setStyleSheet(QStringLiteral("QScrollArea{background:transparent;} QScrollBar:vertical{background:transparent;width:8px;margin:3px;} QScrollBar::handle:vertical{background:rgba(133,145,174,0.35);border-radius:4px;min-height:24px;} QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}"));
    m_versionsWidget = new QWidget(filesScroll);
    m_versionsWidget->setStyleSheet(QStringLiteral("background:transparent;"));
    m_versionsLayout = new QVBoxLayout(m_versionsWidget);
    m_versionsLayout->setContentsMargins(2, 2, 8, 8);
    m_versionsLayout->setSpacing(8);
    m_versionsLayout->setAlignment(Qt::AlignTop);
    filesScroll->setWidget(m_versionsWidget);
    filesLayout->addWidget(filesScroll, 1);
    m_loadMoreVersionsButton = new QPushButton(QStringLiteral("Carregar mais versões"), filesPage);
    m_loadMoreVersionsButton->setCursor(Qt::PointingHandCursor);
    m_loadMoreVersionsButton->setStyleSheet(QStringLiteral("QPushButton{color:#ded7ff;background:rgba(84,62,158,0.5);border:1px solid rgba(151,126,243,0.55);border-radius:8px;padding:7px 12px;font-size:10px;font-weight:700;} QPushButton:hover{background:rgba(112,86,202,0.66);}"));
    connect(m_loadMoreVersionsButton, &QPushButton::clicked, this, [this]() { renderProjectFiles(false); });
    filesLayout->addWidget(m_loadMoreVersionsButton, 0, Qt::AlignHCenter);
    m_detailTabs->addWidget(filesPage);
    root->addWidget(m_detailTabs, 1);

    m_detailStatus = new QLabel(m_detailsPage);
    m_detailStatus->setStyleSheet(QStringLiteral("color:#94a0b5;font-size:10px;padding:0 3px;"));
    root->addWidget(m_detailStatus);
    connect(m_descriptionTab, &QPushButton::clicked, this, [this]() {
        m_detailDescription->setVisible(true);
        m_detailTabs->setCurrentIndex(0);
        m_descriptionTab->setChecked(true);
        m_filesTab->setChecked(false);
    });
    connect(m_filesTab, &QPushButton::clicked, this, [this]() {
        m_detailTabs->setCurrentIndex(1);
        m_descriptionTab->setChecked(false);
        m_filesTab->setChecked(true);
    });
    m_descriptionTab->setChecked(true);
    m_pageStack->addWidget(m_detailsPage);
}

void ModrinthModsPage::openProjectDetails(const QJsonObject &project, const QString &projectType) {
    m_activeProject = project;
    m_activeProjectType = projectType;
    const QString projectId = project.value(QStringLiteral("project_id")).toString(project.value(QStringLiteral("id")).toString());
    if (projectId.isEmpty()) {
        showApiError(QStringLiteral("O Modrinth não informou o identificador deste projeto."));
        return;
    }
    const int requestId = ++m_detailRequestId;
    m_detailTitle->setText(project.value(QStringLiteral("title")).toString());
    m_detailAuthor->setText(QStringLiteral("por %1").arg(project.value(QStringLiteral("author")).toString(QStringLiteral("criador do Modrinth"))));
    m_detailStats->setText(readableCount(project.value(QStringLiteral("downloads")).toVariant().toLongLong()));
    const QString badge = projectType == QStringLiteral("mod") ? QStringLiteral("MOD")
        : projectType == QStringLiteral("resourcepack") ? QStringLiteral("TEXTURA")
        : projectType == QStringLiteral("shader") ? QStringLiteral("SHADER") : QStringLiteral("MODPACK");
    m_detailIcon->setPixmap(QPixmap());
    m_detailIcon->setText(badge);
    m_detailStatus->setText(QStringLiteral("Carregando descrição e versões…"));
    m_detailDescription->setMarkdown(project.value(QStringLiteral("description")).toString());
    m_detailTabs->setCurrentIndex(0);
    m_descriptionTab->setChecked(true);
    m_filesTab->setChecked(false);
    while (QLayoutItem *item = m_versionsLayout->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    m_allProjectVersions = QJsonArray();
    m_loaderFilter->clear();
    m_loaderFilter->addItem(QStringLiteral("Todos os loaders"), QString());
    m_gameVersionFilter->clear();
    m_gameVersionFilter->addItem(QStringLiteral("Todas as versões"), QString());
    m_loadMoreVersionsButton->hide();
    auto *loading = new QLabel(QStringLiteral("Buscando versões publicadas…"), m_versionsWidget);
    loading->setStyleSheet(QStringLiteral("color:#9da8bd;padding:16px;"));
    m_versionsLayout->addWidget(loading);
    m_pageStack->setCurrentWidget(m_detailsPage);

    loadProjectFiles(projectId, requestId);
    const QUrl detailUrl(kApiRoot + QStringLiteral("/project/%1").arg(QString::fromUtf8(QUrl::toPercentEncoding(projectId))));
    QNetworkReply *detailReply = m_network->get(apiRequest(detailUrl));
    connect(detailReply, &QNetworkReply::finished, this, [this, detailReply, requestId, projectId]() {
        const QByteArray body = detailReply->readAll();
        const auto error = detailReply->error();
        detailReply->deleteLater();
        if (requestId != m_detailRequestId) return;
        if (error != QNetworkReply::NoError) return;
        const QJsonDocument document = QJsonDocument::fromJson(body);
        if (!document.isObject()) return;
        const QJsonObject details = document.object();
        const QString fullDescription = details.value(QStringLiteral("body")).toString();
        if (!fullDescription.trimmed().isEmpty())
            m_detailDescription->setMarkdown(fullDescription);
        const QString author = details.value(QStringLiteral("team")).toString();
        if (!author.isEmpty()) m_detailAuthor->setText(QStringLiteral("equipe %1").arg(author));
        m_detailStats->setText(QStringLiteral("%1  ·  %2 downloads")
            .arg(details.value(QStringLiteral("followers")).toInt())
            .arg(QString::number(details.value(QStringLiteral("downloads")).toVariant().toLongLong())));

        const QUrl iconUrl(details.value(QStringLiteral("icon_url")).toString());
        if (!iconUrl.isValid() || iconUrl.scheme() != QStringLiteral("https")) return;
        QNetworkReply *iconReply = m_network->get(apiRequest(iconUrl));
        const QPointer<QLabel> safeIcon(m_detailIcon);
        connect(iconReply, &QNetworkReply::finished, this, [iconReply, safeIcon, requestId]() {
            const QByteArray iconBytes = iconReply->readAll();
            const bool ok = iconReply->error() == QNetworkReply::NoError;
            iconReply->deleteLater();
            if (ok && safeIcon && requestId == safeIcon->property("detailRequestId").toInt()) {
                const QPixmap pixmap = projectIconPixmap(iconBytes, safeIcon->size() - QSize(8, 8));
                if (!pixmap.isNull()) {
                    safeIcon->setText(QString());
                    safeIcon->setPixmap(pixmap);
                }
            }
        });
    });
    m_detailIcon->setProperty("detailRequestId", requestId);
}

void ModrinthModsPage::loadProjectFiles(const QString &projectId, int requestId) {
    QUrl url(kApiRoot + QStringLiteral("/project/%1/version").arg(QString::fromUtf8(QUrl::toPercentEncoding(projectId))));
    QUrlQuery query;
    // Changelogs can make the response very large for projects with hundreds of files.
    query.addQueryItem(QStringLiteral("include_changelog"), QStringLiteral("false"));
    url.setQuery(query);
    QNetworkReply *reply = m_network->get(apiRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, requestId]() {
        const QByteArray body = reply->readAll();
        const auto error = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();
        if (requestId != m_detailRequestId) return;
        if (error != QNetworkReply::NoError) {
            m_detailStatus->setText(QStringLiteral("Falha ao carregar as versões: %1").arg(errorText));
            populateProjectFiles(QJsonArray());
            return;
        }
        const QJsonDocument document = QJsonDocument::fromJson(body);
        if (!document.isArray()) {
            m_detailStatus->setText(QStringLiteral("A resposta de versões do Modrinth veio em um formato inesperado."));
            populateProjectFiles(QJsonArray());
            return;
        }
        populateProjectFiles(document.array());
        m_detailStatus->setText(QStringLiteral("%1 versões encontradas.").arg(document.array().size()));
    });
}

void ModrinthModsPage::populateProjectFiles(const QJsonArray &versions) {
    m_allProjectVersions = versions;
    QStringList loaders;
    QStringList gameVersions;
    for (const QJsonValue &value : versions) {
        const QJsonObject version = value.toObject();
        for (const QJsonValue &loader : version.value(QStringLiteral("loaders")).toArray()) {
            const QString id = loader.toString().trimmed().toLower();
            if (m_activeProjectType == QStringLiteral("mod") &&
                (id == QStringLiteral("vanilla") || id == QStringLiteral("minecraft"))) continue;
            if (!id.isEmpty() && !loaders.contains(id)) loaders.append(id);
        }
        for (const QJsonValue &game : version.value(QStringLiteral("game_versions")).toArray()) {
            const QString id = game.toString().trimmed();
            if (!id.isEmpty() && !gameVersions.contains(id)) gameVersions.append(id);
        }
    }
    std::sort(loaders.begin(), loaders.end());
    m_loaderFilter->blockSignals(true);
    m_loaderFilter->clear();
    m_loaderFilter->addItem(QStringLiteral("Todos os loaders"), QString());
    for (const QString &loader : loaders) {
        QString label = loader;
        if (!label.isEmpty()) label[0] = label[0].toUpper();
        m_loaderFilter->addItem(label, loader);
    }
    m_loaderFilter->setVisible(m_activeProjectType == QStringLiteral("mod"));
    m_loaderFilter->blockSignals(false);
    m_gameVersionFilter->blockSignals(true);
    m_gameVersionFilter->clear();
    m_gameVersionFilter->addItem(QStringLiteral("Todas as versões"), QString());
    for (const QString &version : gameVersions)
        m_gameVersionFilter->addItem(version, version);
    m_gameVersionFilter->blockSignals(false);
    renderProjectFiles(true);
}

void ModrinthModsPage::renderProjectFiles(bool reset) {
    if (reset) {
        m_visibleVersionCount = 40;
        while (QLayoutItem *item = m_versionsLayout->takeAt(0)) {
            if (item->widget()) item->widget()->deleteLater();
            delete item;
        }
    } else {
        m_visibleVersionCount += 40;
    }

    const QString selectedLoader = m_loaderFilter->currentData().toString();
    const QString selectedGameVersion = m_gameVersionFilter->currentData().toString();
    QJsonArray filtered;
    for (const QJsonValue &value : m_allProjectVersions) {
        const QJsonObject version = value.toObject();
        bool matches = selectedGameVersion.isEmpty();
        if (!matches) {
            for (const QJsonValue &game : version.value(QStringLiteral("game_versions")).toArray()) {
                if (game.toString() == selectedGameVersion) { matches = true; break; }
            }
        }
        if (matches && !selectedLoader.isEmpty()) {
            matches = false;
            for (const QJsonValue &loader : version.value(QStringLiteral("loaders")).toArray()) {
                if (loader.toString().compare(selectedLoader, Qt::CaseInsensitive) == 0) { matches = true; break; }
            }
        }
        if (matches) filtered.append(version);
    }

    if (filtered.isEmpty()) {
        auto *empty = new QLabel(m_allProjectVersions.isEmpty()
            ? QStringLiteral("Nenhuma versão disponível para este projeto.")
            : QStringLiteral("Nenhuma versão corresponde a esses filtros."), m_versionsWidget);
        empty->setWordWrap(true);
        empty->setStyleSheet(QStringLiteral("color:#9da8bd;padding:16px;"));
        m_versionsLayout->addWidget(empty);
        m_loadMoreVersionsButton->hide();
        return;
    }
    const int begin = reset ? 0 : m_versionsLayout->count();
    const int end = qMin(m_visibleVersionCount, filtered.size());
    for (int i = begin; i < end; ++i)
        appendProjectVersionRow(filtered.at(i).toObject());
    m_visibleVersionCount = end;
    m_loadMoreVersionsButton->setVisible(end < filtered.size());
}

void ModrinthModsPage::appendProjectVersionRow(const QJsonObject &version) {
    auto *row = new QFrame(m_versionsWidget);
    row->setObjectName(QStringLiteral("modrinthVersionRow"));
    row->setStyleSheet(QStringLiteral("QFrame#modrinthVersionRow{background:rgba(21,26,42,0.63);border:1px solid rgba(99,110,137,0.25);border-radius:11px;}"));
    auto *rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(12, 10, 12, 10);
    rowLayout->setSpacing(11);
    auto *info = new QVBoxLayout();
    info->setSpacing(4);
    auto *versionName = new QLabel(QStringLiteral("Versão do mod  %1")
        .arg(version.value(QStringLiteral("version_number")).toString()), row);
    versionName->setStyleSheet(QStringLiteral("color:#f2efff;font-size:12px;font-weight:750;"));
    info->addWidget(versionName);
    QStringList metadata;
    QStringList gameVersions;
    for (const QJsonValue &game : version.value(QStringLiteral("game_versions")).toArray()) gameVersions.append(game.toString());
    const QString selectedGameVersion = m_gameVersionFilter->currentData().toString();
    const QString displayedGameVersion = !selectedGameVersion.isEmpty()
        ? selectedGameVersion : (gameVersions.isEmpty() ? QString() : gameVersions.first());
    if (!displayedGameVersion.isEmpty())
        metadata.append(QStringLiteral("Minecraft %1").arg(displayedGameVersion));
    QStringList loaders;
    for (const QJsonValue &loader : version.value(QStringLiteral("loaders")).toArray()) loaders.append(loader.toString());
    if (!loaders.isEmpty() && m_activeProjectType == QStringLiteral("mod")) metadata.append(loaders.join(QStringLiteral(" / ")));
    auto *meta = new QLabel(metadata.join(QStringLiteral("   ·   ")), row);
    meta->setWordWrap(true);
    meta->setStyleSheet(QStringLiteral("color:#9aa6bb;font-size:10px;"));
    info->addWidget(meta);
    rowLayout->addLayout(info, 1);
    auto *downloadButton = new QPushButton(QStringLiteral("Baixar"), row);
    downloadButton->setCursor(Qt::PointingHandCursor);
    downloadButton->setFixedSize(82, 34);
    downloadButton->setStyleSheet(QStringLiteral("QPushButton{color:#f0edff;background:rgba(101,76,190,0.62);border:1px solid rgba(157,137,255,0.62);border-radius:8px;font-size:10px;font-weight:700;} QPushButton:hover{background:rgba(128,98,220,0.82);border-color:#b9a9ff;}"));
    connect(downloadButton, &QPushButton::clicked, this, [this, version]() { requestVersionDownload(version); });
    rowLayout->addWidget(downloadButton);
    m_versionsLayout->addWidget(row);
}

void ModrinthModsPage::openQuickDownloadDialog(const QJsonObject &project, const QString &projectType) {
    const QVector<Modpack> packs = ModpackManager::loadModpacks();
    QVector<Modpack> availablePacks;
    for (const Modpack &pack : packs) {
        const QString loader = pack.modLoader.trimmed().toLower();
        if (projectType == QStringLiteral("mod") &&
            (loader == QStringLiteral("vanilla") || loader == QStringLiteral("minecraft"))) continue;
        availablePacks.append(pack);
    }
    if (availablePacks.isEmpty()) {
        GoatUi::showThemedMessage(this,
            projectType == QStringLiteral("mod") ? QStringLiteral("Nenhum modpack compatível") : QStringLiteral("Crie um modpack primeiro"),
            projectType == QStringLiteral("mod")
                ? QStringLiteral("Mods precisam de um loader como Fabric, Quilt, Forge ou NeoForge. Crie ou escolha um modpack com loader para continuar.")
                : QStringLiteral("Crie um modpack na tela inicial antes de baixar texturas ou shaders."));
        return;
    }
    QDialog dialog(this);
    dialog.setMinimumWidth(430);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(18, 16, 18, 15);
    layout->setSpacing(11);
    GoatUi::addThemedDialogHeader(&dialog, layout, QStringLiteral("Baixar conteúdo"));
    auto *hero = new QHBoxLayout();
    hero->setSpacing(13);
    auto *icon = new QLabel(&dialog);
    icon->setFixedSize(64, 64);
    icon->setAlignment(Qt::AlignCenter);
    icon->setText(projectType == QStringLiteral("mod") ? QStringLiteral("MOD")
        : projectType == QStringLiteral("resourcepack") ? QStringLiteral("TEXT") : QStringLiteral("SHDR"));
    icon->setStyleSheet(QStringLiteral("background:rgba(67,52,117,0.5);border:1px solid rgba(151,126,243,0.5);border-radius:14px;color:#c7baff;font-size:10px;font-weight:800;"));
    hero->addWidget(icon);
    auto *titleColumn = new QVBoxLayout();
    titleColumn->setSpacing(4);
    auto *title = new QLabel(project.value(QStringLiteral("title")).toString(), &dialog);
    title->setWordWrap(true);
    title->setStyleSheet(QStringLiteral("font-size:16px;font-weight:750;color:#fff;"));
    titleColumn->addWidget(title);
    auto *hint = new QLabel(QStringLiteral("Escolha em qual modpack instalar"), &dialog);
    hint->setStyleSheet(QStringLiteral("font-size:11px;color:#aab3c7;"));
    titleColumn->addWidget(hint);
    hero->addLayout(titleColumn, 1);
    layout->addLayout(hero);
    auto *combo = new QComboBox(&dialog);
    combo->setStyleSheet(QStringLiteral("QComboBox{color:#f2f3f8;background:#20243a;border:1px solid #515875;border-radius:9px;padding:10px;} QComboBox QAbstractItemView{color:#f2f3f8;background:#20243a;selection-background-color:#6149b5;}"));
    for (const Modpack &pack : availablePacks)
        combo->addItem(QStringLiteral("%1   ·   Minecraft %2   ·   %3").arg(pack.name, pack.gameVersion, pack.modLoader),
                       pack.id.isEmpty() ? pack.name : pack.id);
    layout->addWidget(combo);
    auto *actions = new QHBoxLayout();
    actions->addStretch();
    auto *continueButton = GoatUi::makeDialogAction(QStringLiteral("Ver versões compatíveis"), true, &dialog);
    connect(continueButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    actions->addWidget(continueButton);
    layout->addLayout(actions);

    const QUrl iconUrl(project.value(QStringLiteral("icon_url")).toString());
    if (iconUrl.isValid() && iconUrl.scheme() == QStringLiteral("https")) {
        QNetworkReply *imageReply = m_network->get(apiRequest(iconUrl));
        const QPointer<QLabel> safeIcon(icon);
        connect(imageReply, &QNetworkReply::finished, this, [imageReply, safeIcon]() {
            const QByteArray data = imageReply->readAll();
            const bool ok = imageReply->error() == QNetworkReply::NoError;
            imageReply->deleteLater();
            if (ok && safeIcon) {
                const QPixmap pixmap = projectIconPixmap(data, safeIcon->size() - QSize(8, 8));
                if (!pixmap.isNull()) { safeIcon->setText(QString()); safeIcon->setPixmap(pixmap); }
            }
        });
    }
    if (dialog.exec() != QDialog::Accepted) return;
    const QString selectedId = combo->currentData().toString();
    const auto selected = std::find_if(availablePacks.cbegin(), availablePacks.cend(), [&selectedId](const Modpack &pack) {
        return (pack.id.isEmpty() ? pack.name : pack.id) == selectedId;
    });
    if (selected != availablePacks.cend()) requestCompatibleProjectDownload(project, projectType, *selected);
}

void ModrinthModsPage::requestCompatibleProjectDownload(const QJsonObject &project,
                                                        const QString &projectType,
                                                        const Modpack &pack) {
    const QString projectId = project.value(QStringLiteral("project_id")).toString(project.value(QStringLiteral("id")).toString());
    if (projectId.isEmpty()) { showApiError(QStringLiteral("O Modrinth não informou o identificador do projeto.")); return; }
    QUrl url(kApiRoot + QStringLiteral("/project/%1/version").arg(QString::fromUtf8(QUrl::toPercentEncoding(projectId))));
    QUrlQuery query;
    QJsonArray games; games.append(pack.gameVersion);
    query.addQueryItem(QStringLiteral("game_versions"), QString::fromUtf8(QJsonDocument(games).toJson(QJsonDocument::Compact)));
    if (projectType == QStringLiteral("mod")) {
        QJsonArray loaders; loaders.append(loaderId(pack.modLoader));
        query.addQueryItem(QStringLiteral("loaders"), QString::fromUtf8(QJsonDocument(loaders).toJson(QJsonDocument::Compact)));
    }
    query.addQueryItem(QStringLiteral("include_changelog"), QStringLiteral("false"));
    url.setQuery(query);
    m_detailStatus->setText(QStringLiteral("Buscando versões para %1…").arg(pack.name));
    QNetworkReply *reply = m_network->get(apiRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, project, projectType, pack]() {
        const QByteArray body = reply->readAll();
        const auto error = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();
        if (error != QNetworkReply::NoError) { showApiError(QStringLiteral("Não foi possível consultar versões compatíveis: %1").arg(errorText)); return; }
        const QJsonDocument document = QJsonDocument::fromJson(body);
        const QJsonArray versions = document.array();
        if (versions.isEmpty()) {
            const QString expected = projectType == QStringLiteral("mod")
                ? QStringLiteral("Minecraft %1 + %2").arg(pack.gameVersion, pack.modLoader)
                : QStringLiteral("Minecraft %1").arg(pack.gameVersion);
            GoatUi::showThemedMessage(this, QStringLiteral("Sem versão compatível"),
                QStringLiteral("Não encontrei uma versão deste conteúdo compatível com %1.").arg(expected));
            return;
        }

        QDialog dialog(this);
        dialog.setMinimumWidth(430);
        auto *layout = new QVBoxLayout(&dialog);
        layout->setContentsMargins(18, 14, 18, 15);
        layout->setSpacing(11);
        GoatUi::addThemedDialogHeader(&dialog, layout, QStringLiteral("Escolher versão"));
        auto *title = new QLabel(QStringLiteral("%1  ·  %2 versões compatíveis")
            .arg(project.value(QStringLiteral("title")).toString()).arg(versions.size()), &dialog);
        title->setWordWrap(true);
        title->setStyleSheet(QStringLiteral("font-size:14px;font-weight:750;color:#fff;"));
        layout->addWidget(title);
        auto *hint = new QLabel(QStringLiteral("%1  ·  Minecraft %2  ·  %3")
            .arg(pack.name, pack.gameVersion, pack.modLoader), &dialog);
        hint->setStyleSheet(QStringLiteral("font-size:10px;color:#aab3c7;"));
        layout->addWidget(hint);
        auto *combo = new QComboBox(&dialog);
        combo->setStyleSheet(QStringLiteral("QComboBox{color:#f2f3f8;background:#20243a;border:1px solid #515875;border-radius:9px;padding:10px;} QComboBox QAbstractItemView{color:#f2f3f8;background:#1b2033;selection-background-color:#6149b5;}"));
        for (const QJsonValue &value : versions) {
            const QJsonObject version = value.toObject();
            combo->addItem(QStringLiteral("Versão do mod %1")
                .arg(version.value(QStringLiteral("version_number")).toString()),
                QString::fromUtf8(QJsonDocument(version).toJson(QJsonDocument::Compact)));
        }
        layout->addWidget(combo);
        auto *actions = new QHBoxLayout();
        actions->addStretch();
        auto *download = GoatUi::makeDialogAction(QStringLiteral("Baixar nesta instância"), true, &dialog);
        connect(download, &QPushButton::clicked, &dialog, &QDialog::accept);
        actions->addWidget(download);
        layout->addLayout(actions);
        if (dialog.exec() != QDialog::Accepted) return;
        const QJsonObject selectedVersion = QJsonDocument::fromJson(combo->currentData().toString().toUtf8()).object();
        downloadVersionToPack(project, projectType, selectedVersion, pack);
    });
}

void ModrinthModsPage::openModrinthPackVersionDialog(const QJsonObject &project) {
    const QString projectId = project.value(QStringLiteral("project_id")).toString(project.value(QStringLiteral("id")).toString());
    if (projectId.isEmpty()) { showApiError(QStringLiteral("O Modrinth não informou o identificador do modpack.")); return; }
    QDialog dialog(this);
    dialog.setMinimumWidth(440);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(18, 16, 18, 15);
    layout->setSpacing(11);
    GoatUi::addThemedDialogHeader(&dialog, layout, QStringLiteral("Baixar modpack"));
    auto *title = new QLabel(project.value(QStringLiteral("title")).toString(), &dialog);
    title->setStyleSheet(QStringLiteral("font-size:16px;font-weight:750;color:white;"));
    layout->addWidget(title);
    auto *hint = new QLabel(QStringLiteral("Escolha a versão do pacote. Ela será baixada e criada como uma nova instância jogável do Goat Launcher."), &dialog);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("font-size:11px;color:#adb6ca;"));
    layout->addWidget(hint);
    auto *status = new QLabel(QStringLiteral("Consultando versões publicadas…"), &dialog);
    status->setStyleSheet(QStringLiteral("font-size:10px;color:#a995f4;"));
    layout->addWidget(status);
    auto *combo = new QComboBox(&dialog);
    combo->setEnabled(false);
    combo->setStyleSheet(QStringLiteral("QComboBox{color:#f2f3f8;background:#20243a;border:1px solid #515875;border-radius:9px;padding:10px;} QComboBox QAbstractItemView{color:#f2f3f8;background:#1b2033;selection-background-color:#6149b5;}"));
    layout->addWidget(combo);
    QVector<QJsonObject> releases;
    auto *actions = new QHBoxLayout();
    actions->addStretch();
    QPushButton *downloadButton = GoatUi::makeDialogAction(QStringLiteral("Baixar e importar"), true, &dialog);
    downloadButton->setEnabled(false);
    actions->addWidget(downloadButton);
    connect(downloadButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    layout->addLayout(actions);
    QUrl url(kApiRoot + QStringLiteral("/project/%1/version").arg(QString::fromUtf8(QUrl::toPercentEncoding(projectId))));
    QUrlQuery query; query.addQueryItem(QStringLiteral("include_changelog"), QStringLiteral("false")); url.setQuery(query);
    QNetworkReply *reply = m_network->get(apiRequest(url));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &dialog, [&releases, combo, status, downloadButton, reply]() {
        const QByteArray body = reply->readAll();
        const auto error = reply->error();
        const QString message = reply->errorString();
        if (error != QNetworkReply::NoError) { status->setText(QStringLiteral("Falha ao consultar: %1").arg(message)); return; }
        const QJsonDocument document = QJsonDocument::fromJson(body);
        QSet<QString> shownMinecraftVersions;
        for (const QJsonValue &value : document.array()) {
            const QJsonObject release = value.toObject();
            if (release.value(QStringLiteral("files")).toArray().isEmpty()) continue;
            const QJsonArray gameVersions = release.value(QStringLiteral("game_versions")).toArray();
            const QString minecraftVersion = gameVersions.isEmpty() ? QString() : gameVersions.first().toString();
            if (!minecraftVersion.isEmpty() && shownMinecraftVersions.contains(minecraftVersion)) continue;
            if (!minecraftVersion.isEmpty()) shownMinecraftVersions.insert(minecraftVersion);
            releases.append(release);
            combo->addItem(releaseMinecraftVersion(release), releases.size() - 1);
        }
        status->setText(releases.isEmpty() ? QStringLiteral("Nenhuma versão com arquivo para baixar.")
                                           : QStringLiteral("%1 versões disponíveis. A mais recente já está selecionada.").arg(releases.size()));
        combo->setEnabled(!releases.isEmpty());
        downloadButton->setEnabled(!releases.isEmpty());
    });
    connect(&dialog, &QDialog::rejected, reply, &QNetworkReply::abort);
    if (dialog.exec() != QDialog::Accepted || releases.isEmpty()) return;
    const int selectedIndex = combo->currentData().toInt();
    if (selectedIndex >= 0 && selectedIndex < releases.size())
        startModrinthPackImport(project, releases.at(selectedIndex));
}

void ModrinthModsPage::startModrinthPackImport(const QJsonObject &project, const QJsonObject &release) {
    auto *importer = new ModrinthPackImporter(this);
    connect(importer, &ModrinthPackImporter::completed, this, [this, importer](const QString &path) {
        emit modpackImported();
        GoatUi::showThemedMessage(this, QStringLiteral("Modpack pronto"),
            QStringLiteral("O modpack foi importado como uma nova instância.\n\nPasta: %1\n\nVocê pode iniciá-lo pela tela inicial.").arg(path));
        importer->deleteLater();
    });
    connect(importer, &ModrinthPackImporter::failed, this, [this, importer](const QString &message) {
        GoatUi::showThemedMessage(this, QStringLiteral("Não foi possível importar o modpack"), message);
        importer->deleteLater();
    });
    importer->start(project, release);
}

bool ModrinthModsPage::chooseTargetModpack(Modpack *selectedPack, const QString &projectType) {
    if (!selectedPack) return false;
    const QVector<Modpack> packs = ModpackManager::loadModpacks();
    QVector<Modpack> availablePacks;
    for (const Modpack &pack : packs) {
        const QString loader = pack.modLoader.trimmed().toLower();
        if (projectType == QStringLiteral("mod") &&
            (loader == QStringLiteral("vanilla") || loader == QStringLiteral("minecraft"))) continue;
        availablePacks.append(pack);
    }
    if (availablePacks.isEmpty()) {
        GoatUi::showThemedMessage(this, QStringLiteral("Nenhum modpack compatível"),
            projectType == QStringLiteral("mod")
                ? QStringLiteral("Mods precisam de um modpack com loader, como Fabric, Quilt, Forge ou NeoForge.")
                : QStringLiteral("Crie um modpack na tela inicial e tente baixar o conteúdo novamente."));
        return false;
    }
    QDialog dialog(this);
    dialog.setMinimumWidth(410);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(18, 14, 18, 15);
    layout->setSpacing(10);
    GoatUi::addThemedDialogHeader(&dialog, layout, QStringLiteral("Escolher modpack"));
    auto *title = new QLabel(QStringLiteral("Onde deseja instalar este conteúdo?"), &dialog);
    title->setStyleSheet(QStringLiteral("font-size:14px;font-weight:700;padding:4px 0;"));
    layout->addWidget(title);
    auto *hint = new QLabel(QStringLiteral("Escolha uma instância. A versão será conferida com o Minecraft e o loader dela."), &dialog);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#a1abc0;font-size:11px;"));
    layout->addWidget(hint);
    auto *packCombo = new QComboBox(&dialog);
    for (const Modpack &pack : availablePacks) {
        packCombo->addItem(QStringLiteral("%1   ·   %2   ·   %3")
            .arg(pack.name, pack.gameVersion, pack.modLoader), pack.id.isEmpty() ? pack.name : pack.id);
    }
    packCombo->setStyleSheet(QStringLiteral("QComboBox{color:#f1f3fa;background:#202337;border:1px solid #454b64;border-radius:8px;padding:9px;} QComboBox QAbstractItemView{color:#f1f3fa;background:#202337;selection-background-color:#5742a5;}"));
    layout->addWidget(packCombo);
    auto *actions = new QHBoxLayout();
    actions->addStretch();
    auto *continueButton = GoatUi::makeDialogAction(QStringLiteral("Continuar"), true, &dialog);
    connect(continueButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    actions->addWidget(continueButton);
    layout->addLayout(actions);
    if (dialog.exec() != QDialog::Accepted) return false;
    const QString id = packCombo->currentData().toString();
    const auto found = std::find_if(availablePacks.cbegin(), availablePacks.cend(), [&id](const Modpack &pack) {
        return (pack.id.isEmpty() ? pack.name : pack.id) == id;
    });
    if (found == availablePacks.cend()) return false;
    *selectedPack = *found;
    return true;
}

void ModrinthModsPage::requestVersionDownload(const QJsonObject &version) {
    if (m_activeProjectType == QStringLiteral("modpack")) {
        startModrinthPackImport(m_activeProject, version);
        return;
    }
    Modpack pack;
    if (!chooseTargetModpack(&pack, m_activeProjectType)) return;

    downloadVersionToPack(m_activeProject, m_activeProjectType, version, pack);
}

void ModrinthModsPage::downloadVersionToPack(const QJsonObject &project, const QString &projectType,
                                              const QJsonObject &version, const Modpack &pack) {
    const QString gameVersion = pack.gameVersion.trimmed();
    const QString loader = loaderId(pack.modLoader);
    bool compatible = false;
    for (const QJsonValue &value : version.value(QStringLiteral("game_versions")).toArray()) {
        if (value.toString() == gameVersion) { compatible = true; break; }
    }
    if (compatible && projectType == QStringLiteral("mod")) {
        compatible = false;
        for (const QJsonValue &value : version.value(QStringLiteral("loaders")).toArray()) {
            if (loaderId(value.toString()) == loader) { compatible = true; break; }
        }
    }
    if (!compatible) {
        const QString content = projectType == QStringLiteral("mod") ? QStringLiteral("mod")
            : projectType == QStringLiteral("resourcepack") ? QStringLiteral("textura") : QStringLiteral("shader");
        const QString expected = projectType == QStringLiteral("mod")
            ? QStringLiteral("Minecraft %1 + %2").arg(gameVersion, pack.modLoader)
            : QStringLiteral("Minecraft %1").arg(gameVersion);
        GoatUi::showThemedMessage(this, QStringLiteral("Versão incompatível"),
            QStringLiteral("Não há %1 nesta versão compatível com seu modpack (%2). Escolha outra versão na aba Files.")
                .arg(content, expected));
        return;
    }

    bool hasRequiredDependency = false;
    for (const QJsonValue &dependency : version.value(QStringLiteral("dependencies")).toArray()) {
        if (dependency.toObject().value(QStringLiteral("dependency_type")).toString() == QStringLiteral("required")) {
            hasRequiredDependency = true;
            break;
        }
    }
    if (hasRequiredDependency) {
        const bool answer = GoatUi::showThemedConfirm(this, QStringLiteral("Dependência necessária"),
            QStringLiteral("Esta versão informa uma dependência obrigatória. O launcher ainda não instala dependências automaticamente.\n\nDeseja continuar mesmo assim?"),
            QStringLiteral("Continuar"), QStringLiteral("Voltar"));
        if (!answer) return;
    }

    QString folder = QStringLiteral("mods");
    if (projectType == QStringLiteral("resourcepack")) folder = QStringLiteral("resourcepacks");
    else if (projectType == QStringLiteral("shader")) folder = QStringLiteral("shaderpacks");
    const QString instanceId = pack.id.isEmpty() ? pack.name : pack.id;
    const QString targetDirectory = QDir(ModpackManager::instanceDirectoryForId(instanceId)).filePath(folder);
    downloadVersionFile(project, version, targetDirectory, project.value(QStringLiteral("slug")).toString());
}

void ModrinthModsPage::downloadVersionFile(const QJsonObject &project, const QJsonObject &version,
                                           const QString &targetDirectory,
                                           const QString &fallbackName) {
    const QJsonArray files = version.value(QStringLiteral("files")).toArray();
    if (files.isEmpty()) {
        showApiError(QStringLiteral("Esta versão não tem arquivo disponível para download."));
        return;
    }
    QJsonObject fileObject;
    for (const QJsonValue &value : files) {
        if (value.toObject().value(QStringLiteral("primary")).toBool()) {
            fileObject = value.toObject();
            break;
        }
    }
    if (fileObject.isEmpty())
        fileObject = files.first().toObject();

    const QUrl downloadUrl(fileObject.value(QStringLiteral("url")).toString());
    const QString expectedSha512 = fileObject.value(QStringLiteral("hashes")).toObject()
                                       .value(QStringLiteral("sha512")).toString().toLower();
    QString fileName = QFileInfo(fileObject.value(QStringLiteral("filename")).toString()).fileName();
    if (fileName.isEmpty())
        fileName = ModpackManager::instanceFolderName(fallbackName) + QStringLiteral(".jar");
    if (fileName == QStringLiteral(".") || fileName == QStringLiteral("..") || fileName.contains(QLatin1Char('/')) || fileName.contains(QLatin1Char('\\'))) {
        showApiError(QStringLiteral("O Modrinth informou um nome de arquivo inválido."));
        return;
    }
    if (!downloadUrl.isValid() || downloadUrl.scheme() != QStringLiteral("https")) {
        showApiError(QStringLiteral("O link de download deste projeto não é seguro."));
        return;
    }
    static const QRegularExpression sha512Pattern(QStringLiteral("^[a-f0-9]{128}$"));
    if (!sha512Pattern.match(expectedSha512).hasMatch()) {
        showApiError(QStringLiteral("O Modrinth não forneceu um SHA-512 válido para verificar este arquivo."));
        return;
    }

    const QString absoluteTargetDirectory = QDir::cleanPath(QDir(targetDirectory).absolutePath());
    if (!QDir().mkpath(absoluteTargetDirectory)) {
        showApiError(QStringLiteral("Não foi possível criar a pasta de destino:\n%1").arg(absoluteTargetDirectory));
        return;
    }
    const QString targetPath = QDir(absoluteTargetDirectory).filePath(fileName);
    if (QFileInfo::exists(targetPath)) {
        const bool answer = GoatUi::showThemedConfirm(this, QStringLiteral("Arquivo já existe"),
            QStringLiteral("%1 já está instalado. Deseja substituir o arquivo atual?").arg(fileName),
            QStringLiteral("Substituir"), QStringLiteral("Manter"));
        if (!answer)
            return;
    }

    auto *output = new QSaveFile(targetPath, this);
    if (!output->open(QIODevice::WriteOnly)) {
        const QString errorText = output->errorString();
        output->deleteLater();
        showApiError(QStringLiteral("Não foi possível gravar o arquivo em:\n%1\n\nDetalhe: %2").arg(targetPath, errorText));
        return;
    }
    auto *progress = new GoatUi::ThemedProgressDialog(QStringLiteral("Instalando conteúdo"),
                                                        QStringLiteral("Baixando %1…").arg(fileName), this);
    progress->setAttribute(Qt::WA_DeleteOnClose, false);
    QNetworkRequest request = apiRequest(downloadUrl);
    request.setTransferTimeout(180000);
    QNetworkReply *reply = m_network->get(request);
    progress->show();
    auto downloadHash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha512);
    connect(progress, &QDialog::rejected, reply, &QNetworkReply::abort);
    connect(reply, &QIODevice::readyRead, this, [reply, output, downloadHash]() {
        const QByteArray chunk = reply->readAll();
        downloadHash->addData(chunk);
        if (output->write(chunk) != chunk.size())
            reply->abort();
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [progress](qint64 received, qint64 total) {
        if (total > 0) {
            progress->setRange(0, 100);
            progress->setValue(static_cast<int>((received * 100) / total));
        } else {
            progress->setRange(0, 0);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, output, progress, downloadHash, expectedSha512, targetPath, fileName, project, version]() {
        const QByteArray remaining = reply->readAll();
        downloadHash->addData(remaining);
        const bool writeOk = remaining.isEmpty() || output->write(remaining) == remaining.size();
        const bool networkOk = reply->error() == QNetworkReply::NoError;
        const bool hashOk = QString::fromLatin1(downloadHash->result().toHex()).compare(expectedSha512, Qt::CaseInsensitive) == 0;
        const bool cancelled = reply->error() == QNetworkReply::OperationCanceledError;
        const QString errorText = reply->errorString();
        reply->deleteLater();
        progress->accept();
        progress->deleteLater();
        if (!writeOk || !networkOk || !hashOk) {
            const QString fileError = output->errorString();
            output->cancelWriting();
            output->deleteLater();
            if (cancelled) {
                m_statusLabel->setText(QStringLiteral("Download cancelado."));
                m_detailStatus->setText(QStringLiteral("Download cancelado."));
                return;
            }
            if (!networkOk)
                showApiError(QStringLiteral("Falha ao baixar do Modrinth (%1). O arquivo incompleto foi descartado.").arg(errorText));
            else if (!writeOk)
                showApiError(QStringLiteral("Falha ao gravar em:\n%1\n\nDetalhe: %2").arg(targetPath, fileError));
            else
                showApiError(QStringLiteral("A conferência SHA-512 falhou. O arquivo foi descartado para evitar instalar um download incompleto."));
            return;
        }
        if (!output->commit()) {
            const QString fileError = output->errorString();
            output->cancelWriting();
            output->deleteLater();
            showApiError(QStringLiteral("O download chegou, mas não foi possível finalizar o arquivo em:\n%1\n\nDetalhe: %2").arg(targetPath, fileError));
            return;
        }
        saveDownloadedProjectMetadata(QFileInfo(targetPath).absolutePath(), fileName, project, version);
        output->deleteLater();
        m_statusLabel->setText(QStringLiteral("Conteúdo instalado: %1").arg(targetPath));
        m_detailStatus->setText(QStringLiteral("Instalado em %1").arg(targetPath));
        GoatUi::showThemedMessage(this, QStringLiteral("Adicionado ao modpack"),
            QStringLiteral("%1 foi instalado nesta pasta:\n%2\n\nReinicie o Minecraft para carregar o conteúdo.").arg(fileName, targetPath));
    });
}

void ModrinthModsPage::showApiError(const QString &message) {
    m_statusLabel->setText(QStringLiteral("Não foi possível concluir a ação."));
    if (m_detailStatus && m_pageStack->currentWidget() == m_detailsPage)
        m_detailStatus->setText(QStringLiteral("Não foi possível concluir a ação."));
    GoatUi::showThemedMessage(this, QStringLiteral("Mods do Modrinth"), message);
}

