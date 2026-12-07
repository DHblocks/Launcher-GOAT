#include "Modpack.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

namespace {
bool writeModpacksArray(const QString &filePath, const QJsonArray &modpacks) {
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly))
        return false;

    const QByteArray data = QJsonDocument(modpacks).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}
}

QString ModpackManager::getModpacksJsonPath() {
    if (QFile::exists("modpacks.json"))
        return "modpacks.json";
    QString appPath = QCoreApplication::applicationDirPath() + "/modpacks.json";
    if (QFile::exists(appPath))
        return appPath;
    return "modpacks.json";
}

QString ModpackManager::appDataDirectory() {
    QString roaming = qEnvironmentVariable("APPDATA").trimmed();
    if (roaming.isEmpty())
        roaming = QDir(QDir::homePath()).filePath(QStringLiteral("AppData/Roaming"));

    QDir roamingDir(roaming);
    const QString currentPath = roamingDir.filePath(QStringLiteral("Goat Launcher"));
    const QString previousPath = roamingDir.filePath(QStringLiteral("GoatLauncher"));
    if (!QFileInfo::exists(currentPath) && QFileInfo::exists(previousPath))
        roamingDir.rename(QStringLiteral("GoatLauncher"), QStringLiteral("Goat Launcher"));

    return QDir::cleanPath(currentPath);
}

QString ModpackManager::instancesDirectory() {
    return QDir(appDataDirectory()).filePath(QStringLiteral("instances"));
}

QString ModpackManager::instanceFolderName(const QString &name) {
    QString result;
    const QString invalidCharacters = QStringLiteral("<>:\"/\\|?*");
    for (const QChar character : name.trimmed()) {
        if (character.unicode() < 0x20 || invalidCharacters.contains(character))
            result.append(QLatin1Char('_'));
        else
            result.append(character);
    }

    result = result.trimmed();
    while (result.endsWith(QLatin1Char('.')))
        result.chop(1);
    while (result.startsWith(QLatin1Char('.')))
        result.remove(0, 1);
    result = result.left(100).trimmed();
    while (result.endsWith(QLatin1Char('.')))
        result.chop(1);

    const QString deviceName = result.section(QLatin1Char('.'), 0, 0).toUpper();
    static const QRegularExpression reservedName(
        QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])$"));
    if (reservedName.match(deviceName).hasMatch())
        result.prepend(QLatin1Char('_'));

    return result.isEmpty() ? QStringLiteral("Goat Instance") : result;
}

QString ModpackManager::instanceDirectoryForId(const QString &id) {
    return QDir(instancesDirectory()).filePath(instanceFolderName(id));
}

