#include "ModrinthPackImporter.h"
#include "GoatThemedDialog.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcessEnvironment>
#include <QProcess>
#include <QSaveFile>
#include <QUrlQuery>
#include <QUuid>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
const QString kUserAgent = QStringLiteral("DHblocks-GoatLauncher/2.1.0");

QUrl safeUrl(const QString &value) {
    const QUrl url(value);
    if (!url.isValid() || url.scheme() != QStringLiteral("https") || url.host().isEmpty())
        return {};
    return url;
}

QString urlHost(const QUrl &url) {
    return url.host().toLower();
}

QString chooseName(const QJsonObject &project) {
    QString name = project.value(QStringLiteral("title")).toString().trimmed();
    if (name.isEmpty()) name = QStringLiteral("Modrinth Modpack");
    return name.left(90);
}
}

ModrinthPackImporter::ModrinthPackImporter(QObject *parent)
    : QObject(parent) {}

ModrinthPackImporter::~ModrinthPackImporter() {
    if (m_reply) m_reply->abort();
    if (m_extractProcess && m_extractProcess->state() != QProcess::NotRunning) m_extractProcess->kill();
    if (m_output) { m_output->cancelWriting(); delete m_output; }
    if (m_progress) m_progress->hide();
}

void ModrinthPackImporter::start(const QJsonObject &project, const QJsonObject &release) {
    if (m_finished || !m_tempDir.isValid()) {
        failImport(QStringLiteral("Não foi possível criar uma pasta temporária para importar o modpack."));
        return;
    }
    m_project = project;
    m_extractPath = m_tempDir.filePath(QStringLiteral("extraido"));
    m_stagePath = m_tempDir.filePath(QStringLiteral("instancia"));
    // A .mrpack is a ZIP container; Expand-Archive expects a .zip extension.
    m_archivePath = m_tempDir.filePath(QStringLiteral("modpack.zip"));
    m_pack.id = QStringLiteral("mrpack-%1-%2")
        .arg(project.value(QStringLiteral("project_id")).toString(project.value(QStringLiteral("id")).toString()),
             QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    m_pack.name = chooseName(project);
    m_pack.description = project.value(QStringLiteral("description")).toString();
    m_pack.imagePath = QStringLiteral(":/images/default_modpack.png");
    m_pack.modrinthProjectId = project.value(QStringLiteral("project_id")).toString(project.value(QStringLiteral("id")).toString());
    m_pack.modrinthVersionId = release.value(QStringLiteral("id")).toString();

    m_progress = new GoatUi::ThemedProgressDialog(QStringLiteral("Importando modpack do Modrinth"),
                                                   QStringLiteral("Preparando o download do modpack…"));
    connect(m_progress, &QDialog::rejected, this, [this]() {
        failImport(QStringLiteral("A importação do modpack foi cancelada."));
    });
    m_progress->show();

    const QJsonArray files = release.value(QStringLiteral("files")).toArray();
    QJsonObject primary;
    for (const QJsonValue &value : files) {
        if (value.toObject().value(QStringLiteral("primary")).toBool()) { primary = value.toObject(); break; }
    }
    if (primary.isEmpty() && !files.isEmpty()) primary = files.first().toObject();
    if (primary.isEmpty()) {
        failImport(QStringLiteral("Esta versão do modpack não tem arquivo para baixar."));
        return;
    }
    const QUrl archiveUrl = safeUrl(primary.value(QStringLiteral("url")).toString());
    if (!allowedDownloadUrl(archiveUrl)) {
        failImport(QStringLiteral("O link do arquivo do modpack não é HTTPS ou usa um domínio não permitido."));
        return;
    }
    const QJsonObject hashes = primary.value(QStringLiteral("hashes")).toObject();
    if (hashes.contains(QStringLiteral("sha512"))) {
        m_expectedHash = hashes.value(QStringLiteral("sha512")).toString().toLower();
        m_hashAlgorithm = QCryptographicHash::Sha512;
    } else {
        m_expectedHash = hashes.value(QStringLiteral("sha1")).toString().toLower();
        m_hashAlgorithm = QCryptographicHash::Sha1;
    }
    if (m_expectedHash.isEmpty()) {
        failImport(QStringLiteral("O Modrinth não forneceu um hash para verificar o arquivo .mrpack."));
        return;
    }
    setCurrentDownload(archiveUrl, m_archivePath, m_expectedHash, m_hashAlgorithm,
                       primary.value(QStringLiteral("size")).toVariant().toLongLong(), true);
}

bool ModrinthPackImporter::safeRelativePath(const QString &path, QString *cleanPath) {
    if (path.trimmed().isEmpty() || path.contains(QLatin1Char('\\')) || path.contains(QLatin1Char(':')) ||
        path.startsWith(QLatin1Char('/')) || path.startsWith(QStringLiteral("//")))
        return false;
    const QString clean = QDir::cleanPath(path);
    if (clean == QStringLiteral(".") || clean == QStringLiteral("..") || clean.startsWith(QStringLiteral("../")) ||
        QDir::isAbsolutePath(clean))
        return false;
    if (cleanPath) *cleanPath = clean;
    return true;
}

bool ModrinthPackImporter::allowedDownloadUrl(const QUrl &url) {
    if (!url.isValid() || url.scheme() != QStringLiteral("https")) return false;
    const QString host = urlHost(url);
    const QString allowed[] = {
        QStringLiteral("modrinth.com"), QStringLiteral("github.com"),
        QStringLiteral("githubusercontent.com"), QStringLiteral("gitlab.com"),
        QStringLiteral("curseforge.com"), QStringLiteral("forgecdn.net")
    };
    for (const QString &domain : allowed) {
        if (host == domain || host.endsWith(QLatin1Char('.') + domain)) return true;
    }
    return false;
}

void ModrinthPackImporter::setCurrentDownload(const QUrl &url, const QString &targetPath,
                                               const QString &expectedHash,
                                               QCryptographicHash::Algorithm algorithm,
                                               qint64 expectedSize, bool archive) {
    if (!allowedDownloadUrl(url)) {
        failImport(QStringLiteral("O pacote contém um endereço de download fora dos domínios HTTPS permitidos."));
        return;
    }
    m_downloadPath = targetPath;
    m_expectedHash = expectedHash.toLower();
    m_hashAlgorithm = algorithm;
    m_archiveDownload = archive;
    m_fileBytes = 0;
    m_hash.reset(new QCryptographicHash(algorithm));
    delete m_output;
    m_output = new QSaveFile(targetPath);
    if (!m_output->open(QIODevice::WriteOnly)) {
        failImport(QStringLiteral("Não foi possível gravar o arquivo em %1: %2").arg(targetPath, m_output->errorString()));
        return;
    }
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(180000);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    m_reply = m_network.get(request);
    connect(m_reply, &QIODevice::readyRead, this, [this]() {
        if (!m_reply || !m_output) return;
        const QByteArray chunk = m_reply->readAll();
        m_hash->addData(chunk);
        m_fileBytes += chunk.size();
        if (m_output->write(chunk) != chunk.size()) m_reply->abort();
    });
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this, expectedSize, archive](qint64 received, qint64 total) {
        int percent = 0;
        const qint64 denominator = total > 0 ? total : expectedSize;
        if (denominator > 0) percent = static_cast<int>(qBound<qint64>(qint64(0), received * 100 / denominator, qint64(100)));
        if (archive) updateProgress(QStringLiteral("Baixando o arquivo do modpack…"), percent / 5);
        else {
            const int overall = m_files.isEmpty() ? 5 : 5 + (m_fileIndex * 90 / m_files.size()) + percent * 90 / (100 * m_files.size());
            updateProgress(QStringLiteral("Baixando arquivo %1 de %2…").arg(m_fileIndex + 1).arg(m_files.size()), overall);
        }
    });
    connect(m_reply, &QNetworkReply::finished, this, [this, expectedSize]() {
        if (!m_reply || m_finished) return;
        const QByteArray tail = m_reply->readAll();
        if (!tail.isEmpty()) {
            m_hash->addData(tail);
            m_fileBytes += tail.size();
            if (!m_output || m_output->write(tail) != tail.size()) {
                failImport(QStringLiteral("Falha ao gravar um arquivo do modpack."));
                return;
            }
        }
        const QNetworkReply::NetworkError networkError = m_reply->error();
        const QString networkMessage = m_reply->errorString();
        const QString finalHost = urlHost(m_reply->url());
        m_reply->deleteLater();
        m_reply = nullptr;
        if (networkError != QNetworkReply::NoError) {
            failImport(QStringLiteral("Não foi possível baixar um arquivo do modpack: %1").arg(networkMessage));
            return;
        }
        if (!allowedDownloadUrl(QUrl(QStringLiteral("https://") + finalHost))) {
            failImport(QStringLiteral("O download foi redirecionado para um domínio que não está liberado."));
            return;
        }
        if (expectedSize > 0 && m_fileBytes != expectedSize) {
            failImport(QStringLiteral("Um arquivo do modpack veio incompleto (%1 de %2 bytes).")
                           .arg(m_fileBytes).arg(expectedSize));
            return;
        }
        const QString actualHash = QString::fromLatin1(m_hash->result().toHex()).toLower();
        if (actualHash != m_expectedHash) {
            failImport(QStringLiteral("A verificação de integridade de um arquivo falhou. O modpack não será instalado."));
            return;
        }
        if (!m_output || !m_output->commit()) {
            const QString message = m_output ? m_output->errorString() : QStringLiteral("arquivo indisponível");
            failImport(QStringLiteral("Não foi possível finalizar um arquivo do modpack: %1").arg(message));
            return;
        }
        delete m_output;
        m_output = nullptr;
        if (m_archiveDownload) extractArchive();
        else { ++m_fileIndex; downloadNextFile(); }
    });
}

