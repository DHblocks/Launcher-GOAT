#include "MinecraftLauncher.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUuid>
#include <utility>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
const QString kMinecraftManifestUrl = QStringLiteral("https://piston-meta.mojang.com/mc/game/version_manifest_v2.json");
const QString kFabricMetaUrl = QStringLiteral("https://meta.fabricmc.net/v2/versions/loader/");
const QString kJavaRuntimeManifestUrl = QStringLiteral(
    "https://launchermeta.mojang.com/v1/products/java-runtime/2ec0cc96c44e5a76b9c8b7c39df7210883d12871/all.json");

QString jsonString(const QJsonObject &object, const QString &key) {
    return object.value(key).toString();
}

void suppressChildConsole(QProcess &process) {
#ifdef Q_OS_WIN
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments) {
        arguments->flags |= CREATE_NO_WINDOW;
    });
#else
    Q_UNUSED(process);
#endif
}
}

MinecraftLauncher::MinecraftLauncher(QObject *parent)
    : QObject(parent), m_network(new QNetworkAccessManager(this)) {}

void MinecraftLauncher::stop() {
    if (m_stopping || m_failed)
        return;

    m_stopping = true;
    const auto replies = m_network->findChildren<QNetworkReply *>();
    for (QNetworkReply *reply : replies) {
        if (reply)
            reply->abort();
    }
    for (auto it = m_activeDownloads.begin(); it != m_activeDownloads.end(); ++it) {
        if (it->file) {
            it->file->cancelWriting();
            delete it->file;
        }
    }
    m_activeDownloads.clear();

    if (m_gameProcess && m_gameProcess->state() != QProcess::NotRunning)
        m_gameProcess->kill();

    emit stopped();
}

void MinecraftLauncher::start(const Modpack &pack, const QString &username, int memoryGb) {
    if (m_failed || m_stopping)
        return;

    m_username = username.trimmed();
    m_memoryGb = qBound(2, memoryGb, 16);
    m_gameVersion = pack.gameVersion.trimmed();
    if (m_gameVersion.isEmpty())
        m_gameVersion = QStringLiteral("1.21.4");

    m_loader = pack.modLoader.trimmed();
    if (m_loader.isEmpty()) m_loader = QStringLiteral("Fabric");
    if (m_loader.compare(QStringLiteral("fabric"), Qt::CaseInsensitive) == 0) m_loader = QStringLiteral("Fabric");
    else if (m_loader.compare(QStringLiteral("quilt"), Qt::CaseInsensitive) == 0) m_loader = QStringLiteral("Quilt");
    else if (m_loader.compare(QStringLiteral("vanilla"), Qt::CaseInsensitive) == 0) m_loader = QStringLiteral("Vanilla");
    else if (m_loader.compare(QStringLiteral("forge"), Qt::CaseInsensitive) == 0) m_loader = QStringLiteral("Forge");
    else if (m_loader.compare(QStringLiteral("neoforge"), Qt::CaseInsensitive) == 0) m_loader = QStringLiteral("NeoForge");
    m_requestedLoaderVersion = pack.modLoaderVersion.trimmed();
    if (m_loader == QStringLiteral("Forge") || m_loader == QStringLiteral("NeoForge")) {
        fail(QStringLiteral("Este perfil usa %1, que ainda não é compatível com o inicializador atual do Goat Launcher.").arg(m_loader));
        return;
    }
    if (m_loader != QStringLiteral("Fabric") && m_loader != QStringLiteral("Quilt") && m_loader != QStringLiteral("Vanilla")) {
        fail(QStringLiteral("O loader %1 deste perfil ainda não é compatível com o Goat Launcher.").arg(m_loader));
        return;
    }
    if (m_username.isEmpty()) {
        fail(QStringLiteral("Entre no launcher com um nome de usuário antes de iniciar o Minecraft."));
        return;
    }

    m_packId = ModpackManager::instanceFolderName(pack.id.isEmpty() ? pack.name : pack.id);
    m_packName = pack.name;

    m_rootDirectory = ModpackManager::appDataDirectory();
    m_gameDirectory = ModpackManager::instanceDirectoryForId(m_packId);
    m_librariesDirectory = QDir(m_rootDirectory).filePath(QStringLiteral("libraries"));
    m_assetsDirectory = QDir(m_rootDirectory).filePath(QStringLiteral("assets"));
    m_versionsDirectory = QDir(m_rootDirectory).filePath(QStringLiteral("versions"));
    if (!QDir().mkpath(m_gameDirectory) || !QDir().mkpath(m_librariesDirectory) ||
        !QDir().mkpath(m_assetsDirectory) || !QDir().mkpath(m_versionsDirectory)) {
        fail(QStringLiteral("Não foi possível criar as pastas do Minecraft em %1.").arg(m_rootDirectory));
        return;
    }

    QString copyError;
    if (!installPackFiles(&copyError)) {
        fail(copyError);
        return;
    }

    fetchMinecraftManifest();
}

void MinecraftLauncher::fail(const QString &message) {
    if (m_failed || m_stopping)
        return;
    m_failed = true;
    const auto replies = m_activeDownloads.keys();
    for (QNetworkReply *reply : replies) {
        if (reply)
            reply->abort();
    }
    emit failed(message);
}

void MinecraftLauncher::getJson(const QUrl &url, const JsonCallback &callback) {
    if (m_failed)
        return;

    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("GoatLauncher/1.0"));
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback]() {
        const QByteArray body = reply->readAll();
        const QString urlText = reply->url().toString();
        const QNetworkReply::NetworkError networkError = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();

        if (m_failed || m_stopping)
            return;
        if (networkError != QNetworkReply::NoError) {
            fail(QStringLiteral("Não foi possível baixar os dados de %1: %2").arg(urlText, errorText));
            return;
        }

        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error != QJsonParseError::NoError || (!document.isObject() && !document.isArray())) {
            fail(QStringLiteral("O servidor retornou dados inválidos para %1.").arg(urlText));
            return;
        }
        QJsonObject result = document.object();
        if (document.isArray())
            result.insert(QStringLiteral("_goatArray"), document.array());
        callback(result);
    });
}

