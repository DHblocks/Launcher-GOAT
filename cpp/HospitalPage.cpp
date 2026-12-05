#include "HospitalPage.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QLayout>
#include <QLayoutItem>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStringList>
#include <QUuid>
#include <QVBoxLayout>

namespace {

struct TreatmentInfo {
    QString name;
    int price;
};

const QVector<TreatmentInfo> &xRayTreatments() {
    static const QVector<TreatmentInfo> treatments = {
        {QStringLiteral("Bisturi"), 10},
        {QStringLiteral("Gesso"), 10},
        {QStringLiteral("Bandagen"), 10},
        {QStringLiteral("pomada"), 10},
        {QStringLiteral("kit de primeiros soccorros"), 10},
        {QStringLiteral("kit medico"), 10},
        {QStringLiteral("mascara"), 15},
        {QStringLiteral("Talas"), 60}
    };
    return treatments;
}

const QVector<TreatmentInfo> &examTreatments() {
    static const QVector<TreatmentInfo> treatments = {
        {QStringLiteral("exames de sangue"), 16},
        {QStringLiteral("exame Fúngico"), 12},
        {QStringLiteral("gripe"), 20},
        {QStringLiteral("vicrose"), 50},
        {QStringLiteral("necrolife"), 100},
        {QStringLiteral("malaíte"), 150},
        {QStringLiteral("desathos"), 256},
        {QStringLiteral("mandrasate"), 280},
        {QStringLiteral("Hidráureys"), 320}
    };
    return treatments;
}

QVector<TreatmentInfo> allTreatments() {
    QVector<TreatmentInfo> treatments = xRayTreatments();
    treatments += examTreatments();
    return treatments;
}

int priceForTreatment(const QString &name) {
    for (const auto &treatment : allTreatments()) {
        if (treatment.name == name)
            return treatment.price;
    }
    return 0;
}

QString recordsFilePath() {
    const QString relativePath = QDir::current().absoluteFilePath(QStringLiteral("hospital_records.json"));
    if (QFile::exists(relativePath))
        return relativePath;

    const QString applicationPath = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QStringLiteral("hospital_records.json"));
    if (QFile::exists(applicationPath))
        return applicationPath;
    return relativePath;
}

QString doctorKey(const QString &doctorName) {
    return doctorName.trimmed().toCaseFolded();
}