void ModrinthPackImporter::extractArchive() {
    if (!QDir().mkpath(m_extractPath)) {
        failImport(QStringLiteral("Não foi possível preparar a extração temporária do modpack."));
        return;
    }
    updateProgress(QStringLiteral("Lendo o conteúdo do arquivo…"), 5);
    m_extractProcess = new QProcess(this);
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("GOAT_MRPACK_ARCHIVE"), m_archivePath);
    environment.insert(QStringLiteral("GOAT_MRPACK_DESTINATION"), m_extractPath);
    m_extractProcess->setProcessEnvironment(environment);
    m_extractProcess->setProgram(QStringLiteral("powershell.exe"));
#ifdef Q_OS_WIN
    m_extractProcess->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments) {
        arguments->flags |= CREATE_NO_WINDOW;
    });
#endif
    m_extractProcess->setArguments({QStringLiteral("-NoLogo"), QStringLiteral("-NoProfile"),
        QStringLiteral("-NonInteractive"), QStringLiteral("-Command"),
        QStringLiteral("Expand-Archive -LiteralPath $env:GOAT_MRPACK_ARCHIVE -DestinationPath $env:GOAT_MRPACK_DESTINATION -Force")});
    connect(m_extractProcess, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this](int exitCode, QProcess::ExitStatus status) {
            const QString details = QString::fromLocal8Bit(m_extractProcess->readAllStandardOutput() + m_extractProcess->readAllStandardError()).trimmed();
            if (status != QProcess::NormalExit || exitCode != 0) {
                failImport(QStringLiteral("O Windows não conseguiu abrir o .mrpack. %1").arg(details));
                return;
            }
            readIndex();
        });
    connect(m_extractProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            failImport(QStringLiteral("Não foi possível iniciar a extração do .mrpack no Windows."));
    });
    m_extractProcess->start();
}