bool MinecraftLauncher::installPackFiles(QString *errorMessage) {
    const QString markerPath = QDir(m_gameDirectory).filePath(QStringLiteral(".goat-profile.json"));
    bool needsCleanInstall = true;
    QFile previousMarker(markerPath);
    if (previousMarker.open(QIODevice::ReadOnly)) {
        const QJsonObject previous = QJsonDocument::fromJson(previousMarker.readAll()).object();
        previousMarker.close();
        needsCleanInstall = previous.value(QStringLiteral("gameFilesVersion")).toInt() != 1;
    }

    Q_UNUSED(needsCleanInstall);
    // Keep user files in imported packs. Earlier versions deleted these folders on
    // first launch, which erased mods and resource packs installed before playing.
    const QStringList managedFolders = {QStringLiteral("mods"), QStringLiteral("resourcepacks"), QStringLiteral("shaderpacks")};
    for (const QString &folder : managedFolders) {
        if (!QDir().mkpath(QDir(m_gameDirectory).filePath(folder))) {
            if (errorMessage)
                *errorMessage = QStringLiteral("Não foi possível criar a pasta do perfil %1.").arg(folder);
            return false;
        }
    }

    QJsonObject marker;
    marker.insert(QStringLiteral("minecraftVersion"), m_gameVersion);
    marker.insert(QStringLiteral("gameFilesVersion"), 1);
    marker.insert(QStringLiteral("installedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    QSaveFile markerFile(markerPath);
    if (!markerFile.open(QIODevice::WriteOnly) ||
        markerFile.write(QJsonDocument(marker).toJson(QJsonDocument::Indented)) < 0 || !markerFile.commit()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Não foi possível registrar os arquivos do perfil em %1.").arg(m_gameDirectory);
        return false;
    }
    return true;
}

void MinecraftLauncher::fetchMinecraftManifest() {
    getJson(QUrl(kMinecraftManifestUrl), [this](const QJsonObject &manifest) {
        const QJsonArray versions = manifest.value(QStringLiteral("versions")).toArray();
        QString metadataUrl;
        for (const QJsonValue &entry : versions) {
            const QJsonObject version = entry.toObject();
            if (jsonString(version, QStringLiteral("id")) == m_gameVersion) {
                metadataUrl = jsonString(version, QStringLiteral("url"));
                break;
            }
        }
        if (metadataUrl.isEmpty()) {
            fail(QStringLiteral("A versão Minecraft %1 não foi encontrada no manifesto oficial.").arg(m_gameVersion));
            return;
        }
        fetchMinecraftVersion(metadataUrl);
    });
}

bool MinecraftLauncher::fileMatchesSha512(const QString &path, const QString &expectedHash) const {
    if (expectedHash.isEmpty())
        return true;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    QCryptographicHash hash(QCryptographicHash::Sha512);
    while (!file.atEnd()) {
        const QByteArray chunk = file.read(1024 * 1024);
        if (chunk.isEmpty() && file.error() != QFile::NoError)
            return false;
        hash.addData(chunk);
    }
    return QString::fromLatin1(hash.result().toHex()).compare(expectedHash, Qt::CaseInsensitive) == 0;
}

void MinecraftLauncher::fetchMinecraftVersion(const QString &metadataUrl) {
    getJson(QUrl(metadataUrl), [this](const QJsonObject &metadata) {
        m_gameMetadata = metadata;
        const QJsonObject javaVersion = metadata.value(QStringLiteral("javaVersion")).toObject();
        int fallbackJava = 8;
        const QRegularExpression versionMatch(QStringLiteral("^1\\.(\\d+)"));
        const auto match = versionMatch.match(m_gameVersion);
        if (match.hasMatch()) {
            const int minor = match.captured(1).toInt();
            if (minor >= 20) fallbackJava = 21;
            else if (minor >= 18) fallbackJava = 17;
            else if (minor >= 17) fallbackJava = 16;
        }
        m_requiredJavaMajor = javaVersion.value(QStringLiteral("majorVersion")).toInt(fallbackJava);
        if (m_loader == QStringLiteral("Fabric")) fetchFabricProfile();
        else if (m_loader == QStringLiteral("Quilt")) fetchQuiltProfile();
        else { m_fabricVersion = m_gameVersion; m_mainClass = jsonString(metadata, QStringLiteral("mainClass")); fetchAssetIndex(metadata, QJsonObject()); }
    });
}

void MinecraftLauncher::fetchFabricProfile() {
    emit progressChanged(QStringLiteral("Consultando versões do Fabric para Minecraft %1...").arg(m_gameVersion), 1);
    auto loadProfile = [this](const QString &loaderVersion) {
        if (loaderVersion.isEmpty()) {
            fail(QStringLiteral("Não foi possível identificar uma versão compatível do Fabric."));
            return;
        }
        const QUrl profileUrl(kFabricMetaUrl + m_gameVersion + QLatin1Char('/') + loaderVersion + QStringLiteral("/profile/json"));
        getJson(profileUrl, [this](const QJsonObject &profile) {
            m_fabricVersion = jsonString(profile, QStringLiteral("id"));
            if (m_fabricVersion.isEmpty()) {
                fail(QStringLiteral("O repositório oficial do Fabric não retornou um perfil compatível."));
                return;
            }
            m_mainClass = jsonString(profile, QStringLiteral("mainClass"));
            if (m_mainClass.isEmpty()) m_mainClass = jsonString(m_gameMetadata, QStringLiteral("mainClass"));
            fetchAssetIndex(m_gameMetadata, profile);
        });
    };
    if (!m_requestedLoaderVersion.isEmpty()) {
        loadProfile(m_requestedLoaderVersion);
        return;
    }
    getJson(QUrl(kFabricMetaUrl + m_gameVersion), [this, loadProfile](const QJsonObject &versionsObject) {
        const QJsonArray versions = versionsObject.value(QStringLiteral("_goatArray")).toArray();
        if (versions.isEmpty()) {
            fail(QStringLiteral("O repositório oficial do Fabric não retornou versões para Minecraft %1.").arg(m_gameVersion));
            return;
        }
        const QString loaderVersion = jsonString(versions.first().toObject().value(QStringLiteral("loader")).toObject(),
                                                 QStringLiteral("version"));
        loadProfile(loaderVersion);
    });
}

void MinecraftLauncher::fetchQuiltProfile() {
    const QString base = QStringLiteral("https://meta.quiltmc.org/v3/versions/loader/");
    auto loadProfile = [this, base](const QString &loaderVersion) {
        if (loaderVersion.isEmpty()) {
            fail(QStringLiteral("Não foi possível identificar uma versão compatível do Quilt."));
            return;
        }
        const QUrl profileUrl(base + m_gameVersion + QLatin1Char('/') + loaderVersion + QStringLiteral("/profile/json"));
        getJson(profileUrl, [this](const QJsonObject &profile) {
            m_fabricVersion = jsonString(profile, QStringLiteral("id"));
            if (m_fabricVersion.isEmpty()) {
                fail(QStringLiteral("O repositório oficial do Quilt não retornou um perfil compatível."));
                return;
            }
            m_mainClass = jsonString(profile, QStringLiteral("mainClass"));
            if (m_mainClass.isEmpty()) m_mainClass = jsonString(m_gameMetadata, QStringLiteral("mainClass"));
            fetchAssetIndex(m_gameMetadata, profile);
        });
    };
    if (!m_requestedLoaderVersion.isEmpty()) {
        loadProfile(m_requestedLoaderVersion);
        return;
    }
    emit progressChanged(QStringLiteral("Consultando versões do Quilt para Minecraft %1...").arg(m_gameVersion), 1);
    getJson(QUrl(base + m_gameVersion), [this, loadProfile](const QJsonObject &versionsObject) {
        const QJsonArray versions = versionsObject.value(QStringLiteral("_goatArray")).toArray();
        if (versions.isEmpty()) {
            fail(QStringLiteral("O repositório oficial do Quilt não retornou versões para Minecraft %1.").arg(m_gameVersion));
            return;
        }
        const QString loaderVersion = jsonString(versions.first().toObject().value(QStringLiteral("loader")).toObject(),
                                                 QStringLiteral("version"));
        loadProfile(loaderVersion);
    });
}

void MinecraftLauncher::fetchAssetIndex(const QJsonObject &versionMetadata, const QJsonObject &fabricProfile) {
    Q_UNUSED(fabricProfile);
    const QJsonObject assetIndex = versionMetadata.value(QStringLiteral("assetIndex")).toObject();
    const QString url = jsonString(assetIndex, QStringLiteral("url"));
    m_assetIndexId = jsonString(assetIndex, QStringLiteral("id"));
    if (url.isEmpty() || m_assetIndexId.isEmpty()) {
        fail(QStringLiteral("O manifesto do Minecraft não contém o índice de recursos necessário."));
        return;
    }
    getJson(QUrl(url), [this, versionMetadata, fabricProfile](const QJsonObject &assets) {
        m_gameMetadata.insert(QStringLiteral("_goatAssetIndex"), assets);
        m_fabricProfile = fabricProfile;
        // O índice fica em memória até a fila de downloads ser montada.
        fetchJavaRuntime(versionMetadata);
    });
}

void MinecraftLauncher::fetchJavaRuntime(const QJsonObject &versionMetadata) {
    m_javaPath = findJavaExecutable(m_requiredJavaMajor);
    if (!m_javaPath.isEmpty()) {
        const QJsonObject assets = m_gameMetadata.value(QStringLiteral("_goatAssetIndex")).toObject();
        prepareDownloadQueue(versionMetadata, m_fabricProfile, assets, QJsonObject());
        return;
    }

    if (!versionMetadata.value(QStringLiteral("javaVersion")).isObject()) {
        fail(QStringLiteral("Minecraft %1 precisa de Java %2 instalado no Windows."
                            " Instale essa versão do Java e tente novamente.")
                 .arg(m_gameVersion).arg(m_requiredJavaMajor));
        return;
    }

    const QJsonObject javaVersion = versionMetadata.value(QStringLiteral("javaVersion")).toObject();
    m_runtimeComponent = jsonString(javaVersion, QStringLiteral("component"));
    if (m_runtimeComponent.isEmpty())
        m_runtimeComponent = QStringLiteral("java-runtime-gamma");

    emit progressChanged(QStringLiteral("Preparando Java %1 para iniciar o Minecraft...").arg(m_requiredJavaMajor), 2);
    getJson(QUrl(kJavaRuntimeManifestUrl), [this, versionMetadata](const QJsonObject &catalog) {
        const QJsonObject windowsRuntimes = catalog.value(QStringLiteral("windows-x64")).toObject();
        const QJsonArray componentVersions = windowsRuntimes.value(m_runtimeComponent).toArray();
        if (componentVersions.isEmpty()) {
            fail(QStringLiteral("O repositório oficial não encontrou o Java %1 para Windows 64 bits.").arg(m_requiredJavaMajor));
            return;
        }

        const QJsonObject manifestInfo = componentVersions.first().toObject().value(QStringLiteral("manifest")).toObject();
        const QString manifestUrl = jsonString(manifestInfo, QStringLiteral("url"));
        if (manifestUrl.isEmpty()) {
            fail(QStringLiteral("O manifesto do Java %1 está indisponível.").arg(m_requiredJavaMajor));
            return;
        }
        m_runtimeDirectory = QDir(m_rootDirectory).filePath(QStringLiteral("runtime/%1").arg(m_runtimeComponent));
        getJson(QUrl(manifestUrl), [this, versionMetadata](const QJsonObject &runtimeManifest) {
            const QJsonObject assets = m_gameMetadata.value(QStringLiteral("_goatAssetIndex")).toObject();
            prepareDownloadQueue(versionMetadata, m_fabricProfile, assets, runtimeManifest);
        });
    });
}

void MinecraftLauncher::prepareDownloadQueue(const QJsonObject &versionMetadata,
                                            const QJsonObject &fabricProfile,
                                            const QJsonObject &assetIndex,
                                            const QJsonObject &runtimeManifest) {
    m_downloadTasks.clear();
    m_downloadPaths.clear();
    m_classpath.clear();
    m_classpathSet.clear();
    m_classpathLibraryPaths.clear();
    m_nativeArchives.clear();
    m_runtimeLinks.clear();

    const QString versionDirectory = QDir(m_versionsDirectory).filePath(m_gameVersion);
    m_clientJarPath = QDir(versionDirectory).filePath(m_gameVersion + QStringLiteral(".jar"));
    addDownload(QUrl(jsonString(versionMetadata.value(QStringLiteral("downloads")).toObject()
                                    .value(QStringLiteral("client")).toObject(), QStringLiteral("url"))),
                m_clientJarPath,
                versionMetadata.value(QStringLiteral("downloads")).toObject()
                    .value(QStringLiteral("client")).toObject().value(QStringLiteral("size")).toInteger(-1));
    addClasspathEntry(m_clientJarPath);

    addLibraryDownloads(versionMetadata.value(QStringLiteral("libraries")).toArray());
    addLibraryDownloads(fabricProfile.value(QStringLiteral("libraries")).toArray());

    const QJsonObject assetIndexInfo = versionMetadata.value(QStringLiteral("assetIndex")).toObject();
    const QString assetIndexPath = QDir(m_assetsDirectory).filePath(QStringLiteral("indexes/%1.json").arg(m_assetIndexId));
    addDownload(QUrl(jsonString(assetIndexInfo, QStringLiteral("url"))), assetIndexPath,
                assetIndexInfo.value(QStringLiteral("size")).toInteger(-1));

    const QJsonObject objects = assetIndex.value(QStringLiteral("objects")).toObject();
    const QJsonObject assetIndexInfoForUrl = versionMetadata.value(QStringLiteral("assetIndex")).toObject();
    Q_UNUSED(assetIndexInfoForUrl);
    const QString resourcesBase = QStringLiteral("https://resources.download.minecraft.net/");
    for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
        const QJsonObject object = it.value().toObject();
        const QString hash = jsonString(object, QStringLiteral("hash"));
        if (hash.size() < 2)
            continue;
        const QString relative = QStringLiteral("objects/%1/%2").arg(hash.left(2), hash);
        const QString destination = QDir(m_assetsDirectory).filePath(relative);
        addDownload(QUrl(resourcesBase + hash.left(2) + QLatin1Char('/') + hash), destination,
                    object.value(QStringLiteral("size")).toInteger(-1));
    }

    const QJsonObject logging = versionMetadata.value(QStringLiteral("logging")).toObject()
                                    .value(QStringLiteral("client")).toObject();
    const QJsonObject loggingFile = logging.value(QStringLiteral("file")).toObject();
    if (!loggingFile.isEmpty()) {
        const QString loggingId = jsonString(loggingFile, QStringLiteral("id"));
        m_loggingConfigurationPath = QDir(m_assetsDirectory).filePath(QStringLiteral("log_configs/%1").arg(loggingId));
        addDownload(QUrl(jsonString(loggingFile, QStringLiteral("url"))), m_loggingConfigurationPath,
                    loggingFile.value(QStringLiteral("size")).toInteger(-1));
    }

    if (!runtimeManifest.isEmpty()) {
        const QJsonObject files = runtimeManifest.value(QStringLiteral("files")).toObject();
        for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
            const QString relativePath = QDir::cleanPath(it.key());
            if (relativePath.startsWith(QStringLiteral("../")) || QDir::isAbsolutePath(relativePath) || relativePath.contains(QLatin1Char(':')))
                continue;

            const QJsonObject fileInfo = it.value().toObject();
            const QString type = jsonString(fileInfo, QStringLiteral("type"));
            const QString destination = QDir(m_runtimeDirectory).filePath(relativePath);
            if (type == QStringLiteral("file")) {
                const QJsonObject raw = fileInfo.value(QStringLiteral("downloads")).toObject()
                                            .value(QStringLiteral("raw")).toObject();
                const QString url = jsonString(raw, QStringLiteral("url"));
                if (!url.isEmpty()) {
                    addDownload(QUrl(url), destination, raw.value(QStringLiteral("size")).toInteger(-1));
                }
            } else if (type == QStringLiteral("link")) {
                const QString target = jsonString(fileInfo, QStringLiteral("target"));
                if (!target.isEmpty())
                    m_runtimeLinks.insert(destination, QDir(m_runtimeDirectory).filePath(target));
            }
        }
    }

m_totalTasks = m_downloadTasks.size();
    m_completedTasks = 0;
    m_nextTask = 0;
    m_nativeDirectory = QDir(m_gameDirectory).filePath(QStringLiteral(".natives/%1").arg(m_gameVersion));
    if (!QDir().mkpath(m_nativeDirectory)) {
        fail(QStringLiteral("Não foi possível preparar as bibliotecas nativas do Minecraft."));
        return;
    }
    emit progressChanged(QStringLiteral("Preparando %1 arquivos de Minecraft %2...").arg(m_totalTasks).arg(m_gameVersion), 3);
    startDownloads();
}