QJsonObject readStore() {
    QFile file(recordsFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    return document.isObject() ? document.object() : QJsonObject{};
}

QJsonArray readPatientRecords(const QString &doctorName) {
    const QJsonObject doctors = readStore().value(QStringLiteral("doctors")).toObject();
    const QJsonObject doctor = doctors.value(doctorKey(doctorName)).toObject();
    return doctor.value(QStringLiteral("patients")).toArray();
}

bool writePatientRecords(const QString &doctorName, const QJsonArray &records) {
    QJsonObject store = readStore();
    QJsonObject doctors = store.value(QStringLiteral("doctors")).toObject();
    QJsonObject doctor = doctors.value(doctorKey(doctorName)).toObject();
    doctor.insert(QStringLiteral("doctorName"), doctorName.trimmed());
    doctor.insert(QStringLiteral("patients"), records);
    doctors.insert(doctorKey(doctorName), doctor);
    store.insert(QStringLiteral("doctors"), doctors);

    QSaveFile file(recordsFilePath());
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QByteArray json = QJsonDocument(store).toJson(QJsonDocument::Indented);
    if (file.write(json) != json.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

QJsonObject makeRecord(const QString &patientName,
                       const QHash<QString, int> &selectedTreatments,
                       int transferredAmount) {
    QJsonObject record;
    record.insert(QStringLiteral("id"), QUuid::createUuid().toString(QUuid::WithoutBraces));
    record.insert(QStringLiteral("patientName"), patientName);
    record.insert(QStringLiteral("createdAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    record.insert(QStringLiteral("transferredAmount"), transferredAmount);

    QJsonArray treatments;
    int total = 0;
    for (const auto &treatment : allTreatments()) {
        const int quantity = selectedTreatments.value(treatment.name);
        if (quantity <= 0)
            continue;

        QJsonObject item;
        item.insert(QStringLiteral("name"), treatment.name);
        item.insert(QStringLiteral("unitPrice"), treatment.price);
        item.insert(QStringLiteral("quantity"), quantity);
        treatments.append(item);
        total += treatment.price * quantity;
    }
    record.insert(QStringLiteral("treatments"), treatments);
    record.insert(QStringLiteral("total"), total);
    return record;
}

int treatmentTotal(const QHash<QString, int> &selectedTreatments) {
    int total = 0;
    for (const auto &treatment : allTreatments())
        total += treatment.price * selectedTreatments.value(treatment.name);
    return total;
}

QPushButton *makeButton(const QString &text, const QString &objectName, QWidget *parent) {
    auto *button = new QPushButton(text, parent);
    button->setObjectName(objectName);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

void clearLayout(QLayout *layout) {
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *widget = item->widget())
            delete widget;
        delete item;
    }
}

} // namespace

HospitalPage::HospitalPage(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("hospitalPage"));
    setStyleSheet(R"(
        QWidget#hospitalPage { background: transparent; color: #f1fbf7; }
        QLabel#hospitalTitle { color: #fbbf24; font-size: 24px; font-weight: 800; }
        QLabel#hospitalSubtitle { color: #a7f3d0; font-size: 13px; font-weight: 700; }
        QLabel#hospitalBody { color: #d5e9e1; font-size: 13px; }
        QLabel#hospitalMuted { color: #94d2bd; font-size: 11px; }
        QLabel#hospitalTotal { color: #fbbf24; font-size: 15px; font-weight: 800; }
        QLabel#hospitalError { color: #f87171; font-size: 12px; font-weight: 600; }
        QFrame#hospitalCard {
            background-color: rgba(9, 18, 20, 0.88);
            border: 1px solid rgba(0, 229, 163, 0.28);
            border-radius: 12px;
        }
        QLineEdit {
            background-color: rgba(5, 11, 13, 0.92);
            color: #ffffff;
            border: 1px solid #1a3c35;
            border-radius: 8px;
            padding: 9px 12px;
            font-size: 13px;
        }
        QLineEdit:focus { border-color: #00e5a3; }
        QPushButton#hospitalPrimary {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #059669, stop:0.55 #10b981, stop:1 #f59e0b);
            color: #ffffff;
            border: 1px solid rgba(255, 255, 255, 0.2);
            border-radius: 8px;
            padding: 8px 14px;
            font-size: 12px;
            font-weight: 700;
        }
        QPushButton#hospitalSecondary {
            background-color: rgba(14, 28, 30, 0.72);
            color: #a7f3d0;
            border: 1px solid #1e453e;
            border-radius: 8px;
            padding: 8px 12px;
            font-size: 12px;
            font-weight: 600;
        }
        QPushButton#hospitalSecondary:hover { border-color: #00e5a3; color: #ffffff; }
        QPushButton#treatmentButton {
            background-color: rgba(14, 28, 30, 0.78);
            color: #f1fbf7;
            border: 1px solid #1e453e;
            border-radius: 8px;
            padding: 8px;
            font-size: 11px;
            font-weight: 600;
            min-height: 34px;
        }
        QPushButton#treatmentButton:hover { background-color: rgba(16, 185, 129, 0.22); border-color: #10b981; }
        QProgressBar {
            background-color: rgba(5, 11, 13, 0.92);
            border: 1px solid #1a3c35;
            border-radius: 6px;
            height: 16px;
        }
        QProgressBar::chunk { background-color: #10b981; border-radius: 5px; }
        QScrollArea { background: transparent; border: none; }
    )");

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 8, 4, 4);
    layout->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("Secretaria Real da Saúde e Ciência"), this);
    title->setObjectName(QStringLiteral("hospitalTitle"));
    layout->addWidget(title);

    auto *navigation = new QHBoxLayout();
    auto *backButton = makeButton(QStringLiteral("← Voltar"), QStringLiteral("hospitalSecondary"), this);
    connect(backButton, &QPushButton::clicked, this, &HospitalPage::backRequested);
    navigation->addWidget(backButton);

    auto *recordsButton = makeButton(QStringLiteral("Registros"), QStringLiteral("hospitalSecondary"), this);
    connect(recordsButton, &QPushButton::clicked, this, [this]() {
        refreshHistory();
        m_pages->setCurrentIndex(1);
    });
    navigation->addWidget(recordsButton);
    navigation->addStretch();
    layout->addLayout(navigation);

    m_pages = new QStackedWidget(this);
    m_pages->addWidget(createPatientPage());
    m_pages->addWidget(createRecordsPage());
    m_pages->addWidget(createTreatmentsPage());
    m_pages->addWidget(createTransferPage());
    layout->addWidget(m_pages, 1);

    m_pages->setCurrentIndex(0);
}

