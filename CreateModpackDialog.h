#ifndef CREATEMODPACKDIALOG_H
#define CREATEMODPACKDIALOG_H

#include <QDialog>
#include <QString>
#include <QVector>
#include "Modpack.h"

class QLineEdit;
class QTextEdit;
class QLabel;
class QPushButton;
class QComboBox;

class CreateModpackDialog : public QDialog {
    Q_OBJECT

public:
    explicit CreateModpackDialog(QWidget *parent = nullptr);
    ~CreateModpackDialog() override = default;

    Modpack getCreatedModpack() const { return createdModpack; }

private slots:
    void handleChooseImage();
    void handleResetImage();
    void handleCreate();
    void selectLoader(const QString &loader);

private:
    QLineEdit *nameEdit = nullptr;
    QTextEdit *descEdit = nullptr;
    QComboBox *versionCombo = nullptr;
    QLabel *previewLabel = nullptr;
    QLabel *imagePathLabel = nullptr;
    QLabel *errorLabel = nullptr;

    QPushButton *btnFabric = nullptr;
    QPushButton *btnForge = nullptr;
    QPushButton *btnNeoForge = nullptr;
    QPushButton *btnVanilla = nullptr;

    QString selectedLoader = "Fabric";
    QString selectedOfficialPackVariant = "Extra";
    QString selectedImagePath;
    Modpack createdModpack;

    void updateLoaderButtons();
    void updatePreview();
    void applyTheme();
};

#endif // CREATEMODPACKDIALOG_H