void MinecraftLauncher::addLibraryDownloads(const QJsonArray &libraries) {
    for (const QJsonValue &libraryValue : libraries) {
        const QJsonObject library = libraryValue.toObject();
        if (!libraryRulesAllow(library))
            continue;

        const QString coordinate = jsonString(library, QStringLiteral("name"));
        const QStringList coordinateParts = coordinate.section(QLatin1Char('@'), 0, 0).split(QLatin1Char(':'));
        const QString classifier = coordinateParts.size() > 3 ? coordinateParts.at(3) : QString();
        const bool isNativeArtifact = classifier.startsWith(QStringLiteral("natives-"));
        const QString architecture = QSysInfo::currentCpuArchitecture().toLower();
        if ((classifier.endsWith(QStringLiteral("-arm64")) &&
             !architecture.contains(QStringLiteral("arm")) && !architecture.contains(QStringLiteral("aarch"))) ||
            (classifier.endsWith(QStringLiteral("-x86")) &&
             (architecture.contains(QStringLiteral("64")) || architecture.contains(QStringLiteral("arm")))) ||
            (classifier == QStringLiteral("natives-windows") &&
             (architecture.contains(QStringLiteral("arm")) || architecture.contains(QStringLiteral("aarch"))))) {
            continue;
        }

        const QJsonObject downloads = library.value(QStringLiteral("downloads")).toObject();
        const QJsonObject artifact = downloads.value(QStringLiteral("artifact")).toObject();
        QString artifactPath = jsonString(artifact, QStringLiteral("path"));
        if (artifactPath.isEmpty() && !coordinate.isEmpty())
            artifactPath = libraryRelativePath(coordinate);
        if (!artifactPath.isEmpty()) {
            const QString absolutePath = QDir(m_librariesDirectory).filePath(artifactPath);
            QString artifactUrl = jsonString(artifact, QStringLiteral("url"));
            if (artifactUrl.isEmpty()) {
                QString baseUrl = jsonString(library, QStringLiteral("url"));
                if (baseUrl.isEmpty())
                    baseUrl = QStringLiteral("https://libraries.minecraft.net/");
                if (!baseUrl.endsWith(QLatin1Char('/')))
                    baseUrl.append(QLatin1Char('/'));
                artifactUrl = baseUrl + artifactPath;
            }
            if (isNativeArtifact) {
                addDownload(QUrl(artifactUrl), absolutePath, artifact.value(QStringLiteral("size")).toInteger(-1), true);
            } else {
                addDownload(QUrl(artifactUrl), absolutePath, artifact.value(QStringLiteral("size")).toInteger(-1));

                QString libraryKey;
                if (coordinateParts.size() >= 3) {
                    libraryKey = coordinateParts.at(0) + QLatin1Char(':') + coordinateParts.at(1);
                    if (!classifier.isEmpty())
                        libraryKey += QLatin1Char(':') + classifier;
                }

                const QString classpathPath = QDir::cleanPath(QFileInfo(absolutePath).absoluteFilePath());
                if (!libraryKey.isEmpty()) {
                    const QString previousPath = m_classpathLibraryPaths.value(libraryKey);
                    if (!previousPath.isEmpty() && previousPath != classpathPath) {
                        m_classpath.removeAll(previousPath);
                        m_classpathSet.remove(previousPath);
                    }
                    m_classpathLibraryPaths.insert(libraryKey, classpathPath);
                }
                addClasspathEntry(absolutePath);
            }
        }

        const QJsonObject natives = library.value(QStringLiteral("natives")).toObject();
        const QJsonObject classifiers = downloads.value(QStringLiteral("classifiers")).toObject();
        QString nativeClassifier = jsonString(natives, QStringLiteral("windows"));
        if (nativeClassifier.isEmpty())
            continue;
        nativeClassifier.replace(QStringLiteral("${arch}"), QSysInfo::currentCpuArchitecture().contains(QStringLiteral("64"))
                                                              ? QStringLiteral("64") : QStringLiteral("32"));
        const QJsonObject nativeArtifact = classifiers.value(nativeClassifier).toObject();
        const QString nativePath = jsonString(nativeArtifact, QStringLiteral("path"));
        const QString nativeUrl = jsonString(nativeArtifact, QStringLiteral("url"));
        if (!nativePath.isEmpty() && !nativeUrl.isEmpty()) {
            addDownload(QUrl(nativeUrl), QDir(m_librariesDirectory).filePath(nativePath),
                        nativeArtifact.value(QStringLiteral("size")).toInteger(-1), true);
        }
    }
}