void HospitalPage::setDoctorName(const QString &doctorName) {
    const QString normalized = doctorName.trimmed();
    if (m_doctorName != normalized) {
        clearCurrentPatient();
        m_doctorName = normalized;
    }
    m_pages->setCurrentIndex(0);
    m_patientErrorLabel->clear();
    m_patientErrorLabel->setStyleSheet(QString());
    refreshHistory();
}

QWidget *HospitalPage::createPatientPage() {
    auto *page = new QWidget(m_pages);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 8, 0, 0);
    layout->setSpacing(12);

    auto *subtitle = new QLabel(QStringLiteral("Novo atendimento"), page);
    subtitle->setObjectName(QStringLiteral("hospitalSubtitle"));
    layout->addWidget(subtitle);

    auto *instructions = new QLabel(QStringLiteral("Digite o nome do paciente e pressione Enter ou OK para registrar os tratamentos."), page);
    instructions->setObjectName(QStringLiteral("hospitalBody"));
    instructions->setWordWrap(true);
    layout->addWidget(instructions);

    m_patientNameEdit = new QLineEdit(page);
    m_patientNameEdit->setPlaceholderText(QStringLiteral("Digite o nome do paciente"));
    m_patientNameEdit->setMaxLength(80);
    connect(m_patientNameEdit, &QLineEdit::returnPressed, this, &HospitalPage::beginTreatment);
    layout->addWidget(m_patientNameEdit);

    auto *actions = new QHBoxLayout();
    auto *okButton = makeButton(QStringLiteral("OK"), QStringLiteral("hospitalPrimary"), page);
    connect(okButton, &QPushButton::clicked, this, &HospitalPage::beginTreatment);
    actions->addWidget(okButton);
    actions->addStretch();
    layout->addLayout(actions);

    m_patientErrorLabel = new QLabel(page);
    m_patientErrorLabel->setObjectName(QStringLiteral("hospitalError"));
    layout->addWidget(m_patientErrorLabel);
    layout->addStretch();
    return page;
}

QWidget *HospitalPage::createRecordsPage() {
    auto *page = new QWidget(m_pages);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 8, 0, 0);
    layout->setSpacing(10);

    auto *heading = new QLabel(QStringLiteral("Registros de pacientes"), page);
    heading->setObjectName(QStringLiteral("hospitalSubtitle"));
    layout->addWidget(heading);

    m_historySummaryLabel = new QLabel(page);
    m_historySummaryLabel->setObjectName(QStringLiteral("hospitalTotal"));
    m_historySummaryLabel->setWordWrap(true);
    layout->addWidget(m_historySummaryLabel);

    auto *actions = new QHBoxLayout();
    auto *newPatientButton = makeButton(QStringLiteral("Novo atendimento"), QStringLiteral("hospitalPrimary"), page);
    connect(newPatientButton, &QPushButton::clicked, this, [this]() {
        m_pages->setCurrentIndex(0);
        m_patientNameEdit->setFocus();
    });
    actions->addWidget(newPatientButton);
    actions->addStretch();

    auto *deleteAllButton = makeButton(QStringLiteral("Apagar todos os registros"), QStringLiteral("hospitalSecondary"), page);
    connect(deleteAllButton, &QPushButton::clicked, this, &HospitalPage::deleteAllRecords);
    actions->addWidget(deleteAllButton);
    layout->addLayout(actions);

    auto *scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *container = new QWidget(scroll);
    m_historyLayout = new QVBoxLayout(container);
    m_historyLayout->setContentsMargins(2, 4, 10, 8);
    m_historyLayout->setSpacing(8);
    scroll->setWidget(container);
    layout->addWidget(scroll, 1);
    return page;
}