QVector<Modpack> ModpackManager::loadModpacks() {
    QVector<Modpack> list;
    const QString filePath = getModpacksJsonPath();

    QFile file(filePath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return list;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();

    if (doc.isArray()) {
        const QJsonArray arr = doc.array();
        for (const auto &val : arr) {
            if (val.isObject()) {
                QJsonObject obj = val.toObject();
                Modpack p;
                p.id = obj["id"].toString();
                p.name = obj["name"].toString();
                p.description = obj["description"].toString();
                p.imagePath = obj["imagePath"].toString();
                p.createdAt = obj["createdAt"].toString();
                p.modLoader = obj["modLoader"].toString("Fabric");
                p.gameVersion = obj["gameVersion"].toString("1.21.4");
                p.modLoaderVersion = obj["modLoaderVersion"].toString();
                p.modrinthProjectId = obj["modrinthProjectId"].toString();
                p.modrinthVersionId = obj["modrinthVersionId"].toString();
                p.isOfficial = obj["isOfficial"].toBool(false);
                list.append(p);
            }
        }
    }

    return list;
}

bool ModpackManager::saveModpack(const Modpack &pack) {
    const QString filePath = getModpacksJsonPath();
    QJsonArray arr;

    QFile loadFile(filePath);
    if (loadFile.exists() && loadFile.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(loadFile.readAll());
        if (doc.isArray())
            arr = doc.array();
        loadFile.close();
    }

    // Verificar se já existe e atualizar, ou anexar
    bool found = false;
    for (int i = 0; i < arr.size(); ++i) {
        QJsonObject obj = arr[i].toObject();
        if (obj["id"].toString() == pack.id) {
            obj["name"] = pack.name;
            obj["description"] = pack.description;
            obj["imagePath"] = pack.imagePath;
            obj["modLoader"] = pack.modLoader;
            obj["gameVersion"] = pack.gameVersion;
            obj["modLoaderVersion"] = pack.modLoaderVersion;
            obj["modrinthProjectId"] = pack.modrinthProjectId;
            obj["modrinthVersionId"] = pack.modrinthVersionId;
            obj["isOfficial"] = pack.isOfficial;
            arr[i] = obj;
            found = true;
            break;
        }
    }

    if (!found) {
        QJsonObject obj;
        obj["id"] = pack.id;
        obj["name"] = pack.name;
        obj["description"] = pack.description;
        obj["imagePath"] = pack.imagePath;
        obj["createdAt"] = pack.createdAt.isEmpty() ? QDateTime::currentDateTime().toString(Qt::ISODate) : pack.createdAt;
        obj["modLoader"] = pack.modLoader;
        obj["gameVersion"] = pack.gameVersion;
        obj["modLoaderVersion"] = pack.modLoaderVersion;
        obj["modrinthProjectId"] = pack.modrinthProjectId;
        obj["modrinthVersionId"] = pack.modrinthVersionId;
        obj["isOfficial"] = pack.isOfficial;
        arr.append(obj);
    }

    const QString instancePath = instanceDirectoryForId(pack.id);
    const bool instanceAlreadyExisted = QFileInfo::exists(instancePath);
    if (!QDir().mkpath(instancePath))
        return false;

    if (writeModpacksArray(filePath, arr))
        return true;

    if (!instanceAlreadyExisted)
        QDir().rmdir(instancePath);
    return false;
}

bool ModpackManager::deleteModpack(const QString &id) {
    const QString filePath = getModpacksJsonPath();
    QFile loadFile(filePath);
    if (!loadFile.exists() || !loadFile.open(QIODevice::ReadOnly))
        return false;

    const QJsonDocument doc = QJsonDocument::fromJson(loadFile.readAll());
    loadFile.close();

    if (!doc.isArray()) return false;

    QJsonArray newArr;
    const QJsonArray oldArr = doc.array();
    bool found = false;
    for (const auto &val : oldArr) {
        QJsonObject obj = val.toObject();
        if (obj["id"].toString() != id) {
            newArr.append(obj);
        } else
            found = true;
    }
    if (!found)
        return false;

    if (!writeModpacksArray(filePath, newArr))
        return false;

    const QString instancePath = instanceDirectoryForId(id);
    if (QFileInfo::exists(instancePath) && !QDir(instancePath).removeRecursively()) {
        writeModpacksArray(filePath, oldArr);
        return false;
    }

    const QString imagePath = QDir(QCoreApplication::applicationDirPath())
                                  .filePath(QStringLiteral("modpacks_data/images/%1.png")
                                                .arg(instanceFolderName(id)));
    if (QFileInfo::exists(imagePath))
        QFile::remove(imagePath);
    return true;
}

QString ModpackManager::storeModpackImage(const QString &id, const QString &sourceImagePath) {
    if (sourceImagePath.isEmpty() || sourceImagePath.startsWith(":/")) {
        return sourceImagePath;
    }

    QFileInfo fi(sourceImagePath);
    if (!fi.exists()) {
        return ":/images/default_modpack.png";
    }

    QString dirPath = QCoreApplication::applicationDirPath() + "/modpacks_data/images";
    QDir().mkpath(dirPath);

    QString destPath = dirPath + "/" + id + ".png";
    if (QFile::exists(destPath)) {
        QFile::remove(destPath);
    }
    if (QFile::copy(sourceImagePath, destPath)) {
        return destPath;
    }

    return sourceImagePath;
}