void MinecraftLauncher::addDownload(const QUrl &url, const QString &path, qint64 expectedSize,
                                    bool extractAsNative, const QString &expectedSha512) {
    if (!url.isValid() || url.scheme().isEmpty() || path.isEmpty())
        return;
    const QString absolutePath = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (m_downloadPaths.contains(absolutePath))
        return;
    m_downloadPaths.insert(absolutePath);
    m_downloadTasks.append({url, absolutePath, expectedSize, extractAsNative, expectedSha512});
}

bool MinecraftLauncher::libraryRulesAllow(const QJsonObject &library) const {
    const QJsonArray rules = library.value(QStringLiteral("rules")).toArray();
    if (rules.isEmpty())
        return true;

    bool allowed = false;
    for (const QJsonValue &ruleValue : rules) {
        const QJsonObject rule = ruleValue.toObject();
        if (ruleMatches(rule))
            allowed = jsonString(rule, QStringLiteral("action")) == QStringLiteral("allow");
    }
    return allowed;
}

bool MinecraftLauncher::ruleMatches(const QJsonObject &rule) const {
    const QJsonObject os = rule.value(QStringLiteral("os")).toObject();
    const QString name = jsonString(os, QStringLiteral("name"));
    if (!name.isEmpty() && name != QStringLiteral("windows"))
        return false;

    const QString architecture = jsonString(os, QStringLiteral("arch"));
    if (!architecture.isEmpty()) {
        const QString currentArchitecture = QSysInfo::currentCpuArchitecture();
        if (!QRegularExpression(architecture).match(currentArchitecture).hasMatch())
            return false;
    }

    const QString versionPattern = jsonString(os, QStringLiteral("version"));
    if (!versionPattern.isEmpty() &&
        !QRegularExpression(versionPattern).match(QSysInfo::productVersion()).hasMatch())
        return false;

    const QJsonObject features = rule.value(QStringLiteral("features")).toObject();
    for (auto it = features.constBegin(); it != features.constEnd(); ++it) {
        if (it.value().toBool(false))
            return false;
    }
    return true;
}

