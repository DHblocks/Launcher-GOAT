#ifndef MODRINTHPACKIMPORTER_H
#define MODRINTHPACKIMPORTER_H

#include "Modpack.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTemporaryDir>
#include <QUrl>
#include <memory>

class QNetworkReply;
class QProcess;
class QSaveFile;
namespace GoatUi { class ThemedProgressDialog; }

class ModrinthPackImporter final : public QObject {
    Q_OBJECT
public:
    explicit ModrinthPackImporter(QObject *parent = nullptr);
    ~ModrinthPackImporter() override;
    void start(const QJsonObject &project, const QJsonObject &release);

signals:
    void progressChanged(const QString &message, int percent);
    void completed(const QString &instancePath);
    void failed(const QString &message);

private:
    QNetworkAccessManager m_network;
    QTemporaryDir m_tempDir;
    QJsonObject m_project;
    QJsonObject m_index;
    QJsonArray m_files;
    Modpack m_pack;
    QString m_archivePath;
    QString m_extractPath;
    QString m_stagePath;
    QString m_downloadPath;
    QString m_expectedHash;
    QCryptographicHash::Algorithm m_hashAlgorithm = QCryptographicHash::Sha512;
    std::unique_ptr<QCryptographicHash> m_hash;
    QSaveFile *m_output = nullptr;
    QNetworkReply *m_reply = nullptr;
    QProcess *m_extractProcess = nullptr;
    GoatUi::ThemedProgressDialog *m_progress = nullptr;
    int m_fileIndex = 0;
    qint64 m_fileBytes = 0;
    bool m_archiveDownload = false;
    bool m_finished = false;

    void downloadArchive();
    void extractArchive();
    void readIndex();
    void downloadNextFile();
    void applyOverridesAndSave();
    void setCurrentDownload(const QUrl &url, const QString &targetPath,
                            const QString &expectedHash, QCryptographicHash::Algorithm algorithm,
                            qint64 expectedSize, bool archive);
    void failImport(const QString &message);
    void updateProgress(const QString &message, int percent);
    static bool safeRelativePath(const QString &path, QString *cleanPath = nullptr);
    static bool allowedDownloadUrl(const QUrl &url);
    static bool copyDirectoryTree(const QString &source, const QString &destination, QString *error);
};

#endif // MODRINTHPACKIMPORTER_H

