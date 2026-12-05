#ifndef CREATESKINDIALOG_H
#define CREATESKINDIALOG_H

#include <QDialog>
#include <QString>
#include "Skin.h"

class QLineEdit;
class QTextEdit;
class QComboBox;
class QLabel;
class QPushButton;
class QCheckBox;
class SkinViewer3D;

class CreateSkinDialog : public QDialog {
    Q_OBJECT

public:
    explicit CreateSkinDialog(QWidget *parent = nullptr);
    ~CreateSkinDialog() override = default;

    Skin getCreatedSkin() const { return createdSkin; }

private slots:
    void handleChooseImage();
    void handleResetImage();
    void handleOpenSkinsRestorer();
    void handleSave();

private:
    QLineEdit *nameEdit = nullptr;
    QTextEdit *descEdit = nullptr;
    QComboBox *racaCombo = nullptr;
    QLineEdit *urlEdit = nullptr;
    QCheckBox *favoriteCheck = nullptr;
    QLabel *imagePathLabel = nullptr;
    QLabel *previewLabel = nullptr;
    QLabel *errorLabel = nullptr;
    SkinViewer3D *skinViewer3D = nullptr; // Visualizador 3D interativo

    QString selectedImagePath;
    Skin createdSkin;

    void updatePreview();
    void applyTheme();
};

#endif // CREATESKINDIALOG_H
