#include "Skin.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>

QString SkinManager::getSkinsJsonPath() {
    if (QFile::exists("skins.json"))
        return "skins.json";
    QString appPath = QCoreApplication::applicationDirPath() + "/skins.json";
    if (QFile::exists(appPath))
        return appPath;
    return "skins.json";
}

QVector<Skin> SkinManager::loadSkins() {
    QVector<Skin> list;
    const QString filePath = getSkinsJsonPath();

    QFile file(filePath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        // Exemplo inicial de skins temáticas
        Skin s1;
        s1.id = "skin_sample_1";
        s1.name = "Guardião da Árvore";
        s1.description = "Traje cerimonial para guardiões.";
        s1.raca = "Celestial";
        s1.url = "https://skinsrestorer.net/skin/sample-guardiao";
        s1.skinImagePath = ":/images/logo.png";
        s1.isFavorite = true;
        s1.createdAt = QDateTime::currentDateTime().toString(Qt::ISODate);

        Skin s2;
        s2.id = "skin_sample_2";
        s2.name = "Explorador das Brumas";
        s2.description = "Vestimentas de couro leve para missões nas florestas profundas.";
        s2.raca = "Elfo";
        s2.url = "https://skinsrestorer.net/skin/sample-explorador";
        s2.skinImagePath = ":/images/logo.png";
        s2.isFavorite = false;
        s2.createdAt = QDateTime::currentDateTime().toString(Qt::ISODate);

        list.append(s1);
        list.append(s2);
        saveSkin(s1);
        saveSkin(s2);
        return list;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();

    if (doc.isArray()) {
        const QJsonArray arr = doc.array();
        for (const auto &val : arr) {
            if (val.isObject()) {
                QJsonObject obj = val.toObject();
                Skin s;
                s.id = obj["id"].toString();
                s.name = obj["name"].toString();
                s.description = obj["description"].toString();
                s.raca = obj["raca"].toString();
                s.skinImagePath = obj["skinImagePath"].toString();
                s.url = obj["url"].toString();
                s.isFavorite = obj["isFavorite"].toBool(false);
                s.isProfileDefault = obj["isProfileDefault"].toBool(false);
                s.createdAt = obj["createdAt"].toString();
                list.append(s);
            }
        }
    }

    return list;
}

bool SkinManager::saveSkin(const Skin &skin) {
    const QString filePath = getSkinsJsonPath();
    QJsonArray arr;

    QFile loadFile(filePath);
    if (loadFile.exists() && loadFile.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(loadFile.readAll());
        if (doc.isArray())
            arr = doc.array();
        loadFile.close();
    }

    bool found = false;
    for (int i = 0; i < arr.size(); ++i) {
        QJsonObject obj = arr[i].toObject();
        if (obj["id"].toString() == skin.id) {
            obj["name"] = skin.name;
            obj["description"] = skin.description;
            obj["raca"] = skin.raca;
            obj["skinImagePath"] = skin.skinImagePath;
            obj["url"] = skin.url;
            obj["isFavorite"] = skin.isFavorite;
            obj["isProfileDefault"] = skin.isProfileDefault;
            arr[i] = obj;
            found = true;
            break;
        }
    }

    if (!found) {
        QJsonObject obj;
        obj["id"] = skin.id;
        obj["name"] = skin.name;
        obj["description"] = skin.description;
        obj["raca"] = skin.raca;
        obj["skinImagePath"] = skin.skinImagePath;
        obj["url"] = skin.url;
        obj["isFavorite"] = skin.isFavorite;
        obj["isProfileDefault"] = skin.isProfileDefault;
        obj["createdAt"] = skin.createdAt.isEmpty() ? QDateTime::currentDateTime().toString(Qt::ISODate) : skin.createdAt;
        arr.append(obj);
    }

    QFile saveFile(filePath);
    if (saveFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        saveFile.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
        saveFile.close();
        return true;
    }
    return false;
}

bool SkinManager::deleteSkin(const QString &id) {
    const QString filePath = getSkinsJsonPath();
    QFile loadFile(filePath);
    if (!loadFile.exists() || !loadFile.open(QIODevice::ReadOnly))
        return false;

    const QJsonDocument doc = QJsonDocument::fromJson(loadFile.readAll());
    loadFile.close();

    if (!doc.isArray()) return false;

    QJsonArray newArr;
    const QJsonArray oldArr = doc.array();
    for (const auto &val : oldArr) {
        QJsonObject obj = val.toObject();
        if (obj["id"].toString() != id) {
            newArr.append(obj);
        }
    }

    QFile saveFile(filePath);
    if (saveFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        saveFile.write(QJsonDocument(newArr).toJson(QJsonDocument::Indented));
        saveFile.close();
        return true;
    }
    return false;
}

bool SkinManager::toggleFavorite(const QString &id) {
    QVector<Skin> skins = loadSkins();
    for (auto &s : skins) {
        if (s.id == id) {
            s.isFavorite = !s.isFavorite;
            return saveSkin(s);
        }
    }
    return false;
}

bool SkinManager::setProfileDefault(const QString &id) {
    // Carrega todas as skins, zera o flag de perfil em todas, define só na pedida
    QVector<Skin> skins = loadSkins();
    for (auto &s : skins) {
        const bool shouldBeDefault = (s.id == id);
        if (s.isProfileDefault != shouldBeDefault) {
            s.isProfileDefault = shouldBeDefault;
            saveSkin(s);
        }
    }
    return true;
}

Skin SkinManager::getProfileDefaultSkin() {
    const QVector<Skin> skins = loadSkins();
    for (const auto &s : skins) {
        if (s.isProfileDefault) {
            return s;
        }
    }
    return Skin{}; // id vazio = nenhuma skin de perfil definida
}

QString SkinManager::storeSkinImage(const QString &id, const QString &sourceImagePath) {
    if (sourceImagePath.isEmpty() || sourceImagePath.startsWith(":/")) {
        return sourceImagePath;
    }

    QFileInfo fi(sourceImagePath);
    if (!fi.exists()) {
        return ":/images/logo.png";
    }

    QString dirPath = QCoreApplication::applicationDirPath() + "/modpacks_data/skins";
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

QPixmap SkinManager::extractHeadPreview(const QString &imagePath, int size) {
    QImage img;
    if (!imagePath.isEmpty()) {
        img.load(imagePath);
    }
    if (img.isNull()) {
        img.load(":/images/logo.png");
    }

    // Se for skin oficial do Minecraft (64x64 ou 64x32)
    if ((img.width() == 64 && img.height() == 64) || (img.width() == 64 && img.height() == 32)) {
        // Face da cabeça: x=8, y=8, w=8, h=8
        QImage head = img.copy(8, 8, 8, 8);
        // Camada de chapéu/cabelo (hat): x=40, y=8, w=8, h=8
        QImage hat = img.copy(40, 8, 8, 8);

        QImage combined(8, 8, QImage::Format_ARGB32_Premultiplied);
        combined.fill(Qt::transparent);

        QPainter p(&combined);
        p.drawImage(0, 0, head);
        p.drawImage(0, 0, hat);
        p.end();

        // Escalar mantendo nitidez dos pixels
        return QPixmap::fromImage(combined.scaled(size, size, Qt::KeepAspectRatio, Qt::FastTransformation));
    }

    // Se for outra imagem ou o logo, escala suavemente
    return QPixmap::fromImage(img.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
}