QWidget *HospitalPage::createTreatmentsPage() {
    auto *page = new QWidget(m_pages);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 8, 0, 0);
    layout->setSpacing(8);

    auto *patientBar = new QHBoxLayout();
    m_treatmentPatientLabel = new QLabel(QStringLiteral("Paciente: aguardando"), page);
    m_treatmentPatientLabel->setObjectName(QStringLiteral("hospitalBody"));
    patientBar->addWidget(m_treatmentPatientLabel);
    patientBar->addStretch();

    auto *backButton = makeButton(QStringLiteral("Voltar ao paciente"), QStringLiteral("hospitalSecondary"), page);
    connect(backButton, &QPushButton::clicked, this, [this]() {
        m_treatmentPatientLabel->setText(QStringLiteral("Paciente: %1").arg(m_patientName));
        m_patientNameEdit->setText(m_patientName);
        m_pages->setCurrentIndex(0);
    });
    patientBar->addWidget(backButton);

    auto *clearButton = makeButton(QStringLiteral("Limpar atendimento"), QStringLiteral("hospitalSecondary"), page);
    connect(clearButton, &QPushButton::clicked, this, [this]() {
        clearCurrentPatient();
        m_treatmentPatientLabel->setText(QStringLiteral("Paciente: aguardando"));
        m_pages->setCurrentIndex(0);
        m_patientNameEdit->setFocus();
    });
    patientBar->addWidget(clearButton);
    layout->addLayout(patientBar);

    auto *scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget(scroll);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(2, 4, 10, 8);
    contentLayout->setSpacing(8);

    auto addTreatmentSection = [this, content, contentLayout](const QString &title, const QVector<TreatmentInfo> &items) {
        auto *sectionTitle = new QLabel(title, content);
        sectionTitle->setObjectName(QStringLiteral("hospitalSubtitle"));
        contentLayout->addWidget(sectionTitle);

        auto *grid = new QGridLayout();
        grid->setSpacing(8);
        const int columns = 4;
        for (int i = 0; i < items.size(); ++i) {
            const TreatmentInfo item = items[i];
            auto *button = makeButton(QStringLiteral("%1 %2L").arg(item.name).arg(item.price),
                                      QStringLiteral("treatmentButton"), content);
            connect(button, &QPushButton::clicked, this, [this, name = item.name]() {
                addTreatment(name);
            });
            grid->addWidget(button, i / columns, i % columns);
        }
        contentLayout->addLayout(grid);
    };

    addTreatmentSection(QStringLiteral("Raio X"), xRayTreatments());
    addTreatmentSection(QStringLiteral("Exames"), examTreatments());

    auto *selectedTitle = new QLabel(QStringLiteral("Recursos e tratamentos deste paciente"), content);
    selectedTitle->setObjectName(QStringLiteral("hospitalSubtitle"));
    contentLayout->addWidget(selectedTitle);

    m_selectedItemsLayout = new QVBoxLayout();
    m_selectedItemsLayout->setSpacing(5);
    contentLayout->addLayout(m_selectedItemsLayout);

    m_currentTotalLabel = new QLabel(content);
    m_currentTotalLabel->setObjectName(QStringLiteral("hospitalTotal"));
    contentLayout->addWidget(m_currentTotalLabel);

    m_fundraiserButton = makeButton(QStringLiteral("Vaquinha: 0L/0L — abrir transferências"),
                                    QStringLiteral("hospitalPrimary"), content);
    connect(m_fundraiserButton, &QPushButton::clicked, this, [this]() {
        updateTransferSummary();
        m_pages->setCurrentIndex(3);
    });
    contentLayout->addWidget(m_fundraiserButton);

    scroll->setWidget(content);
    layout->addWidget(scroll, 1);
    return page;
}