void ModrinthPackImporter::readIndex() {
    const QString indexPath = QDir(m_extractPath).filePath(QStringLiteral("modrinth.index.json"));
    QFile indexFile(indexPath);
    if (!indexFile.open(QIODevice::ReadOnly)) {
        failImport(QStringLiteral("Este arquivo .mrpack não contém modrinth.index.json na raiz."));
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(indexFile.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        failImport(QStringLiteral("O manifesto do modpack está inválido."));
        return;
    }
    m_index = document.object();
    if (m_index.value(QStringLiteral("formatVersion")).toInt() != 1 ||
        m_index.value(QStringLiteral("game")).toString() != QStringLiteral("minecraft")) {
        failImport(QStringLiteral("Este modpack usa uma versão de formato que o launcher ainda não suporta."));
        return;
    }
    const QJsonObject dependencies = m_index.value(QStringLiteral("dependencies")).toObject();
    m_pack.gameVersion = dependencies.value(QStringLiteral("minecraft")).toString();
    if (dependencies.contains(QStringLiteral("fabric-loader"))) {
        m_pack.modLoader = QStringLiteral("Fabric");
        m_pack.modLoaderVersion = dependencies.value(QStringLiteral("fabric-loader")).toString();
    } else if (dependencies.contains(QStringLiteral("quilt-loader"))) {
        m_pack.modLoader = QStringLiteral("Quilt");
        m_pack.modLoaderVersion = dependencies.value(QStringLiteral("quilt-loader")).toString();
    } else if (dependencies.contains(QStringLiteral("forge"))) {
        failImport(QStringLiteral("Este modpack exige Forge. O launcher ainda não instala e inicializa perfis Forge automaticamente, então não vou importar um pacote que não consiga iniciar."));
        return;
    } else if (dependencies.contains(QStringLiteral("neoforge"))) {
        failImport(QStringLiteral("Este modpack exige NeoForge. O launcher ainda não instala e inicializa perfis NeoForge automaticamente, então não vou importar um pacote que não consiga iniciar."));
        return;
    } else {
        m_pack.modLoader = QStringLiteral("Vanilla");
    }
    if (m_pack.gameVersion.isEmpty()) {
        failImport(QStringLiteral("O manifesto do modpack não informa a versão do Minecraft."));
        return;
    }
    const QString indexName = m_index.value(QStringLiteral("name")).toString().trimmed();
    const QString displayName = indexName.isEmpty() ? m_pack.name : indexName;
    m_pack.name = QStringLiteral("%1 · Minecraft %2").arg(displayName, m_pack.gameVersion).left(90);
    m_pack.description = m_index.value(QStringLiteral("summary")).toString(m_pack.description);

    const QJsonArray listedFiles = m_index.value(QStringLiteral("files")).toArray();
    m_files = QJsonArray();
    for (const QJsonValue &value : listedFiles) {
        const QJsonObject file = value.toObject();
        const QString clientEnvironment = file.value(QStringLiteral("env")).toObject().value(QStringLiteral("client")).toString(QStringLiteral("required"));
        if (clientEnvironment == QStringLiteral("unsupported")) continue;
        QString cleanPath;
        if (!safeRelativePath(file.value(QStringLiteral("path")).toString(), &cleanPath)) {
            failImport(QStringLiteral("O manifesto contém um caminho de arquivo inseguro."));
            return;
        }
        const QJsonArray downloads = file.value(QStringLiteral("downloads")).toArray();
        const QJsonObject hashes = file.value(QStringLiteral("hashes")).toObject();
        if (downloads.isEmpty() || hashes.isEmpty()) {
            failImport(QStringLiteral("O modpack inclui um arquivo que não pode ser baixado automaticamente. Peça ao criador um pacote com os arquivos acessíveis e tente novamente."));
            return;
        }
        QJsonObject normalized = file;
        normalized.insert(QStringLiteral("_cleanPath"), cleanPath);
        m_files.append(normalized);
    }
    if (!QDir().mkpath(m_stagePath)) {
        failImport(QStringLiteral("Não foi possível preparar a pasta de instalação temporária."));
        return;
    }
    m_fileIndex = 0;
    downloadNextFile();
}

void ModrinthPackImporter::downloadNextFile() {
    if (m_finished) return;
    if (m_fileIndex >= m_files.size()) {
        applyOverridesAndSave();
        return;
    }
    const QJsonObject file = m_files.at(m_fileIndex).toObject();
    const QUrl url = safeUrl(file.value(QStringLiteral("downloads")).toArray().first().toString());
    if (!allowedDownloadUrl(url)) {
        failImport(QStringLiteral("Um arquivo do modpack usa um link que não é HTTPS ou está fora dos domínios permitidos."));
        return;
    }
    const QJsonObject hashes = file.value(QStringLiteral("hashes")).toObject();
    QString expectedHash;
    QCryptographicHash::Algorithm algorithm = QCryptographicHash::Sha512;
    if (hashes.contains(QStringLiteral("sha512"))) expectedHash = hashes.value(QStringLiteral("sha512")).toString();
    else if (hashes.contains(QStringLiteral("sha1"))) {
        expectedHash = hashes.value(QStringLiteral("sha1")).toString();
        algorithm = QCryptographicHash::Sha1;
    }
    if (expectedHash.isEmpty()) {
        failImport(QStringLiteral("Um arquivo do modpack não tem hash de integridade verificável."));
        return;
    }
    const QString targetPath = QDir(m_stagePath).filePath(file.value(QStringLiteral("_cleanPath")).toString());
    if (!QDir().mkpath(QFileInfo(targetPath).absolutePath())) {
        failImport(QStringLiteral("Não foi possível criar a pasta temporária de um arquivo do modpack."));
        return;
    }
    setCurrentDownload(url, targetPath, expectedHash, algorithm,
                       file.value(QStringLiteral("fileSize")).toVariant().toLongLong(), false);
}

bool ModrinthPackImporter::copyDirectoryTree(const QString &source, const QString &destination, QString *error) {
    QDir sourceDir(source);
    if (!sourceDir.exists()) return true;
    if (!QDir().mkpath(destination)) {
        if (error) *error = QStringLiteral("Não foi possível criar %1.").arg(destination);
        return false;
    }
    QDirIterator it(source, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString sourcePath = it.next();
        const QFileInfo info = it.fileInfo();
        if (info.isSymLink()) continue;
        QString relative;
        if (!safeRelativePath(sourceDir.relativeFilePath(sourcePath), &relative)) {
            if (error) *error = QStringLiteral("O pacote contém um caminho de configuração inseguro.");
            return false;
        }
        const QString targetPath = QDir(destination).filePath(relative);
        if (info.isDir()) {
            if (!QDir().mkpath(targetPath)) {
                if (error) *error = QStringLiteral("Não foi possível criar %1.").arg(targetPath);
                return false;
            }
        } else {
            if (!QDir().mkpath(QFileInfo(targetPath).absolutePath())) return false;
            if (QFileInfo::exists(targetPath) && !QFile::remove(targetPath)) {
                if (error) *error = QStringLiteral("Não foi possível substituir %1.").arg(targetPath);
                return false;
            }
            if (!QFile::copy(sourcePath, targetPath)) {
                if (error) *error = QStringLiteral("Não foi possível copiar %1.").arg(relative);
                return false;
            }
        }
    }
    return true;
}

void ModrinthPackImporter::applyOverridesAndSave() {
    QString error;
    for (const QString &folder : {QStringLiteral("overrides"), QStringLiteral("client-overrides")}) {
        const QString source = QDir(m_extractPath).filePath(folder);
        if (!copyDirectoryTree(source, m_stagePath, &error)) {
            failImport(error);
            return;
        }
    }
    const QString destination = ModpackManager::instanceDirectoryForId(m_pack.id);
    if (!ModpackManager::saveModpack(m_pack)) {
        failImport(QStringLiteral("Não foi possível criar o modpack em %1.").arg(destination));
        return;
    }
    if (!copyDirectoryTree(m_stagePath, destination, &error)) {
        ModpackManager::deleteModpack(m_pack.id);
        failImport(error);
        return;
    }
    updateProgress(QStringLiteral("Modpack importado e pronto para iniciar."), 100);
    if (m_progress) {
        m_progress->accept();
        m_progress->deleteLater();
        m_progress = nullptr;
    }
    m_finished = true;
    emit completed(destination);
}

void ModrinthPackImporter::updateProgress(const QString &message, int percent) {
    const int bounded = qBound(0, percent, 100);
    if (m_progress) {
        m_progress->setLabelText(message);
        m_progress->setValue(bounded);
    }
    emit progressChanged(message, bounded);
}

void ModrinthPackImporter::failImport(const QString &message) {
    if (m_finished) return;
    m_finished = true;
    if (m_reply) {
        disconnect(m_reply, nullptr, this, nullptr);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (m_output) {
        m_output->cancelWriting();
        delete m_output;
        m_output = nullptr;
    }
    if (m_extractProcess && m_extractProcess->state() != QProcess::NotRunning)
        m_extractProcess->kill();
    if (m_progress) {
        m_progress->hide();
        m_progress->deleteLater();
        m_progress = nullptr;
    }
    emit failed(message);
}

