#ifndef LAUNCHERUPDATER_H
#define LAUNCHERUPDATER_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QUrl>

class QFile;
class QNetworkReply;

class LauncherUpdater : public QObject {
    Q_OBJECT
public:
    explicit LauncherUpdater(QObject *parent = nullptr);
    void checkForUpdates();
    void installAvailableUpdate();

signals:
    void statusChanged(const QString &message);
    void updateAvailable(const QString &version);
    void updateFailed(const QString &message);

private:
    QNetworkAccessManager m_network;
    QUrl m_packageUrl;
    QByteArray m_expectedSha256;
    QString m_availableVersion;
    bool m_manifestAvailable = false;
    void finishAsNoUpdates();
};

#endif