QWidget *HospitalPage::createTransferPage() {
    auto *page = new QWidget(m_pages);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 8, 0, 0);
    layout->setSpacing(12);

    auto *heading = new QLabel(QStringLiteral("Área de transferências"), page);
    heading->setObjectName(QStringLiteral("hospitalSubtitle"));
    layout->addWidget(heading);

    m_transferSummaryLabel = new QLabel(page);
    m_transferSummaryLabel->setObjectName(QStringLiteral("hospitalTotal"));
    m_transferSummaryLabel->setWordWrap(true);
    layout->addWidget(m_transferSummaryLabel);

    m_transferProgress = new QProgressBar(page);
    m_transferProgress->setTextVisible(false);
    layout->addWidget(m_transferProgress);

    m_transferAmountEdit = new QLineEdit(page);
    m_transferAmountEdit->setPlaceholderText(QStringLiteral("Valor recebido na transferência (L)"));
    m_transferAmountEdit->setValidator(new QIntValidator(1, 1000000000, m_transferAmountEdit));
    layout->addWidget(m_transferAmountEdit);

    auto *actions = new QHBoxLayout();
    auto *registerButton = makeButton(QStringLiteral("Registrar transferência"), QStringLiteral("hospitalPrimary"), page);
    connect(registerButton, &QPushButton::clicked, this, &HospitalPage::registerTransfer);
    actions->addWidget(registerButton);

    auto *backButton = makeButton(QStringLiteral("Voltar aos tratamentos"), QStringLiteral("hospitalSecondary"), page);
    connect(backButton, &QPushButton::clicked, this, [this]() {
        m_pages->setCurrentIndex(2);
    });
    actions->addWidget(backButton);
    actions->addStretch();
    layout->addLayout(actions);

    auto *finishButton = makeButton(QStringLiteral("Concluir e salvar atendimento"), QStringLiteral("hospitalPrimary"), page);
    connect(finishButton, &QPushButton::clicked, this, &HospitalPage::finishTreatment);
    layout->addWidget(finishButton, 0, Qt::AlignLeft);

    auto *hint = new QLabel(QStringLiteral("Ao concluir, o nome, os recursos, os valores e as transferências ficam salvos no histórico deste médico."), page);
    hint->setObjectName(QStringLiteral("hospitalMuted"));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    layout->addStretch();
    return page;
}

void HospitalPage::beginTreatment() {
    const QString patientName = m_patientNameEdit->text().trimmed();
    m_patientErrorLabel->clear();
    m_patientErrorLabel->setStyleSheet(QString());
    if (patientName.isEmpty()) {
        m_patientErrorLabel->setText(QStringLiteral("Digite o nome do paciente para continuar."));
        m_patientNameEdit->setFocus();
        return;
    }

    if (!m_patientName.isEmpty() && m_patientName != patientName
        && (!m_selectedTreatments.isEmpty() || m_transferredAmount > 0)) {
        m_patientErrorLabel->setText(QStringLiteral("Conclua ou limpe o atendimento atual antes de iniciar outro."));
        return;
    }

    if (m_patientName != patientName) {
        m_patientName = patientName;
        m_selectedTreatments.clear();
        m_transferredAmount = 0;
    }
    m_treatmentPatientLabel->setText(QStringLiteral("Paciente: %1").arg(m_patientName));
    m_pages->setCurrentIndex(2);
    updateTreatmentSummary();
}

void HospitalPage::addTreatment(const QString &name) {
    if (m_patientName.isEmpty())
        return;
    m_selectedTreatments[name] = m_selectedTreatments.value(name) + 1;
    updateTreatmentSummary();
}

void HospitalPage::removeTreatment(const QString &name) {
    const int quantity = m_selectedTreatments.value(name);
    if (quantity <= 1)
        m_selectedTreatments.remove(name);
    else
        m_selectedTreatments[name] = quantity - 1;
    updateTreatmentSummary();
}

void HospitalPage::clearCurrentPatient() {
    m_patientName.clear();
    m_selectedTreatments.clear();
    m_transferredAmount = 0;
    if (m_patientNameEdit)
        m_patientNameEdit->clear();
    if (m_patientErrorLabel)
        m_patientErrorLabel->clear();
    if (m_patientErrorLabel)
        m_patientErrorLabel->setStyleSheet(QString());
    if (m_treatmentPatientLabel)
        m_treatmentPatientLabel->setText(QStringLiteral("Paciente: aguardando"));
    if (m_transferAmountEdit)
        m_transferAmountEdit->clear();
    if (m_selectedItemsLayout)
        clearLayout(m_selectedItemsLayout);
    if (m_currentTotalLabel)
        m_currentTotalLabel->setText(QStringLiteral("Total do atendimento: 0L"));
    if (m_fundraiserButton)
        m_fundraiserButton->setText(QStringLiteral("Vaquinha: 0L/0L — abrir transferências"));
    if (m_transferSummaryLabel)
        m_transferSummaryLabel->clear();
}

