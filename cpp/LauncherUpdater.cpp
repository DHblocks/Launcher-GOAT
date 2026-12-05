#include "LauncherUpdater.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QVersionNumber>

#ifndef GOAT_VERSION
#define GOAT_VERSION "1.0.0"
#endif

LauncherUpdater::LauncherUpdater(QObject *parent) : QObject(parent) {}

void LauncherUpdater::finishAsNoUpdates() {
    m_manifestAvailable = false;
    emit statusChanged(QStringLiteral("Não há atualizações."));
}

void LauncherUpdater::checkForUpdates() {
    const QString configPath = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("update-config.json"));
    QFile configFile(configPath);
    if (!configFile.open(QIODevice::ReadOnly)) {
        finishAsNoUpdates();
        return;
    }
    const QJsonDocument config = QJsonDocument::fromJson(configFile.readAll());
    const QString baseText = config.object().value(QStringLiteral("baseUrl")).toString().trimmed();
    QUrl baseUrl(baseText);
    const QString scheme = baseUrl.scheme().toLower();
    const QString host = baseUrl.host().toLower();
    const bool localHttp = scheme == QStringLiteral("http") &&
        (host == QStringLiteral("localhost") || host == QStringLiteral("127.0.0.1") || host == QStringLiteral("::1"));
    if (!baseUrl.isValid() || (scheme != QStringLiteral("https") && !localHttp) || host.isEmpty()) {
        finishAsNoUpdates();
        return;
    }
    emit statusChanged(QStringLiteral("Procurando atualizações..."));
    QString basePath = baseUrl.path();
    if (!basePath.endsWith(QLatin1Char('/')))
        basePath.append(QLatin1Char('/'));
    baseUrl.setPath(basePath);
    QUrl manifestUrl = baseUrl.resolved(QUrl(QStringLiteral("update.json")));
    QNetworkRequest request(manifestUrl);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(5000);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("GoatLauncher/%1").arg(QStringLiteral(GOAT_VERSION)));
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, baseUrl]() {
        const QByteArray body = reply->readAll();
        const bool ok = reply->error() == QNetworkReply::NoError;
        reply->deleteLater();
        if (!ok) {
            finishAsNoUpdates();
            return;
        }
        const QJsonDocument document = QJsonDocument::fromJson(body);
        if (!document.isObject()) {
            finishAsNoUpdates();
            return;
        }
        const QJsonObject manifest = document.object();
        const QString version = manifest.value(QStringLiteral("version")).toString().trimmed();
        const QString packageName = manifest.value(QStringLiteral("package")).toString().trimmed();
        const QByteArray hash = manifest.value(QStringLiteral("sha256")).toString().toLatin1().toLower();
        const QVersionNumber latest = QVersionNumber::fromString(version);
        const QVersionNumber current = QVersionNumber::fromString(QStringLiteral(GOAT_VERSION));
        if (latest.isNull() || packageName.isEmpty() || hash.size() != 64 ||
            !QRegularExpression(QStringLiteral("^[a-f0-9]{64}$")).match(QString::fromLatin1(hash)).hasMatch() ||
            QVersionNumber::compare(latest, current) <= 0) {
            finishAsNoUpdates();
            return;
        }
        const QString safeName = QFileInfo(packageName).fileName();
        if (safeName != packageName || safeName.isEmpty()) {
            finishAsNoUpdates();
            return;
        }
        m_packageUrl = baseUrl.resolved(QUrl(safeName));
        if (m_packageUrl.host() != baseUrl.host() || m_packageUrl.scheme() != baseUrl.scheme()) {
            finishAsNoUpdates();
            return;
        }
        m_expectedSha256 = hash;
        m_availableVersion = version;
        m_manifestAvailable = true;
        emit updateAvailable(version);
    });
}