QString MinecraftLauncher::libraryRelativePath(const QString &coordinate) const {
    QString normalized = coordinate;
    const int extensionIndex = normalized.indexOf(QLatin1Char('@'));
    QString extension = QStringLiteral("jar");
    if (extensionIndex >= 0) {
        extension = normalized.mid(extensionIndex + 1);
        normalized.truncate(extensionIndex);
    }
    const QStringList parts = normalized.split(QLatin1Char(':'));
    if (parts.size() < 3)
        return QString();

    QString groupPath = parts.at(0);
    groupPath.replace(QLatin1Char('.'), QLatin1Char('/'));
    const QString artifact = parts.at(1);
    const QString version = parts.at(2);
    QString filename = artifact + QLatin1Char('-') + version;
    if (parts.size() > 3)
        filename += QLatin1Char('-') + parts.at(3);
    filename += QLatin1Char('.') + extension;
    return QDir::cleanPath(groupPath + QLatin1Char('/') + artifact + QLatin1Char('/') + version + QLatin1Char('/') + filename);
}

void MinecraftLauncher::addClasspathEntry(const QString &path) {
    const QString normalized = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (!m_classpathSet.contains(normalized)) {
        m_classpathSet.insert(normalized);
        m_classpath.append(normalized);
    }
}

void MinecraftLauncher::startDownloads() {
    if (m_failed)
        return;
    if (m_totalTasks == 0) {
        finishDownloads();
        return;
    }
    scheduleDownloads();
}

void MinecraftLauncher::scheduleDownloads() {
    if (m_failed || m_stopping)
        return;

    constexpr int maximumConcurrentDownloads = 8;
    while (m_activeDownloads.size() < maximumConcurrentDownloads && m_nextTask < m_downloadTasks.size()) {
        const DownloadTask task = m_downloadTasks.at(m_nextTask++);
        const QFileInfo existing(task.path);
        if (existing.isFile() && (task.expectedSize < 0 || existing.size() == task.expectedSize) &&
            fileMatchesSha512(task.path, task.expectedSha512)) {
            if (task.extractAsNative)
                m_nativeArchives.append(task.path);
            ++m_completedTasks;
            updateProgress();
            continue;
        }

        if (!QDir().mkpath(QFileInfo(task.path).absolutePath())) {
            fail(QStringLiteral("Não foi possível criar a pasta para baixar %1.").arg(task.path));
            return;
        }
        auto *file = new QSaveFile(task.path);
        if (!file->open(QIODevice::WriteOnly)) {
            delete file;
            fail(QStringLiteral("Não foi possível gravar o arquivo %1.").arg(task.path));
            return;
        }

        QNetworkRequest request(task.url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("GoatLauncher/1.0"));
        QNetworkReply *reply = m_network->get(request);
        m_activeDownloads.insert(reply, {task, file});
        connect(reply, &QIODevice::readyRead, this, [this, reply]() {
            auto it = m_activeDownloads.find(reply);
            if (it == m_activeDownloads.end() || !it->file || m_failed || m_stopping)
                return;
            if (it->file->write(reply->readAll()) < 0)
                fail(QStringLiteral("Não foi possível gravar um arquivo baixado para o Minecraft."));
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply]() { handleDownloadFinished(reply); });
    }

    if (m_activeDownloads.isEmpty() && m_nextTask >= m_downloadTasks.size())
        finishDownloads();
}