void HospitalPage::updateTreatmentSummary() {
    if (!m_selectedItemsLayout)
        return;
    clearLayout(m_selectedItemsLayout);

    for (const auto &treatment : allTreatments()) {
        const int quantity = m_selectedTreatments.value(treatment.name);
        if (quantity <= 0)
            continue;

        auto *row = new QHBoxLayout();
        auto *itemLabel = new QLabel(QStringLiteral("%1 × %2 = %3L")
                                         .arg(treatment.name)
                                         .arg(quantity)
                                         .arg(quantity * treatment.price),
                                     this);
        itemLabel->setObjectName(QStringLiteral("hospitalBody"));
        row->addWidget(itemLabel);
        row->addStretch();

        auto *removeButton = makeButton(QStringLiteral("− 1"), QStringLiteral("hospitalSecondary"), this);
        removeButton->setFixedWidth(58);
        connect(removeButton, &QPushButton::clicked, this, [this, name = treatment.name]() {
            removeTreatment(name);
        });
        row->addWidget(removeButton);
        m_selectedItemsLayout->addLayout(row);
    }

    const int total = treatmentTotal(m_selectedTreatments);
    m_currentTotalLabel->setText(QStringLiteral("Total do atendimento: %1L").arg(total));
    m_fundraiserButton->setText(QStringLiteral("%1 precisa de uma vaquinha: %2L/%3L — transferências")
                                    .arg(m_patientName)
                                    .arg(m_transferredAmount)
                                    .arg(total));
    updateTransferSummary();
}

void HospitalPage::updateTransferSummary() {
    if (!m_transferSummaryLabel || !m_transferProgress)
        return;

    const int target = treatmentTotal(m_selectedTreatments);
    m_transferSummaryLabel->setText(QStringLiteral("%1 precisa de uma vaquinha: %2L/%3L")
                                        .arg(m_patientName.isEmpty() ? QStringLiteral("Paciente") : m_patientName)
                                        .arg(m_transferredAmount)
                                        .arg(target));
    m_transferProgress->setMaximum(qMax(target, 1));
    m_transferProgress->setValue(qMin(m_transferredAmount, qMax(target, 1)));
}

void HospitalPage::registerTransfer() {
    bool ok = false;
    const int amount = m_transferAmountEdit->text().toInt(&ok);
    if (!ok || amount <= 0) {
        m_transferAmountEdit->setFocus();
        return;
    }

    m_transferredAmount += amount;
    m_transferAmountEdit->clear();
    updateTreatmentSummary();
}

void HospitalPage::finishTreatment() {
    if (m_patientName.isEmpty()) {
        m_pages->setCurrentIndex(0);
        m_patientErrorLabel->setText(QStringLiteral("Digite o nome do paciente para continuar."));
        return;
    }
    if (m_doctorName.trimmed().isEmpty()) {
        m_transferSummaryLabel->setText(QStringLiteral("Entre com o nome do médico antes de salvar."));
        return;
    }

    QJsonArray records = readPatientRecords(m_doctorName);
    records.append(makeRecord(m_patientName, m_selectedTreatments, m_transferredAmount));
    if (!writePatientRecords(m_doctorName, records)) {
        m_transferSummaryLabel->setText(QStringLiteral("Não foi possível salvar o atendimento no JSON."));
        return;
    }

    clearCurrentPatient();
    refreshHistory();
    m_patientErrorLabel->setText(QStringLiteral("Atendimento salvo com sucesso."));
    m_patientErrorLabel->setStyleSheet(QStringLiteral("color: #34d399;"));
    m_pages->setCurrentIndex(0);
}

