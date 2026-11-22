#include "settingswidget.h"

#include "../controller/settingscontroller.h"
#include "../util/filehelper.h"
#include "../util/stylehelper.h"

#include <QBoxLayout>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QObject>
#include <QPushButton>
#include <QRegularExpression>
#include <QStyle>
#include <QTemporaryFile>
#include <QWidget>
#include <QtContainerFwd>
#include <qlogging.h>
#include <qnamespace.h>
#include <sys/types.h>

namespace {

/// 出错控件的标记，QSS 里可用 QLineEdit[error="true"] 之类做高亮
constexpr const char* kErrorProperty = "error";

void setFieldError(QWidget* widget, bool hasError)
{
    if (widget == nullptr) {
        return;
    }
    widget->setProperty(kErrorProperty, hasError);
    // 属性变化不会自动触发重绘，必须手动刷新样式
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
}

} // namespace

SettingsWidget::SettingsWidget(SettingsController* controller, QWidget* parent)
    : QDialog{parent}, m_controller{controller}
{
    setUpUI();
    setWindowTitle("系统设置");
    resize(900, 600);
    initConnect();
    if (!StyleHelper::initQSS(":/qss/settings.qss", this)) {
        qWarning() << "设置页面 QSS 加载失败";
    }
}

void SettingsWidget::setUpUI()
{
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    QLabel* tittleLab       = new QLabel("监控系统设置页");
    tittleLab->setObjectName("settings_title");
    tittleLab->setAlignment(Qt::AlignCenter);
    mainLayout->addWidget(tittleLab);

    // 表单
    QGridLayout* formLayout = new QGridLayout;
    formLayout->setHorizontalSpacing(12);
    formLayout->setVerticalSpacing(18);
    formLayout->setColumnStretch(1, 1);

    // 存储根目录：录像与图片按 videos / pictures 子目录自动分开存放
    QLabel* pathLab = new QLabel("存储根目录", this);
    m_pathEdit      = new QLineEdit(this);
    m_pathEdit->setReadOnly(true);
    m_pathEdit->setCursor(Qt::PointingHandCursor);
    m_browseBtn = new QPushButton("浏览", this);

    formLayout->addWidget(pathLab, 0, 0);
    formLayout->addWidget(m_pathEdit, 0, 1);
    formLayout->addWidget(m_browseBtn, 0, 2);

    // 时间间隔（保存时校验）
    QLabel* instervalLab = new QLabel("间隔时间", this);
    m_intervalBox        = new QComboBox(this);
    for (int seconds : SettingsDraft::AllowedIntervals) {
        m_intervalBox->addItem(QString("%1s").arg(seconds), seconds);
    }

    formLayout->addWidget(instervalLab, 1, 0);
    formLayout->addWidget(m_intervalBox, 1, 1);

    // 摄像头行
    for (int i = 0; i < SettingsDraft::Channels; ++i) {
        m_cameraLabs[i] = new QLabel(this);
        m_cameraLabs[i]->setAlignment(Qt::AlignCenter);

        m_cameraNameEdits[i] = new QLineEdit(this);
        m_cameraNameEdits[i]->setPlaceholderText("通道名");

        m_channelBoxes[i] = new QComboBox(this);
        for (int ch = 1; ch <= SettingsDraft::Channels; ++ch)
            m_channelBoxes[i]->addItem(QString("通道%1").arg(ch), ch);

        formLayout->addWidget(m_cameraLabs[i], i + 2, 0);
        formLayout->addWidget(m_cameraNameEdits[i], i + 2, 1);
        formLayout->addWidget(m_channelBoxes[i], i + 2, 2);
    }

    mainLayout->addLayout(formLayout);
    mainLayout->addStretch();

    // 按钮
    QHBoxLayout* btnLayout = new QHBoxLayout;
    m_saveBtn              = new QPushButton("保存", this);
    m_cancelBtn            = new QPushButton("取消", this);
    btnLayout->addStretch();
    btnLayout->addWidget(m_saveBtn);
    btnLayout->addSpacing(60);
    btnLayout->addWidget(m_cancelBtn);
    btnLayout->addStretch();

    mainLayout->addLayout(btnLayout);
}

void SettingsWidget::initConnect()
{
    connect(m_browseBtn, &QPushButton::clicked, this, &SettingsWidget::onBrowse);
    connect(m_saveBtn, &QPushButton::clicked, this, &SettingsWidget::onSave);
    connect(m_cancelBtn, &QPushButton::clicked, this, &SettingsWidget::onCancel);
}

void SettingsWidget::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    refreshFromModel();
}

