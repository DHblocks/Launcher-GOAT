#ifndef MODPACKCARD_H
#define MODPACKCARD_H

#include <QWidget>
#include "Modpack.h"

class QLabel;
class QProgressBar;
class QPushButton;
class QGraphicsDropShadowEffect;

class ModpackCard : public QWidget {
    Q_OBJECT

public:
    enum class LaunchPhase {
        Idle,
        Preparing,
        Running
    };

    explicit ModpackCard(const Modpack &pack, QWidget *parent = nullptr);
    ~ModpackCard() override = default;

    Modpack getModpack() const { return m_pack; }
    void setLaunchPhase(LaunchPhase phase, bool launcherBusy, const QString &message = QString(), int percent = 0);

signals:
    void playRequested(const Modpack &pack);
    void deleteRequested(const QString &packId);
    void detailsRequested(const Modpack &pack);

protected:
    void mousePressEvent(QMouseEvent *event) override;

private:
    Modpack m_pack;
    QWidget *m_inner = nullptr;
    QWidget *m_metaContainer = nullptr;
    QWidget *m_progressContainer = nullptr;
    QLabel *m_progressStatusLabel = nullptr;
    QLabel *m_progressPercentLabel = nullptr;
    QProgressBar *m_progressBar = nullptr;
    QPushButton *m_playButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
    QGraphicsDropShadowEffect *m_shadow = nullptr;

    void setupUi();
    void applyTheme();
    QPixmap createRoundedBanner(const QPixmap &src, int w, int h, int radius);
};

#endif // MODPACKCARD_H
