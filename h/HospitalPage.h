#ifndef HOSPITALPAGE_H
#define HOSPITALPAGE_H

#include <QHash>
#include <QWidget>
#include <QString>

class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;
class QWidget;

class HospitalPage : public QWidget {
    Q_OBJECT

public:
    explicit HospitalPage(QWidget *parent = nullptr);

    void setDoctorName(const QString &doctorName);

signals:
    void backRequested();

private:
    QStackedWidget *m_pages = nullptr;
    QLineEdit *m_patientNameEdit = nullptr;
    QLineEdit *m_transferAmountEdit = nullptr;
    QLabel *m_patientErrorLabel = nullptr;
    QLabel *m_treatmentPatientLabel = nullptr;
    QLabel *m_currentTotalLabel = nullptr;
    QLabel *m_transferSummaryLabel = nullptr;
    QLabel *m_historySummaryLabel = nullptr;
    QProgressBar *m_transferProgress = nullptr;
    QVBoxLayout *m_selectedItemsLayout = nullptr;
    QVBoxLayout *m_historyLayout = nullptr;
    QPushButton *m_fundraiserButton = nullptr;

    QString m_doctorName;
    QString m_patientName;
    QHash<QString, int> m_selectedTreatments;
    int m_transferredAmount = 0;

    QWidget *createPatientPage();
    QWidget *createRecordsPage();
    QWidget *createTreatmentsPage();
    QWidget *createTransferPage();

    void beginTreatment();
    void addTreatment(const QString &name);
    void removeTreatment(const QString &name);
    void clearCurrentPatient();
    void updateTreatmentSummary();
    void updateTransferSummary();
    void registerTransfer();
    void finishTreatment();
    void refreshHistory();
    void deleteRecord(const QString &recordId);
    void deleteAllRecords();
};

#endif // HOSPITALPAGE_H
