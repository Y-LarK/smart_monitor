#include "logdetaildialog.h"
#include "../util/stylehelper.h"

#include <QBoxLayout>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QString>
#include <qlogging.h>

namespace {

QString timeText(const QDateTime& time)
{
    return time.isValid() ? time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                          : QStringLiteral("-");
}

} // namespace

LogDetailDialog::LogDetailDialog(const OperationLogRecord& record, QWidget* parent)
    : QDialog(parent)
{
    setUpUI(QStringLiteral("操作日志详情"));

    addField(QStringLiteral("日志ID"), QString::number(record.logId));
    addField(QStringLiteral("操作内容"), record.action);
    // 账号被删除后 LEFT JOIN 取不到名字，退回显示ID，详情不能因此留空
    addField(QStringLiteral("操作员"), record.userName.isEmpty()
                                           ? QStringLiteral("用户#%1").arg(record.userId)
                                           : record.userName);
    addField(QStringLiteral("操作时间"), timeText(record.createTime));
}

LogDetailDialog::LogDetailDialog(const AbnormalLogRecord& record, QWidget* parent)
    : QDialog(parent)
{
    setUpUI(QStringLiteral("异常日志详情"));

    addField(QStringLiteral("事件ID"), QString::number(record.eventId));
    addField(QStringLiteral("触发时间"), timeText(record.triggerTime));
    addField(QStringLiteral("通道"), record.channelName.isEmpty()
                                         ? QStringLiteral("通道%1").arg(record.channelId)
                                         : record.channelName);
    addField(QStringLiteral("事件类型"), eventTypeText(record.eventType));
    addField(QStringLiteral("关联图片数量"), QString::number(record.imageCount));
    addField(QStringLiteral("关联视频"), record.videoPath.isEmpty()
                                             ? QStringLiteral("无")
                                             : record.videoPath);

    m_videoMissing = record.videoPath.isEmpty() || !QFileInfo::exists(record.videoPath);

    // 两个入口只在异常日志详情出现，操作日志没有可跳转的目标
    auto* actionRow       = new QHBoxLayout;
    m_imagesBtn           = new QPushButton(QStringLiteral("查看关联图片"), this);
    m_videoBtn            = new QPushButton(QStringLiteral("查看对应视频"), this);
    actionRow->addWidget(m_imagesBtn);
    actionRow->addWidget(m_videoBtn);
    actionRow->addStretch(1);
    // 插在关闭按钮之前，保持「字段 → 操作 → 关闭」的阅读顺序
    m_mainLayout->insertLayout(m_mainLayout->count() - 1, actionRow);

    // 没有关联图片时置灰：点进去只会得到「关联图片不存在」
    if (record.imageCount <= 0) {
        m_imagesBtn->setEnabled(false);
        m_imagesBtn->setToolTip(QStringLiteral("该事件没有关联图片"));
    }
    if (m_videoMissing) {
        m_videoBtn->setToolTip(QStringLiteral("关联文件不存在"));
    }

    connect(m_imagesBtn, &QPushButton::clicked, this, [this] {
        // 先收起模态窗口：跳转会切页并打开大图，停在对话框上用户看不到结果
        accept();
        emit viewImagesRequested();
    });
    connect(m_videoBtn, &QPushButton::clicked, this,
            [this, videoPath = record.videoPath] {
                // 弹窗可能停留一段时间，文件状态按点击时重新判断
                if (videoPath.isEmpty() || !QFileInfo::exists(videoPath)) {
                    // 需求 3.7.3：关联文件不存在时提示，详情页仍可正常关闭
                    QMessageBox::information(this, QStringLiteral("提示"),
                                             QStringLiteral("文件不存在"));
                    return;
                }
                accept();
                emit viewVideoRequested();
            });
}

void LogDetailDialog::setUpUI(const QString& title)
{
    setWindowTitle(title);
    setModal(true);
    setMinimumWidth(520);

    m_mainLayout = new QVBoxLayout(this);

    auto* titleLab = new QLabel(title, this);
    titleLab->setAlignment(Qt::AlignCenter);
    m_mainLayout->addWidget(titleLab);

    m_formLayout = new QFormLayout;
    m_formLayout->setHorizontalSpacing(16);
    m_formLayout->setVerticalSpacing(12);
    m_mainLayout->addLayout(m_formLayout);
    m_mainLayout->addStretch(1);

    auto* closeBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(closeBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    // 单条删除入口放在详情里：关闭前先收起弹窗，二次确认交给列表页，
    // 避免本对话框在确认期间被销毁
    auto* deleteBtn = closeBox->addButton(QStringLiteral("删除该条"),
                                          QDialogButtonBox::DestructiveRole);
    connect(deleteBtn, &QPushButton::clicked, this, [this] {
        accept();
        emit deleteRequested();
    });

    m_mainLayout->addWidget(closeBox);

    if (!StyleHelper::initQSS(":/qss/log.qss", this)) {
        qWarning() << "日志详情 QSS 加载失败";
    }
}

void LogDetailDialog::addField(const QString& label, const QString& value)
{
    auto* nameLab = new QLabel(label, this);
    auto* valueLab = new QLabel(value, this);
    // 路径可能很长，允许换行并支持整段复制
    valueLab->setWordWrap(true);
    valueLab->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_formLayout->addRow(nameLab, valueLab);
}