void SettingsWidget::onBrowse()
{
    const QString dir =
        QFileDialog::getExistingDirectory(this, "选择存储根目录", m_pathEdit->text());
    if (dir.isEmpty()) {
        return;
    }

    QString reason;
    if (!FileHelper::isDirWritable(dir, &reason)) {
        QMessageBox::warning(this, "路径不可写",
                             QString("无法在所选目录写入文件：\n%1\n\n%2").arg(dir, reason));
        return;
    }

    m_pathEdit->setText(dir);
    m_pathEdit->setCursorPosition(0);
    m_pathEdit->setToolTip(dir);
    setFieldError(m_pathEdit, false);
}

void SettingsWidget::onSave()
{
    if (m_controller == nullptr) {
        return;
    }

    const QMessageBox::StandardButton res = QMessageBox::question(
        this, "确认保存?", "是否确认保存设置", QMessageBox::Yes | QMessageBox::No);
    if (res == QMessageBox::No) {
        return;
    }

    // 保存失败的判定与回滚全在控制器内完成，这里只看返回值
    const QList<FieldError> errors = m_controller->apply(collectDraft());
    if (!errors.isEmpty()) {
        showErrors(errors);
        return;
    }

    QMessageBox::information(this, "提示", "设置已保存");
    accept();
}

void SettingsWidget::onCancel()
{
    const QMessageBox::StandardButton res = QMessageBox::question(
        this, "确认取消?", "是否确认取消设置", QMessageBox::Yes | QMessageBox::No);
    if (res == QMessageBox::No) {
        return;
    }
    reject();
}

void SettingsWidget::refreshFromModel()
{
    if (m_controller == nullptr) {
        return;
    }

    const SettingsDraft& draft = m_controller->draft();

    m_pathEdit->setText(draft.filePath);
    m_pathEdit->setCursorPosition(0);
    m_pathEdit->setToolTip(draft.filePath);

    const int intervalIdx = m_intervalBox->findData(draft.timeInterval);
    m_intervalBox->setCurrentIndex(intervalIdx >= 0 ? intervalIdx : 0);

    for (int i = 0; i < SettingsDraft::Channels; ++i) {
        const CameraInfo& cam = draft.cameras.at(i);
        m_cameraLabs[i]->setText(cam.getCameraName());
        m_cameraNameEdits[i]->setText(cam.getChannelName());

        const int channelIdx = m_channelBoxes[i]->findData(cam.getChannelId());
        m_channelBoxes[i]->setCurrentIndex(channelIdx >= 0 ? channelIdx : 0);

        setFieldError(m_cameraNameEdits[i], false);
        setFieldError(m_channelBoxes[i], false);
    }
    setFieldError(m_pathEdit, false);
}

SettingsDraft SettingsWidget::collectDraft() const
{
    SettingsDraft draft;
    // 保留控制器里已有的设备信息，界面只可编辑路径、间隔、通道名与通道号
    if (m_controller != nullptr) {
        draft = m_controller->draft();
    }

    draft.filePath     = m_pathEdit->text();
    draft.timeInterval = m_intervalBox->currentData().toInt();

    draft.cameras.clear();
    for (int i = 0; i < SettingsDraft::Channels; ++i) {
        CameraInfo cam;
        cam.setChannelName(m_cameraNameEdits[i]->text().trimmed());
        cam.setChannelId(m_channelBoxes[i]->currentData().toInt());

        // 相机名与 deviceId 不由界面编辑，从当前快照继承
        const CameraInfo& current = m_controller->draft().cameras.at(i);
        cam.setCameraName(current.getCameraName());
        cam.setDeviceId(current.getDeviceId());

        draft.cameras.append(cam);
    }
    return draft;
}

void SettingsWidget::showErrors(const QList<FieldError>& errors)
{
    if (errors.isEmpty()) {
        return;
    }

    QStringList messages;
    QWidget* firstBad = nullptr;
    for (const FieldError& error : errors) {
        messages.append(error.message);

        QWidget* widget = widgetFor(error.field, error.index);
        setFieldError(widget, true);
        if (firstBad == nullptr) {
            firstBad = widget;
        }
    }

    QMessageBox::warning(this, "输入不合法", messages.join('\n'));
    if (firstBad != nullptr) {
        firstBad->setFocus();
    }
}

QWidget* SettingsWidget::widgetFor(SettingsField field, int index) const
{
    switch (field) {
    case SettingsField::FilePath:
        return m_pathEdit;
    case SettingsField::TimeInterval:
        return m_intervalBox;
    case SettingsField::ChannelName:
        return (index >= 0 && index < SettingsDraft::Channels) ? m_cameraNameEdits[index] : nullptr;
    case SettingsField::ChannelId:
        return (index >= 0 && index < SettingsDraft::Channels) ? m_channelBoxes[index] : nullptr;
    }
    return nullptr;
}
