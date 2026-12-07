#ifndef MODRINTHMODSPAGE_H
#define MODRINTHMODSPAGE_H

#include <QJsonArray>
#include <QJsonObject>
#include <QWidget>

struct Modpack;
class QComboBox;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QNetworkAccessManager;
class QNetworkReply;
class QPushButton;
class QStackedWidget;
class QTextBrowser;
class QTimer;
class QVBoxLayout;

class ModrinthModsPage final : public QWidget {
    Q_OBJECT
public:
    explicit ModrinthModsPage(QWidget *parent = nullptr);
    void refreshCatalog();

signals:
    void modpackImported();

private:
    QNetworkAccessManager *m_network = nullptr;
    QStackedWidget *m_pageStack = nullptr;
    QWidget *m_catalogPage = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QComboBox *m_sortCombo = nullptr;
    QLabel *m_statusLabel = nullptr;
    QWidget *m_resultsWidget = nullptr;
    QGridLayout *m_resultsLayout = nullptr;
    QWidget *m_paginationWidget = nullptr;
    QHBoxLayout *m_paginationLayout = nullptr;
    QTimer *m_searchTimer = nullptr;
    QNetworkReply *m_searchReply = nullptr;

    QWidget *m_detailsPage = nullptr;
    QLabel *m_detailIcon = nullptr;
    QLabel *m_detailTitle = nullptr;
    QLabel *m_detailAuthor = nullptr;
    QLabel *m_detailStats = nullptr;
    QLabel *m_detailStatus = nullptr;
    QTextBrowser *m_detailDescription = nullptr;
    QWidget *m_versionsWidget = nullptr;
    QVBoxLayout *m_versionsLayout = nullptr;
    QComboBox *m_loaderFilter = nullptr;
    QComboBox *m_gameVersionFilter = nullptr;
    QPushButton *m_loadMoreVersionsButton = nullptr;
    QJsonArray m_allProjectVersions;
    int m_visibleVersionCount = 40;
    QStackedWidget *m_detailTabs = nullptr;
    QPushButton *m_descriptionTab = nullptr;
    QPushButton *m_filesTab = nullptr;

    QString m_projectType = QStringLiteral("mod");
    QString m_activeProjectType = QStringLiteral("mod");
    QJsonObject m_activeProject;
    int m_offset = 0;
    int m_currentPage = 1;
    int m_totalPages = 1;
    int m_detailRequestId = 0;
    bool m_loading = false;

    void setProjectType(const QString &projectType, QPushButton *activeButton);
    void searchProjects();
    void goToCatalogPage(int page);
    void rebuildPagination(int totalHits);
    void addProjectCard(const QJsonObject &project, int index);
    void openProjectDetails(const QJsonObject &project, const QString &projectType);
    void setupDetailsPage();
    void loadProjectFiles(const QString &projectId, int requestId);
    void populateProjectFiles(const QJsonArray &versions);
    void renderProjectFiles(bool reset);
    void appendProjectVersionRow(const QJsonObject &version);
    void openQuickDownloadDialog(const QJsonObject &project, const QString &projectType);
    void requestCompatibleProjectDownload(const QJsonObject &project, const QString &projectType,
                                         const Modpack &pack);
    void openModrinthPackVersionDialog(const QJsonObject &project);
    void startModrinthPackImport(const QJsonObject &project, const QJsonObject &release);
    void downloadVersionToPack(const QJsonObject &project, const QString &projectType,
                               const QJsonObject &version, const Modpack &pack);
    void requestVersionDownload(const QJsonObject &version);
    bool chooseTargetModpack(Modpack *selectedPack, const QString &projectType);
    void downloadVersionFile(const QJsonObject &project, const QJsonObject &version,
                             const QString &targetDirectory, const QString &fallbackName);
    void showApiError(const QString &message);
};

#endif // MODRINTHMODSPAGE_H

