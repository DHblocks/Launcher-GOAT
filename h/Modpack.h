#ifndef MODPACK_H
#define MODPACK_H

#include <QString>
#include <QVector>

struct Modpack {
    QString id;
    QString name;
    QString description;
    QString imagePath;
    QString createdAt;
    QString modLoader = "Fabric";      // "Fabric", "Forge", "NeoForge", "Vanilla"
    QString gameVersion = "1.21.4";    // Versão do Minecraft
    QString modLoaderVersion;
    QString modrinthProjectId;
    QString modrinthVersionId;
    bool isOfficial = false;
};

class ModpackManager {
public:
    static QString getModpacksJsonPath();
    static QString appDataDirectory();
    static QString instancesDirectory();
    static QString instanceFolderName(const QString &name);
    static QString instanceDirectoryForId(const QString &id);
    static QVector<Modpack> loadModpacks();
    static bool saveModpack(const Modpack &pack);
    static bool deleteModpack(const QString &id);
    static QString storeModpackImage(const QString &id, const QString &sourceImagePath);
};

#endif // MODPACK_H

