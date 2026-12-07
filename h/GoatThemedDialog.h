#ifndef GOATTHEMEDDIALOG_H
#define GOATTHEMEDDIALOG_H

#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

namespace GoatUi {

inline void addThemedDialogHeader(QDialog *dialog, QVBoxLayout *layout, const QString &title) {
    if (!dialog || !layout) return;
    dialog->setWindowTitle(title);
    dialog->setWindowFlags(dialog->windowFlags() | Qt::Dialog | Qt::FramelessWindowHint);
    dialog->setStyleSheet(QStringLiteral(
        "QDialog#goatThemedDialog{background:#111629;color:#f2f3f8;border:1px solid #7257d5;border-radius:13px;}"
        "QLabel{color:#e8eaf3;background:transparent;}"
        "QComboBox{color:#f2f3f8;background:#20243a;border:1px solid #515875;border-radius:9px;padding:9px;}"
        "QComboBox QAbstractItemView{color:#f2f3f8;background:#1b2033;border:1px solid #59459e;selection-background-color:#6149b5;outline:0;}"
        "QScrollBar:vertical{background:#141a2b;width:9px;margin:2px;border:0;}"
        "QScrollBar::handle:vertical{background:#55458d;min-height:24px;border-radius:4px;}"
        "QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;background:transparent;}"
        "QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:transparent;}"));
    dialog->setObjectName(QStringLiteral("goatThemedDialog"));

    auto *header = new QWidget(dialog);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 4);
    headerLayout->setSpacing(8);
    auto *titleLabel = new QLabel(title, header);
    titleLabel->setStyleSheet(QStringLiteral("color:#f5f2ff;font-size:13px;font-weight:750;"));
    headerLayout->addWidget(titleLabel, 1);
    auto *closeButton = new QPushButton(QStringLiteral("×"), header);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setFixedSize(28, 28);
    closeButton->setToolTip(QStringLiteral("Fechar"));
    closeButton->setStyleSheet(QStringLiteral(
        "QPushButton{color:#c8c1df;background:rgba(56,48,86,0.48);border:1px solid rgba(150,130,220,0.3);border-radius:8px;font-size:19px;font-weight:500;padding:0;}"
        "QPushButton:hover{color:#fff;background:#6048b4;border-color:#a894fa;}"));
    QObject::connect(closeButton, &QPushButton::clicked, dialog, &QDialog::reject);
    headerLayout->addWidget(closeButton);
    layout->insertWidget(0, header);
}

inline QPushButton *makeDialogAction(const QString &text, bool primary, QWidget *parent) {
    auto *button = new QPushButton(text, parent);
    button->setCursor(Qt::PointingHandCursor);
    button->setMinimumHeight(35);
    button->setStyleSheet(primary
        ? QStringLiteral("QPushButton{color:#fff;background:#674dbd;border:1px solid #a28cf2;border-radius:9px;padding:7px 15px;font-weight:750;} QPushButton:hover{background:#7b5bd7;border-color:#c7baff;} QPushButton:disabled{color:#777b8d;background:#292d3d;border-color:#41475a;}")
        : QStringLiteral("QPushButton{color:#cfd4e4;background:#20263a;border:1px solid #4b536d;border-radius:9px;padding:7px 15px;font-weight:650;} QPushButton:hover{color:#fff;border-color:#8a73df;background:#2a2e46;}"));
    return button;
}

inline void showThemedMessage(QWidget *parent, const QString &title, const QString &message,
                              const QString &buttonText = QStringLiteral("Entendi")) {
    QDialog dialog(parent);
    dialog.setModal(true);
    dialog.setMinimumWidth(360);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(18, 13, 18, 16);
    layout->setSpacing(12);
    addThemedDialogHeader(&dialog, layout, title);
    auto *body = new QLabel(message, &dialog);
    body->setObjectName(QStringLiteral("goatDialogMessage"));
    body->setTextFormat(Qt::PlainText);
    body->setWordWrap(true);
    body->setStyleSheet(QStringLiteral("color:#cbd2e2;font-size:12px;padding:3px 1px 5px;"));
    layout->addWidget(body);
    auto *actions = new QHBoxLayout();
    actions->addStretch();
    auto *ok = makeDialogAction(buttonText, true, &dialog);
    QObject::connect(ok, &QPushButton::clicked, &dialog, &QDialog::accept);
    actions->addWidget(ok);
    layout->addLayout(actions);
    dialog.exec();
}

inline bool showThemedConfirm(QWidget *parent, const QString &title, const QString &message,
                              const QString &yesText, const QString &noText) {
    QDialog dialog(parent);
    dialog.setModal(true);
    dialog.setMinimumWidth(360);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(18, 13, 18, 16);
    layout->setSpacing(12);
    addThemedDialogHeader(&dialog, layout, title);
    auto *body = new QLabel(message, &dialog);
    body->setTextFormat(Qt::PlainText);
    body->setWordWrap(true);
    body->setStyleSheet(QStringLiteral("color:#cbd2e2;font-size:12px;padding:3px 1px 5px;"));
    layout->addWidget(body);
    auto *actions = new QHBoxLayout();
    actions->addStretch();
    auto *no = makeDialogAction(noText, false, &dialog);
    auto *yes = makeDialogAction(yesText, true, &dialog);
    QObject::connect(no, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(yes, &QPushButton::clicked, &dialog, &QDialog::accept);
    actions->addWidget(no);
    actions->addWidget(yes);
    layout->addLayout(actions);
    return dialog.exec() == QDialog::Accepted;
}

class ThemedProgressDialog final : public QDialog {
public:
    explicit ThemedProgressDialog(const QString &title, const QString &message, QWidget *parent = nullptr)
        : QDialog(parent) {
        setModal(true);
        setWindowModality(Qt::ApplicationModal);
        setMinimumWidth(410);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(18, 13, 18, 17);
        layout->setSpacing(13);
        addThemedDialogHeader(this, layout, title);
        m_label = new QLabel(message, this);
        m_label->setWordWrap(true);
        m_label->setStyleSheet(QStringLiteral("color:#cbd2e2;font-size:12px;"));
        layout->addWidget(m_label);
        m_bar = new QProgressBar(this);
        m_bar->setRange(0, 100);
        m_bar->setValue(0);
        m_bar->setTextVisible(false);
        m_bar->setFixedHeight(10);
        m_bar->setStyleSheet(QStringLiteral(
            "QProgressBar{background:#252b40;border:1px solid #454d66;border-radius:5px;}"
            "QProgressBar::chunk{background:#8b6be3;border-radius:4px;}"));
        layout->addWidget(m_bar);
    }

    void setLabelText(const QString &text) { m_label->setText(text); }
    void setRange(int minimum, int maximum) { m_bar->setRange(minimum, maximum); }
    void setValue(int value) { m_bar->setValue(value); }

private:
    QLabel *m_label = nullptr;
    QProgressBar *m_bar = nullptr;
};

} // namespace GoatUi

#endif // GOATTHEMEDDIALOG_H

