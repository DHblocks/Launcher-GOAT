#ifndef SKINCARD_H
#define SKINCARD_H

#include <QWidget>
#include "Skin.h"

class QLabel;
class QPushButton;

class SkinCard : public QWidget {
    Q_OBJECT

public:
    explicit SkinCard(const Skin &skin, QWidget *parent = nullptr);
    ~SkinCard() override = default;

    Skin getSkin() const { return m_skin; }

signals:
    void copiedToClipboard(const QString &skinName);
    void favoriteToggled(const QString &skinId);
    void deleteRequested(const QString &skinId);
    void profileDefaultRequested(const QString &skinId); // Emitido quando o usuário quer usar esta skin como perfil

protected:
    void mousePressEvent(QMouseEvent *event) override;

private slots:
    void handleCopy();
    void handleFavorite();
    void handleProfile();

private:
    Skin m_skin;
    QPushButton *favBtn = nullptr;
    QPushButton *copyBtn = nullptr;
    QPushButton *profileBtn = nullptr;

    void setupUi();
    void applyTheme();
    void updateProfileBtn(); // Atualiza texto/estilo do botão de perfil
};

#endif // SKINCARD_H