void MinecraftLauncher::handleDownloadFinished(QNetworkReply *reply) {
    if (!m_activeDownloads.contains(reply)) {
        reply->deleteLater();
        return;
    }
    ActiveDownload active = m_activeDownloads.take(reply);
    if (active.file && !m_failed && !m_stopping)
        active.file->write(reply->readAll());
    else
        reply->readAll();

    const QString errorText = reply->errorString();
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString path = active.task.path;
    const qint64 expectedSize = active.task.expectedSize;
    const QString expectedSha512 = active.task.expectedSha512;
    const bool extractAsNative = active.task.extractAsNative;
    const qint64 receivedSize = active.file ? active.file->size() : 0;

    bool saved = false;
    if (active.file) {
        if (m_failed || m_stopping || networkError != QNetworkReply::NoError ||
            (expectedSize >= 0 && receivedSize != expectedSize)) {
            active.file->cancelWriting();
        } else {
            saved = active.file->commit();
        }
        delete active.file;
    }
    reply->deleteLater();

    if (m_failed || m_stopping)
        return;
    if (networkError != QNetworkReply::NoError) {
        fail(QStringLiteral("Falha ao baixar %1: %2").arg(path, errorText));
        return;
    }
    if (expectedSize >= 0 && receivedSize != expectedSize) {
        fail(QStringLiteral("O arquivo baixado ficou incompleto: %1.").arg(path));
        return;
    }
    if (!saved) {
        fail(QStringLiteral("Não foi possível salvar o arquivo baixado: %1.").arg(path));
        return;
    }


    if (extractAsNative)
        m_nativeArchives.append(path);
    ++m_completedTasks;
    updateProgress();
    scheduleDownloads();
}

void MinecraftLauncher::updateProgress(const QString &message) {
    const int percent = m_totalTasks > 0 ? qMin(95, (m_completedTasks * 95) / m_totalTasks) : 0;
    const QString text = message.isEmpty()
        ? QStringLiteral("Baixando arquivos do Minecraft: %1 de %2")
              .arg(m_completedTasks).arg(m_totalTasks)
        : message;
    emit progressChanged(text, percent);
}

void MinecraftLauncher::finishDownloads() {
    if (m_failed || m_stopping)
        return;

    emit progressChanged(QStringLiteral("Preparando os arquivos do Fabric..."), 96);
    for (auto it = m_runtimeLinks.constBegin(); it != m_runtimeLinks.constEnd(); ++it) {
        if (QFileInfo::exists(it.key()))
            continue;
        if (!QFileInfo::exists(it.value()))
            continue;
        QDir().mkpath(QFileInfo(it.key()).absolutePath());
        if (!QFile::copy(it.value(), it.key())) {
            fail(QStringLiteral("Não foi possível preparar um arquivo do Java: %1.").arg(it.key()));
            return;
        }
    }

    for (const QString &archive : std::as_const(m_nativeArchives)) {
        QString error;
        if (!extractNativeArchive(archive, &error)) {
            fail(error);
            return;
        }
    }

    if (m_javaPath.isEmpty()) {
        m_javaPath = QDir(m_runtimeDirectory).filePath(QStringLiteral("bin/java.exe"));
        if (!QFileInfo::exists(m_javaPath))
            m_javaPath = QDir(m_runtimeDirectory).filePath(QStringLiteral("bin/javaw.exe"));
    }
    if (m_javaPath.isEmpty() || !QFileInfo::exists(m_javaPath)) {
        fail(QStringLiteral("O Java necessário não foi instalado. Tente iniciar a instância novamente."));
        return;
    }
    launchGame();
}

QString MinecraftLauncher::findJavaExecutable(int requiredMajor) const {
    QStringList candidates;
    const QString javaOnPath = QStandardPaths::findExecutable(QStringLiteral("java.exe"));
    const QString javawOnPath = QStandardPaths::findExecutable(QStringLiteral("javaw.exe"));
    if (!javaOnPath.isEmpty())
        candidates.append(javaOnPath);
    if (!javawOnPath.isEmpty())
        candidates.append(javawOnPath);

    const QString appData = qEnvironmentVariable("APPDATA");
    if (!appData.isEmpty()) {
        const QString officialRuntime = QDir(appData).filePath(QStringLiteral(".minecraft/runtime"));
        QDirIterator iterator(officialRuntime, {QStringLiteral("java.exe"), QStringLiteral("javaw.exe")},
                              QDir::Files, QDirIterator::Subdirectories);
        while (iterator.hasNext())
            candidates.append(iterator.next());
    }

    const QString ownRuntime = QDir(m_rootDirectory).filePath(QStringLiteral("runtime"));
    QDirIterator ownIterator(ownRuntime, {QStringLiteral("java.exe"), QStringLiteral("javaw.exe")},
                             QDir::Files, QDirIterator::Subdirectories);
    while (ownIterator.hasNext())
        candidates.append(ownIterator.next());

    QSet<QString> checked;
    for (const QString &candidate : candidates) {
        if (checked.contains(candidate))
            continue;
        checked.insert(candidate);
        if (javaMajorVersion(candidate) == requiredMajor)
            return candidate;
    }
    return QString();
}

int MinecraftLauncher::javaMajorVersion(const QString &javaPath) const {
    QProcess process;
    suppressChildConsole(process);
    process.start(javaPath, {QStringLiteral("-version")});
    if (!process.waitForStarted(3000))
        return 0;
    if (!process.waitForFinished(5000)) {
        process.kill();
        process.waitForFinished();
        return 0;
    }
    const QString output = QString::fromLocal8Bit(process.readAllStandardError() + process.readAllStandardOutput());
    const QRegularExpression expression(QStringLiteral("(?i)(?:version\\s+\"|openjdk\\s+)(\\d+)"));
    const auto match = expression.match(output);
    if (!match.hasMatch())
        return 0;
    int major = match.captured(1).toInt();
    if (major == 1) {
        const QRegularExpression legacy(QStringLiteral("version\\s+\"1\\.(\\d+)"), QRegularExpression::CaseInsensitiveOption);
        const auto legacyMatch = legacy.match(output);
        if (legacyMatch.hasMatch())
            major = legacyMatch.captured(1).toInt();
    }
    return major;
}