void LauncherUpdater::installAvailableUpdate() {
    if (!m_manifestAvailable)
        return;
    m_manifestAvailable = false;
    const QString updatesDir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath(QStringLiteral("updates"));
    if (!QDir().mkpath(updatesDir)) {
        emit updateFailed(QStringLiteral("Não foi possível criar a pasta temporária da atualização."));
        return;
    }
    const QString archivePath = QDir(updatesDir).filePath(QStringLiteral("goat-update.zip"));
    auto *file = new QSaveFile(archivePath, this);
    if (!file->open(QIODevice::WriteOnly)) {
        emit updateFailed(QStringLiteral("Não foi possível salvar o pacote da atualização."));
        file->deleteLater();
        return;
    }
    QNetworkRequest request(m_packageUrl);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(120000);
    emit statusChanged(QStringLiteral("Baixando atualização %1...").arg(m_availableVersion));
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QIODevice::readyRead, this, [reply, file]() {
        const QByteArray bytes = reply->readAll();
        if (file->write(bytes) != bytes.size())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, archivePath, updatesDir]() {
        const QByteArray remaining = reply->readAll();
        const bool writeOk = remaining.isEmpty() || file->write(remaining) == remaining.size();
        const bool netOk = reply->error() == QNetworkReply::NoError;
        reply->deleteLater();
        if (!writeOk || !netOk || !file->commit()) {
            file->deleteLater();
            emit updateFailed(QStringLiteral("O download da atualização falhou. Tente novamente mais tarde."));
            return;
        }
        file->deleteLater();
        QFile archive(archivePath);
        if (!archive.open(QIODevice::ReadOnly)) {
            emit updateFailed(QStringLiteral("Não foi possível verificar o pacote baixado."));
            return;
        }
        QCryptographicHash hash(QCryptographicHash::Sha256);
        while (!archive.atEnd())
            hash.addData(archive.read(1024 * 1024));
        archive.close();
        if (hash.result().toHex() != m_expectedSha256) {
            QFile::remove(archivePath);
            emit updateFailed(QStringLiteral("A verificação do pacote falhou. A atualização foi cancelada."));
            return;
        }

        const QString helperPath = QDir(updatesDir).filePath(QStringLiteral("install-update.ps1"));
        QFile helper(helperPath);
        if (!helper.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            emit updateFailed(QStringLiteral("Não foi possível preparar o instalador da atualização."));
            return;
        }
        const QByteArray script = R"PS(param([int]$WaitPid,[string]$Archive,[string]$Target,[string]$Exe)
$ErrorActionPreference = 'Stop'
while (Get-Process -Id $WaitPid -ErrorAction SilentlyContinue) { Start-Sleep -Milliseconds 400 }
$temp = Join-Path $env:TEMP ('GoatUpdate_' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
try {
  Expand-Archive -LiteralPath $Archive -DestinationPath $temp -Force
  Copy-Item -Path (Join-Path $temp '*') -Destination $Target -Recurse -Force
  Remove-Item -LiteralPath $temp -Recurse -Force
  Start-Process -FilePath (Join-Path $Target $Exe) -WorkingDirectory $Target
} catch {
  Add-Type -AssemblyName PresentationFramework
  [System.Windows.MessageBox]::Show(('A atualização não pôde ser instalada: ' + $_.Exception.Message), 'Goat Launcher') | Out-Null
}
)PS";
        helper.write(script);
        helper.close();
        const QString targetDir = QCoreApplication::applicationDirPath();
        const QString exeName = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
        const QStringList args = {QStringLiteral("-NoProfile"), QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                                  QStringLiteral("-File"), helperPath, QStringLiteral("-WaitPid"), QString::number(QCoreApplication::applicationPid()),
                                  QStringLiteral("-Archive"), archivePath, QStringLiteral("-Target"), targetDir,
                                  QStringLiteral("-Exe"), exeName};
        if (!QProcess::startDetached(QStringLiteral("powershell.exe"), args, targetDir)) {
            emit updateFailed(QStringLiteral("Não foi possível iniciar o instalador da atualização."));
            return;
        }
        emit statusChanged(QStringLiteral("Atualização pronta. O launcher será reiniciado."));
        QCoreApplication::quit();
    });
}


