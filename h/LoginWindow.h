#ifndef LOGINWINDOW_H
#define LOGINWINDOW_H

#include <QPixmap>
#include <QPointer>
#include <QString>
#include <QVector>
#include <QWidget>
#include "Modpack.h"

class QLineEdit;
class QPushButton;
class QLabel;
class QStackedWidget;
class QNetworkAccessManager;
class QNetworkReply;
class QVBoxLayout;
class QScrollArea;
class QProgressBar;
class QThread;
class LauncherUpdater;
class MinecraftLauncher;
class ModrinthModsPage;

class LoginWindow : public QWidget {
    Q_OBJECT

public:
    explicit LoginWindow(QWidget *parent = nullptr);
    ~LoginWindow() override;

protected:
    void paintEvent(QPaintEvent *event) override;

public slots:
    void handleLogin();
    void returnToLogin();
    void switchDashboardTab(int index);
    void openModpackDetails(const Modpack &pack);
    void closeModpackDetails();

private slots:
    void onAvatarDownloaded(QNetworkReply *reply);
    void handleOpenCreateModpack();
    void handlePlayModpack(const Modpack &pack);
    void handleDeleteModpack(const QString &packId);
    void handleResetData();
    void openSettingsDialog();
    void openProfilesDialog();
    void prevDailyTip();
    void nextDailyTip();

private:
    // Root navigation (0: Login, 1: Home)
    QStackedWidget *pages = nullptr;

    // Login screen widgets
    QLineEdit *usernameLineEdit = nullptr;
    QLabel *statusLabel = nullptr;
    QLabel *updatesStatusLabel = nullptr;

    // Home screen views (0: Meus Modpacks, 1: Detalhes do Modpack)
    QStackedWidget *homeViews = nullptr;
    QStackedWidget *dashboardContent = nullptr;
    ModrinthModsPage *modrinthModsPage = nullptr;
    QLabel *headerUserAvatar = nullptr;
    QLabel *headerUserName = nullptr;
    QPushButton *tabInicioBtn = nullptr;
    QPushButton *tabSavesBtn = nullptr;
    QPushButton *tabModsBtn = nullptr;
    QPushButton *tabSkinBtn = nullptr;
    QPushButton *ramStatusBtn = nullptr;
    QLabel *footerStatusLabel = nullptr;

    // Modpacks list
    QWidget *modpackListWidget = nullptr;
    QVBoxLayout *modpackListLayout = nullptr;
    QScrollArea *modpackScrollArea = nullptr;
    QLabel *modpackCountLabel = nullptr;

    // Daily tips widget
    QLabel *tipTextLabel = nullptr;
    QVector<QLabel *> tipDots;
    int currentTipIndex = 0;

    // Modpack details screen (Tela_modcks)
    Modpack inspectedModpack;
    QLabel *detailBannerLabel = nullptr;
    QLabel *detailTitleLabel = nullptr;
    QLabel *detailVersionChip = nullptr;
    QLabel *detailLoaderChip = nullptr;
    QLabel *detailTypeChip = nullptr;
    QLabel *detailInfoLoaderLabel = nullptr;
    QLabel *detailInfoVersionLabel = nullptr;
    QLabel *detailInfoProfileLabel = nullptr;
    QWidget *detailModsListWidget = nullptr;
    QVBoxLayout *detailModsListLayout = nullptr;
    QWidget *detailProgressWidget = nullptr;
    QLabel *detailProgressStatusLabel = nullptr;
    QLabel *detailProgressPercentLabel = nullptr;
    QProgressBar *detailProgressBar = nullptr;
    QPushButton *detailPlayBtn = nullptr;

    // State & preferences
    QString currentUsername;
    QPixmap currentAvatarPix;
    bool rememberUsername = true;
    bool openFullScreen = false;
    int selectedMemoryGb = 4;
    bool minecraftLaunchInProgress = false;
    bool minecraftGameStarted = false;
    QString activeMinecraftPackId;
    QString activeProgressMessage;
    int activeProgressPercent = 0;
    QPointer<MinecraftLauncher> activeMinecraftLauncher;
    QThread *minecraftWorkerThread = nullptr;
    LauncherUpdater *updater = nullptr;

    // Assets & background cache
    QPixmap logoPixmap;
    QPixmap cachedBgPixmap;
    QSize cachedBgSize;
    int cachedBgMode = -1;

    // Network
    QNetworkAccessManager *networkManager = nullptr;
    QNetworkAccessManager *modrinthImageManager = nullptr;

    void setupUi();
    void setupLoginPage();
    void setupHomePage();
    QWidget *createMainDashboardView();
    QWidget *createModpackDetailView();
    QWidget *createDiscordCard(QWidget *parent, bool compact);
    void applyTheme();
    void refreshModpacksList();
    void updateMinecraftControls();
    void resetMinecraftState(MinecraftLauncher *launcher);
    void populateModpackMods(const Modpack &pack);
    void updateDailyTip();
    void styleLockedTab(QPushButton *btn, const QString &tooltipText);
    void saveUserToJson(const QString &username);
    QStringList loadSavedUsersFromJson() const;
    QString loadLastUserFromJson() const;
    void fetchPlayerAvatar(const QString &username);
    void updateHeaderAvatar();
    QPixmap createCircularPixmap(const QPixmap &src, int size, int borderWidth = 2, const QColor &borderColor = QColor(34, 211, 238));
    QPixmap createRoundedPixmap(const QPixmap &src, int w, int h, int radius);
    QPixmap renderBackgroundForSize(const QSize &size, bool isLogin);
    QPixmap renderDiscordIcon(int size);
    QPixmap renderEnchantedBookIcon(int size);
};

#endif // LOGINWINDOW_H