bool MinecraftLauncher::extractNativeArchive(const QString &archivePath, QString *errorMessage) const {
    const QString zipPath = archivePath + QStringLiteral(".zip");
    if (QFile::exists(zipPath) && !QFile::remove(zipPath)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Não foi possível preparar a biblioteca nativa %1.").arg(archivePath);
        return false;
    }
    if (!QFile::copy(archivePath, zipPath)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Não foi possível abrir a biblioteca nativa %1.").arg(archivePath);
        return false;
    }

    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("GOAT_NATIVE_ARCHIVE"), zipPath);
    environment.insert(QStringLiteral("GOAT_NATIVE_DESTINATION"), m_nativeDirectory);
    process.setProcessEnvironment(environment);
    suppressChildConsole(process);
    process.start(QStringLiteral("powershell.exe"), {
        QStringLiteral("-NoLogo"), QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
        QStringLiteral("-Command"),
        QStringLiteral("Expand-Archive -LiteralPath $env:GOAT_NATIVE_ARCHIVE -DestinationPath $env:GOAT_NATIVE_DESTINATION -Force")
    });
    const bool started = process.waitForStarted(5000);
    const bool finished = started && process.waitForFinished(60000);
    const bool success = finished && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    if (!finished && process.state() != QProcess::NotRunning)
        process.kill();
    QFile::remove(zipPath);
    if (!success) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Não foi possível extrair as bibliotecas nativas do Minecraft.");
        return false;
    }
    return true;
}

