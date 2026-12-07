#ifndef MINECRAFTLAUNCHER_H
#define MINECRAFTLAUNCHER_H

#include <QObject>
#include <QByteArray>
#include "Modpack.h"
#include <QHash>
#include <QJsonArray>
#include <QMap>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QQueue>
#include <QSet>
#include <QStringList>
#include <QVector>
#include <QUrl>
#include <functional>

class QSaveFile;
class QProcess;

class MinecraftLauncher : public QObject {
    Q_OBJECT

public:
    explicit MinecraftLauncher(QObject *parent = nullptr);
    void start(const Modpack &pack, const QString &username, int memoryGb);
    void stop();

signals:
    void progressChanged(const QString &message, int percent);
    void launchStarted();
    void gameFinished();
    void stopped();
    void failed(const QString &message);

private:
    struct DownloadTask {
        QUrl url;
        QString path;
        qint64 expectedSize = -1;
        bool extractAsNative = false;
        QString expectedSha512;
    };

    struct ActiveDownload {
        DownloadTask task;
        QSaveFile *file = nullptr;
    };

    using JsonCallback = std::function<void(const QJsonObject &)>;

    QNetworkAccessManager *m_network = nullptr;
    QProcess *m_gameProcess = nullptr;
    QVector<DownloadTask> m_downloadTasks;
    QHash<QNetworkReply *, ActiveDownload> m_activeDownloads;
    QStringList m_nativeArchives;
    QStringList m_classpath;
    QSet<QString> m_classpathSet;
    QMap<QString, QString> m_classpathLibraryPaths;
    QMap<QString, QString> m_runtimeLinks;

    QString m_rootDirectory;
    QString m_gameDirectory;
    QString m_librariesDirectory;
    QString m_assetsDirectory;
    QString m_versionsDirectory;
    QString m_nativeDirectory;
    QString m_runtimeDirectory;
    QString m_gameVersion;
    QString m_loader = QStringLiteral("Fabric");
    QString m_requestedLoaderVersion;
    QString m_fabricVersion;
    QString m_assetIndexId;
    QString m_clientJarPath;
    QString m_javaPath;
    QString m_runtimeComponent;
    QString m_username;
    QString m_mainClass;
    QString m_loggingConfigurationPath;
    QString m_gameLogPath;
    QString m_packId;
    QString m_packName;
    QJsonObject m_gameMetadata;
    QJsonObject m_fabricProfile;
    int m_requiredJavaMajor = 21;
    int m_memoryGb = 4;
    int m_completedTasks = 0;
    int m_nextTask = 0;
    int m_totalTasks = 0;
    bool m_failed = false;
    bool m_stopping = false;
    QSet<QString> m_downloadPaths;

    void fail(const QString &message);
    void getJson(const QUrl &url, const JsonCallback &callback);
    bool installPackFiles(QString *errorMessage);
    bool fileMatchesSha512(const QString &path, const QString &expectedHash) const;
    void fetchMinecraftManifest();
    void fetchMinecraftVersion(const QString &metadataUrl);
    void fetchFabricProfile();
    void fetchQuiltProfile();
    void fetchAssetIndex(const QJsonObject &versionMetadata, const QJsonObject &fabricProfile);
    void fetchJavaRuntime(const QJsonObject &versionMetadata);
    void prepareDownloadQueue(const QJsonObject &versionMetadata,
                              const QJsonObject &fabricProfile,
                              const QJsonObject &assetIndex,
                              const QJsonObject &runtimeManifest);
    void addLibraryDownloads(const QJsonArray &libraries);
    void addDownload(const QUrl &url, const QString &relativePath, qint64 expectedSize = -1,
                     bool extractAsNative = false, const QString &expectedSha512 = QString());
    bool libraryRulesAllow(const QJsonObject &library) const;
    bool ruleMatches(const QJsonObject &rule) const;
    QString libraryRelativePath(const QString &coordinate) const;
    void addClasspathEntry(const QString &path);
    void startDownloads();
    void scheduleDownloads();
    void handleDownloadFinished(QNetworkReply *reply);
    void updateProgress(const QString &message = QString());
    void finishDownloads();
    QString findJavaExecutable(int requiredMajor) const;
    int javaMajorVersion(const QString &javaPath) const;
    bool extractNativeArchive(const QString &archivePath, QString *errorMessage) const;
    void launchGame();
    void appendGameLog(const QByteArray &contents) const;
};

#endif // MINECRAFTLAUNCHER_H



