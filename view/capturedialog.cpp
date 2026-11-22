#include "capturedialog.h"
#include "../util/stylehelper.h"

#include <QBoxLayout>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QWidget>
#include <qlogging.h>
#include <qnamespace.h>

CaptureDialog::CaptureDialog(const QString &defaultName, const QString &defaultDir, QWidget *parent)
    : QDialog(parent), m_defaultDir(defaultDir)
{
    setUpUI();
    setWindowTitle("保存截图");
    setMinimumWidth(560);

    m_nameEdit->setText(defaultName);
    m_nameEdit->selectAll();
    m_dirEdit->setText(defaultDir);
    m_dirEdit->setCursorPosition(0);

    if (!StyleHelper::initQSS(":/qss/settings.qss", this))
    {
        qWarning() << "截取对话框 QSS 加载失败";
    }
}

void CaptureDialog::setUpUI()
{
    auto *mainLayout = new QVBoxLayout(this);

    auto *formLayout = new QGridLayout;
    formLayout->setHorizontalSpacing(12);
    formLayout->setVerticalSpacing(14);
    formLayout->setColumnStretch(1, 1);

    auto *nameLab = new QLabel("文件名", this);
    m_nameEdit = new QLineEdit(this);
    m_nameEdit->setPlaceholderText("手动_通道X_YYYYMMDDHHMMSS.jpg");
    formLayout->addWidget(nameLab, 0, 0);
    formLayout->addWidget(m_nameEdit, 0, 1, 1, 2);

    auto *dirLab = new QLabel("目标文件夹", this);
    m_dirEdit = new QLineEdit(this);
    m_dirEdit->setReadOnly(true);
    m_dirEdit->setCursor(Qt::PointingHandCursor);
    auto *browseBtn = new QPushButton("浏览", this);
    formLayout->addWidget(dirLab, 1, 0);
    formLayout->addWidget(m_dirEdit, 1, 1);
    formLayout->addWidget(browseBtn, 1, 2);

    mainLayout->addLayout(formLayout);

    // 错误提示常驻一行，高度固定，出错时不会让对话框跳动
    m_errorLab = new QLabel(this);
    m_errorLab->setObjectName("capture_error");
    m_errorLab->setWordWrap(true);
    m_errorLab->setMinimumHeight(24);
    mainLayout->addWidget(m_errorLab);

    auto *btnLayout = new QHBoxLayout;
    m_okBtn = new QPushButton("确定", this);
    m_cancelBtn = new QPushButton("取消", this);
    m_okBtn->setDefault(true);
    btnLayout->addStretch();
    btnLayout->addWidget(m_okBtn);
    btnLayout->addSpacing(40);
    btnLayout->addWidget(m_cancelBtn);
    mainLayout->addLayout(btnLayout);

    connect(browseBtn, &QPushButton::clicked, this, &CaptureDialog::onBrowseClicked);
    connect(m_okBtn, &QPushButton::clicked, this, &CaptureDialog::onOkClicked);
    connect(m_cancelBtn, &QPushButton::clicked, this, &CaptureDialog::reject);
    connect(m_nameEdit, &QLineEdit::returnPressed, this, &CaptureDialog::onOkClicked);
}

QString CaptureDialog::targetFilePath() const
{
    const QString dir = m_dirEdit->text().trimmed();
    const QString name = m_nameEdit->text().trimmed();
    if (dir.isEmpty() || name.isEmpty())
    {
        return {};
    }
    return QDir(dir).filePath(name);
}

void CaptureDialog::showError(const QString &message)
{
    m_errorLab->setText(message);
    setBusy(false);
}

void CaptureDialog::setBusy(bool busy)
{
    m_okBtn->setEnabled(!busy);
    m_cancelBtn->setEnabled(!busy);
    m_nameEdit->setEnabled(!busy);
}

void CaptureDialog::onOkClicked()
{
    // 只做输入层面的检查；文件重名与写入失败由 controller 判定，
    // 因为那需要真正尝试写盘才能得到确切原因
    if (!validateInput())
    {
        return;
    }
    emit captureConfirmed();
}

bool CaptureDialog::validateInput()
{
    m_errorLab->clear();

    const QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty())
    {
        showError(QStringLiteral("文件名不能为空"));
        m_nameEdit->setFocus();
        return false;
    }

    // 文件名里带路径分隔符会让文件跑到别的目录，直接拦掉
    if (name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')))
    {
        showError(QStringLiteral("文件名不能包含路径分隔符"));
        m_nameEdit->setFocus();
        return false;
    }

    const QString dir = m_dirEdit->text().trimmed();
    if (dir.isEmpty())
    {
        showError(QStringLiteral("目标文件夹不能为空，请点击浏览选择"));
        return false;
    }

    const QFileInfo dirInfo(dir);
    if (!dirInfo.exists())
    {
        showError(QStringLiteral("目标文件夹不存在：%1").arg(dir));
        return false;
    }
    if (!dirInfo.isDir())
    {
        showError(QStringLiteral("目标路径不是文件夹：%1").arg(dir));
        return false;
    }
    return true;
}

void CaptureDialog::onBrowseClicked()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, "选择目标文件夹", m_dirEdit->text().isEmpty() ? m_defaultDir : m_dirEdit->text());
    if (dir.isEmpty())
    {
        return;
    }

    m_dirEdit->setText(dir);
    m_dirEdit->setCursorPosition(0);
    m_dirEdit->setToolTip(dir);
    m_errorLab->clear();
}