void MinecraftLauncher::launchGame() {
    if (m_classpath.isEmpty()) {
        fail(QStringLiteral("As bibliotecas do Minecraft não foram preparadas corretamente."));
        return;
    }
    if (m_mainClass.isEmpty()) {
        fail(QStringLiteral("Os metadados do Minecraft não informaram a classe de inicialização."));
        return;
    }

    QByteArray offlineUuidBytes = QCryptographicHash::hash(
        (QStringLiteral("OfflinePlayer:") + m_username).toUtf8(), QCryptographicHash::Md5);
    if (offlineUuidBytes.size() == 16) {
        auto *bytes = reinterpret_cast<unsigned char *>(offlineUuidBytes.data());
        bytes[6] = static_cast<unsigned char>((bytes[6] & 0x0f) | 0x30);
        bytes[8] = static_cast<unsigned char>((bytes[8] & 0x3f) | 0x80);
    }
    const QString uuid = QUuid::fromRfc4122(offlineUuidBytes).toString(QUuid::WithoutBraces);

    const QString nativesPath = QDir::toNativeSeparators(m_nativeDirectory);
    const QString classpathStr = m_classpath.join(QLatin1Char(';'));
    const bool usesModLoaderProfile = m_loader == QStringLiteral("Fabric") || m_loader == QStringLiteral("Quilt");
    const QString versionName = usesModLoaderProfile ? m_fabricVersion : m_gameVersion;
    const QHash<QString, QString> substitutions = {
        {QStringLiteral("${auth_player_name}"), m_username},
        {QStringLiteral("${version_name}"), versionName},
        {QStringLiteral("${game_directory}"), QDir::toNativeSeparators(m_gameDirectory)},
        {QStringLiteral("${assets_root}"), QDir::toNativeSeparators(m_assetsDirectory)},
        {QStringLiteral("${assets_index_name}"), m_assetIndexId},
        {QStringLiteral("${auth_uuid}"), uuid},
        {QStringLiteral("${auth_access_token}"), QStringLiteral("0")},
        {QStringLiteral("${user_type}"), QStringLiteral("legacy")},
        {QStringLiteral("${version_type}"), jsonString(m_gameMetadata, QStringLiteral("type"))},
        {QStringLiteral("${user_properties}"), QStringLiteral("{}")},
        {QStringLiteral("${clientid}"), QStringLiteral("00000000000000000000000000000000")},
        {QStringLiteral("${auth_xuid}"), QStringLiteral("0")},
        {QStringLiteral("${natives_directory}"), nativesPath},
        {QStringLiteral("${classpath}"), classpathStr},
        {QStringLiteral("${classpath_separator}"), QStringLiteral(";")},
        {QStringLiteral("${library_directory}"), QDir::toNativeSeparators(m_librariesDirectory)},
        {QStringLiteral("${launcher_name}"), QStringLiteral("GoatLauncher")},
        {QStringLiteral("${launcher_version}"), QStringLiteral("1.0")}
    };
    auto substitute = [&substitutions](QString token) {
        for (auto it = substitutions.cbegin(); it != substitutions.cend(); ++it)
            token.replace(it.key(), it.value());
        return token;
    };

    auto collectRuleArgs = [this, &substitute](const QJsonArray &entries) {
        QStringList collected;
        for (const QJsonValue &entry : entries) {
            QStringList values;
            if (entry.isString()) {
                values.append(entry.toString());
            } else if (entry.isObject()) {
                const QJsonObject argument = entry.toObject();
                const QJsonArray rules = argument.value(QStringLiteral("rules")).toArray();
                bool allowed = rules.isEmpty();
                for (const QJsonValue &rule : rules) {
                    if (ruleMatches(rule.toObject()))
                        allowed = jsonString(rule.toObject(), QStringLiteral("action")) == QStringLiteral("allow");
                }
                if (!allowed)
                    continue;
                const QJsonValue value = argument.value(QStringLiteral("value"));
                if (value.isString())
                    values.append(value.toString());
                else
                    for (const QJsonValue &item : value.toArray())
                        values.append(item.toString());
            }
            for (const QString &value : values)
                collected.append(substitute(value));
        }
        return collected;
    };

    QStringList arguments = {
        QStringLiteral("-Xms1G"),
        QStringLiteral("-Xmx%1G").arg(m_memoryGb),
        QStringLiteral("-XX:+UnlockExperimentalVMOptions"),
        QStringLiteral("-XX:+UseG1GC"),
        QStringLiteral("-XX:G1NewSizePercent=20"),
        QStringLiteral("-XX:G1ReservePercent=20"),
        QStringLiteral("-XX:MaxGCPauseMillis=50"),
        QStringLiteral("-Dminecraft.applet.TargetDirectory=%1").arg(QDir::toNativeSeparators(m_gameDirectory)),
        QStringLiteral("-Dlog4j2.formatMsgNoLookups=true")
    };

    const QJsonObject metadataArguments = m_gameMetadata.value(QStringLiteral("arguments")).toObject();
    const QStringList metadataJvmArgs = collectRuleArgs(metadataArguments.value(QStringLiteral("jvm")).toArray());
    const QStringList fabricJvmArgs = usesModLoaderProfile
        ? collectRuleArgs(m_fabricProfile.value(QStringLiteral("arguments")).toObject().value(QStringLiteral("jvm")).toArray())
        : QStringList();

    for (const QString &subDir : {QStringLiteral("java"), QStringLiteral("jna"), QStringLiteral("lwjgl"), QStringLiteral("netty")})
        QDir().mkpath(QDir(m_nativeDirectory).filePath(subDir));

    if (!metadataJvmArgs.isEmpty()) {
        for (const QString &arg : metadataJvmArgs) {
            if (arg.startsWith(QStringLiteral("-Djava.library.path=")))
                arguments.append(QStringLiteral("-Djava.library.path=%1;%2\\java").arg(nativesPath, nativesPath));
            else
                arguments.append(arg);
        }
        for (const QString &arg : fabricJvmArgs) {
            if (!arguments.contains(arg))
                arguments.insert(qMax(0, arguments.indexOf(QStringLiteral("-cp"))), arg);
        }
        if (!arguments.contains(QStringLiteral("-cp"))) {
            arguments.append(QStringLiteral("-cp"));
            arguments.append(classpathStr);
        }
    } else {
        arguments << QStringLiteral("-Djava.library.path=%1").arg(nativesPath)
                  << QStringLiteral("-Djna.tmpdir=%1").arg(nativesPath)
                  << QStringLiteral("-Dorg.lwjgl.system.SharedLibraryExtractPath=%1").arg(nativesPath)
                  << QStringLiteral("-Dio.netty.native.workdir=%1").arg(nativesPath)
                  << QStringLiteral("-Dminecraft.launcher.brand=GoatLauncher")
                  << QStringLiteral("-Dminecraft.launcher.version=1.0");
        arguments.append(fabricJvmArgs);
        arguments << QStringLiteral("-cp") << classpathStr;
    }
    arguments.append(m_mainClass);

    QStringList gameArguments;
    if (m_gameMetadata.value(QStringLiteral("minecraftArguments")).isString()) {
        const QStringList rawArgs = QProcess::splitCommand(jsonString(m_gameMetadata, QStringLiteral("minecraftArguments")));
        for (const QString &token : rawArgs)
            gameArguments.append(substitute(token));
    } else if (metadataArguments.value(QStringLiteral("game")).isArray()) {
        gameArguments = collectRuleArgs(metadataArguments.value(QStringLiteral("game")).toArray());
    } else {
        gameArguments = {QStringLiteral("--username"), m_username, QStringLiteral("--version"), versionName,
                         QStringLiteral("--gameDir"), QDir::toNativeSeparators(m_gameDirectory),
                         QStringLiteral("--assetsDir"), QDir::toNativeSeparators(m_assetsDirectory),
                         QStringLiteral("--assetIndex"), m_assetIndexId, QStringLiteral("--uuid"), uuid,
                         QStringLiteral("--accessToken"), QStringLiteral("0"), QStringLiteral("--userType"),
                         QStringLiteral("legacy"), QStringLiteral("--userProperties"), QStringLiteral("{}")};
    }
    if (usesModLoaderProfile) {
        gameArguments.append(collectRuleArgs(
            m_fabricProfile.value(QStringLiteral("arguments")).toObject().value(QStringLiteral("game")).toArray()));
    }
    arguments.append(gameArguments);
    if (!m_loggingConfigurationPath.isEmpty() && QFileInfo::exists(m_loggingConfigurationPath))
        arguments.prepend(QStringLiteral("-Dlog4j.configurationFile=%1").arg(QDir::toNativeSeparators(m_loggingConfigurationPath)));

    const QString logDirectory = QDir(m_gameDirectory).filePath(QStringLiteral("logs"));
    if (!QDir().mkpath(logDirectory)) {
        fail(QStringLiteral("Não foi possível criar a pasta de logs do Minecraft."));
        return;
    }
    m_gameLogPath = QDir(logDirectory).filePath(QStringLiteral("goat-launcher.log"));
    QFile logFile(m_gameLogPath);
    if (!logFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        fail(QStringLiteral("Não foi possível criar o log de inicialização do Minecraft."));
        return;
    }
    logFile.write(QStringLiteral("Iniciando Minecraft %1 com %2\n").arg(m_gameVersion, m_loader).toUtf8());
    logFile.close();

    emit progressChanged(QStringLiteral("Iniciando Minecraft %1 com %2...").arg(m_gameVersion, m_loader), 99);
    auto *process = new QProcess(this);
    m_gameProcess = process;
    process->setProgram(m_javaPath);
    process->setArguments(arguments);
    process->setWorkingDirectory(m_gameDirectory);
    suppressChildConsole(*process);

    connect(process, &QProcess::readyReadStandardOutput, this, [this, process]() {
        appendGameLog(process->readAllStandardOutput());
    });
    connect(process, &QProcess::readyReadStandardError, this, [this, process]() {
        appendGameLog(process->readAllStandardError());
    });
    connect(process, &QProcess::started, this, [this, process]() {
        if (m_stopping) {
            process->kill();
            return;
        }
        emit progressChanged(QStringLiteral("Minecraft iniciado."), 100);
        emit launchStarted();
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_gameProcess = nullptr;
        appendGameLog(QStringLiteral("Erro ao iniciar Java: %1\n").arg(process->errorString()).toUtf8());
        fail(QStringLiteral("O Minecraft foi instalado, mas o Java não pôde ser iniciado. Log: %1")
                 .arg(QDir::toNativeSeparators(m_gameLogPath)));
        process->deleteLater();
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, process](int exitCode, QProcess::ExitStatus exitStatus) {
        appendGameLog(process->readAllStandardOutput());
        appendGameLog(process->readAllStandardError());
        if (m_gameProcess == process)
            m_gameProcess = nullptr;
        if (m_stopping) {
            process->deleteLater();
            return;
        }
        if (exitStatus == QProcess::CrashExit || exitCode != 0) {
            appendGameLog(QStringLiteral("Minecraft encerrou com código %1.\n").arg(exitCode).toUtf8());
            fail(QStringLiteral("O Minecraft fechou durante a inicialização (código %1). Log: %2")
                     .arg(exitCode).arg(QDir::toNativeSeparators(m_gameLogPath)));
        } else {
            emit gameFinished();
        }
        process->deleteLater();
    });
    process->start();
}

void MinecraftLauncher::appendGameLog(const QByteArray &contents) const {
    if (contents.isEmpty() || m_gameLogPath.isEmpty())
        return;
    QFile logFile(m_gameLogPath);
    if (!logFile.open(QIODevice::WriteOnly | QIODevice::Append))
        return;
    logFile.write(contents);
}





