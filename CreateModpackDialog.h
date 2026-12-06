#ifndef CREATEMODPACKDIALOG_H
#define CREATEMODPACKDIALOG_H

#include <QDialog>
#include <QNetworkAccessManager>
#include <QPoint>
#include <QString>
#include "Modpack.h"

class QLineEdit;
class QTextEdit;
class QLabel;
class QPushButton;
class QComboBox;
class QDragEnterEvent;
class QDropEvent;
class QMouseEvent;

class CreateModpackDialog : public QDialog {
    Q_OBJECT

public:
    explicit CreateModpackDialog(QWidget *parent = nullptr);
    ~CreateModpackDialog() override = default;

    Modpack getCreatedModpack() const { return createdModpack; }

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private slots:
    void handleChooseImage();
    void handleResetImage();
    void handleCreate();
    void selectLoader(const QString &loader);

private:
    QLineEdit *nameEdit = nullptr;
    QTextEdit *descEdit = nullptr;
    QLabel *nameCounterLabel = nullptr;
    QLabel *descCounterLabel = nullptr;
    QComboBox *versionCombo = nullptr;
    QPushButton *imageDropBtn = nullptr;
    QLabel *dropPreviewLabel = nullptr;
    QLabel *dropHintLabel = nullptr;
    QPushButton *resetImgBtn = nullptr;
    QLabel *errorLabel = nullptr;

    QPushButton *btnFabric = nullptr;
    QPushButton *btnForge = nullptr;
    QPushButton *btnNeoForge = nullptr;
    QPushButton *btnVanilla = nullptr;

    QString selectedLoader = "Vanilla";
    QNetworkAccessManager versionNetwork;
    QString selectedImagePath;
    Modpack createdModpack;

    bool dragging = false;
    QPoint dragOffset;

    void updateLoaderButtons();
    void updatePreview();
    void applyTheme();
    QPixmap renderCraftingIcon(int size);
    QPixmap renderImagePlaceholderIcon(int size);
};

#endif // CREATEMODPACKDIALOG_H