void HospitalPage::refreshHistory() {
    if (!m_historyLayout)
        return;
    clearLayout(m_historyLayout);

    const QJsonArray records = readPatientRecords(m_doctorName);
    int totalForAllPatients = 0;
    for (const auto &value : records)
        totalForAllPatients += value.toObject().value(QStringLiteral("total")).toInt();

    m_historySummaryLabel->setText(QStringLiteral("Pacientes atendidos: %1  •  Total de recursos: %2L")
                                       .arg(records.size())
                                       .arg(totalForAllPatients));

    if (records.isEmpty()) {
        auto *empty = new QLabel(QStringLiteral("Ainda não há pacientes registrados para este médico."), this);
        empty->setObjectName(QStringLiteral("hospitalMuted"));
        m_historyLayout->addWidget(empty);
        return;
    }

    for (const auto &value : records) {
        const QJsonObject record = value.toObject();
        const QString id = record.value(QStringLiteral("id")).toString();
        auto *card = new QFrame(this);
        card->setObjectName(QStringLiteral("hospitalCard"));
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(12, 10, 12, 10);
        cardLayout->setSpacing(5);

        auto *topRow = new QHBoxLayout();
        auto *patient = new QLabel(record.value(QStringLiteral("patientName")).toString().toHtmlEscaped(), card);
        patient->setObjectName(QStringLiteral("hospitalSubtitle"));
        topRow->addWidget(patient);
        topRow->addStretch();

        const QDateTime date = QDateTime::fromString(record.value(QStringLiteral("createdAt")).toString(), Qt::ISODate);
        auto *dateLabel = new QLabel(date.isValid() ? date.toLocalTime().toString(QStringLiteral("dd/MM/yyyy HH:mm")) : QString(), card);
        dateLabel->setObjectName(QStringLiteral("hospitalMuted"));
        topRow->addWidget(dateLabel);

        auto *deleteButton = makeButton(QStringLiteral("Apagar registro"), QStringLiteral("hospitalSecondary"), card);
        connect(deleteButton, &QPushButton::clicked, this, [this, id]() {
            deleteRecord(id);
        });
        topRow->addWidget(deleteButton);
        cardLayout->addLayout(topRow);

        QStringList itemDescriptions;
        const QJsonArray treatments = record.value(QStringLiteral("treatments")).toArray();
        for (const auto &treatmentValue : treatments) {
            const QJsonObject item = treatmentValue.toObject();
            itemDescriptions.append(QStringLiteral("%1 × %2")
                                        .arg(item.value(QStringLiteral("name")).toString())
                                        .arg(item.value(QStringLiteral("quantity")).toInt()));
        }
        auto *itemsLabel = new QLabel(itemDescriptions.isEmpty()
                                          ? QStringLiteral("Nenhum recurso registrado")
                                          : itemDescriptions.join(QStringLiteral(", ")),
                                      card);
        itemsLabel->setObjectName(QStringLiteral("hospitalBody"));
        itemsLabel->setWordWrap(true);
        cardLayout->addWidget(itemsLabel);

        auto *totals = new QLabel(QStringLiteral("Tratamentos: %1L  •  Transferido: %2L")
                                      .arg(record.value(QStringLiteral("total")).toInt())
                                      .arg(record.value(QStringLiteral("transferredAmount")).toInt()),
                                  card);
        totals->setObjectName(QStringLiteral("hospitalMuted"));
        cardLayout->addWidget(totals);
        m_historyLayout->addWidget(card);
    }
    m_historyLayout->addStretch();
}

void HospitalPage::deleteRecord(const QString &recordId) {
    const auto answer = QMessageBox::question(this,
                                              QStringLiteral("Apagar registro"),
                                              QStringLiteral("Deseja apagar este paciente do histórico?"),
                                              QMessageBox::Yes | QMessageBox::No,
                                              QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    QJsonArray filtered;
    for (const auto &value : readPatientRecords(m_doctorName)) {
        if (value.toObject().value(QStringLiteral("id")).toString() != recordId)
            filtered.append(value);
    }
    writePatientRecords(m_doctorName, filtered);
    refreshHistory();
}

void HospitalPage::deleteAllRecords() {
    const auto answer = QMessageBox::question(this,
                                              QStringLiteral("Apagar todos os registros"),
                                              QStringLiteral("Deseja apagar todos os pacientes e totais deste médico?"),
                                              QMessageBox::Yes | QMessageBox::No,
                                              QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    writePatientRecords(m_doctorName, QJsonArray{});
    refreshHistory();
}
