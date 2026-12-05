#ifndef SKIN_H
#define SKIN_H

#include <QPixmap>
#include <QString>
#include <QVector>

struct Skin {
    QString id;
    QString name;
    QString description;
    QString raca;            // Ghoul, Lich, Kemono, Fada, Elfo, Celestial, Autômato, Abissal, Draconato, Sereia
    QString skinImagePath;
    QString url;             // URL do SkinsRestorer
    bool isFavorite = false;
    bool isProfileDefault = false; // Se true, a face desta skin é exibida no header do launcher
    QString createdAt;
};

class SkinManager {
public:
    static QString getSkinsJsonPath();
    static QVector<Skin> loadSkins();
    static bool saveSkin(const Skin &skin);
    static bool deleteSkin(const QString &id);
    static bool toggleFavorite(const QString &id);
    static bool setProfileDefault(const QString &id); // Define skin como perfil, limpa as outras
    static Skin getProfileDefaultSkin();               // Retorna a skin marcada como Perfil Padrão
    static QString storeSkinImage(const QString &id, const QString &sourceImagePath);
    static QPixmap extractHeadPreview(const QString &imagePath, int size = 80);
};

#endif // SKIN_H

