#include "monitorwidget.h"
#include "../controller/monitorcontroller.h"
#include "../util/stylehelper.h"

#include <QBoxLayout>
#include <QBrush>
#include <QButtonGroup>
#include <QCheckBox>
#include <QColor>
#include <QDateTime>
#include <QGridLayout>
#include <QIcon>
#include <QLabel>
#include <QLayout>
#include <QLayoutItem>
#include <QListWidget>
#include <QMessageBox>
#include <QObject>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSize>
#include <QSizePolicy>
#include <QStackedLayout>
#include <QStyle>
#include <QWidget>
#include <qlogging.h>
#include <qnamespace.h>

namespace {
constexpr const char* kBadgeProperty = "recState";
/// item 上保存未加录制前缀的原始文字，刷新时据此重拼
constexpr int kChannelNameRole = Qt::UserRole + 1;
} // namespace

MonitorWidget::MonitorWidget(MonitorController* controller, QWidget* parent)
    : QWidget{parent}, m_controller(controller)
{
    setUpUI();
    initConnect();
    if (!StyleHelper::initQSS(":/qss/montior.qss", this)) {
        qWarning() << "监控页面 QSS 加载失败";
    }
}

void MonitorWidget::setUpUI()
{
    // 横向布局
    QHBoxLayout* mainLayout = new QHBoxLayout(this);

    // 左侧设备列表
    QWidget* leftWidget = new QWidget;
    leftWidget->setObjectName("left_box");
    QVBoxLayout* leftLayout = new QVBoxLayout;
    leftWidget->setLayout(leftLayout);

    QLabel* deviceListLab = new QLabel("设备列表");
    deviceListLab->setObjectName("device_list");
    deviceListLab->setAlignment(Qt::AlignCenter);
    leftLayout->addWidget(deviceListLab);

    // 列表
    m_deviceList = new QListWidget;
    leftLayout->addWidget(m_deviceList);

    mainLayout->addWidget(leftWidget, 1);

    // 右侧监控区
    QWidget* rightWidget     = new QWidget;
    QVBoxLayout* rightLayout = new QVBoxLayout;
    rightWidget->setLayout(rightLayout);

    // 画面容器
    QWidget* videoContainer = new QWidget;
    m_grid                  = new QGridLayout(videoContainer);
    m_grid->setContentsMargins(0, 0, 0, 0);
    rightLayout->addWidget(videoContainer, 8);

    m_recStates.fill(RecState::Off, kChannelCout);
    m_views.reserve(kChannelCout);
    m_recordingBadges.reserve(kChannelCout);
    for (int i = 0; i < kChannelCout; ++i) {
        QLabel* view = new QLabel(videoContainer);
        view->setPixmap(QPixmap(":/image/no_camera.png"));
        view->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        view->setScaledContents(true);
        view->setAlignment(Qt::AlignCenter);
        view->setMinimumSize(200, 150);
        m_views.append(view);

        // 录制角标叠在画面右上角；作为 view 的子控件，单/四通道切换时自动跟随
        QLabel* badge = new QLabel(view);
        badge->setObjectName("rec_badge");
        badge->setAlignment(Qt::AlignCenter);
        badge->hide();

        QGridLayout* overlay = new QGridLayout(view);
        overlay->setContentsMargins(8, 8, 8, 8);
        overlay->addWidget(badge, 0, 0, Qt::AlignRight | Qt::AlignTop);
        m_recordingBadges.append(badge);
    }

    // 下方按钮布局
    m_channelBtnGroup      = new QButtonGroup(this);
    QHBoxLayout* btnLayout = new QHBoxLayout;
    m_channel1Btn          = new QPushButton(QIcon(":/image/retcangle.png"), "");
    m_channel4Btn          = new QPushButton(QIcon(":/image/channel.png"), "");
    m_channel1Btn->setIconSize(QSize(80, 80));
    m_channel4Btn->setIconSize(QSize(80, 80));
    m_channel1Btn->setCheckable(true);
    m_channel4Btn->setCheckable(true);
    m_channel4Btn->setChecked(true);
    m_channelBtnGroup->addButton(m_channel1Btn, 0);
    m_channelBtnGroup->addButton(m_channel4Btn, 1);
    btnLayout->addWidget(m_channel1Btn);
    btnLayout->addWidget(m_channel4Btn);
    // 移动侦测复选框
    m_motionCheckBox = new QCheckBox("移动侦测");
    m_motionCheckBox->setCheckable(true);
    m_motionCheckBox->setChecked(false);
    btnLayout->addWidget(m_motionCheckBox);
    btnLayout->addStretch();
    btnLayout->setSpacing(30);
    rightLayout->addLayout(btnLayout, 1);
    mainLayout->addWidget(rightWidget, 8);
}

void MonitorWidget::initConnect()
{
    if (m_controller == nullptr) {
        qWarning() << "MonitorWidget 未绑定 MonitorController，跳过信号连接";
        return;
    }

    connect(m_channelBtnGroup, &QButtonGroup::idClicked, this,
            [this](int id) { applyLayout(id == 1); });
    connect(m_deviceList, &QListWidget::currentRowChanged, this, &MonitorWidget::onDeviceSelected);

    connect(m_controller, &MonitorController::frameReady, this,
            [this](int channelId, const QImage& image) {
                QLabel* view = viewFor(channelId);
                if (view == nullptr || view->isHidden()) {
                    return; ///< 隐藏通道不渲染
                }

                // 采集快于界面刷新时丢弃积压帧：跨线程信号是队列连接且队列无界，
                // 主线程消化不及会让队列持续增长（1080p 每帧约 6MB），
                // 表现为画面延迟累积、内存上涨。界面 30Hz 已足够顺滑。
                const qint64 now = QDateTime::currentMSecsSinceEpoch();
                if (now - m_lastRenderMs.value(channelId, 0) < m_renderIntervalMs) {
                    return;
                }
                m_lastRenderMs.insert(channelId, now);

                // 缩略图尺寸下平滑插值肉眼无差别，但 1080p 单帧 3.47ms vs 0.40ms，
                // 四路并发占主线程 42% vs 5%
                view->setPixmap(QPixmap::fromImage(
                    image.scaled(view->size(), Qt::KeepAspectRatio, Qt::FastTransformation)));
            });
    connect(m_controller, &MonitorController::channelStateChanged, this,
            [this](int channelId, bool running, const QString& message) {
                QLabel* view = viewFor(channelId);
                if (view == nullptr || running) {
                    return;
                }
                view->setPixmap(QPixmap());
                view->setText(message);
            });
    connect(m_controller, &MonitorController::recordingStateChanged, this,
            &MonitorWidget::onRecordingStateChanged);
    m_controller->setVisibleChannel(0);
    applyLayout(true);

    connect(m_controller, &MonitorController::channelsChanged, this,
            &MonitorWidget::refreshChannelViews);
    connect(m_controller, &MonitorController::detectionStateChanged, this,
            &MonitorWidget::onDetectionStateChanged);
    connect(m_motionCheckBox, &QCheckBox::toggled, this, &MonitorWidget::onMotionToggled);
    connect(m_controller, &MonitorController::detectionPermittedChanged, this,
            &MonitorWidget::refreshMotionCheckBox);
    refreshChannelViews();
    refreshMotionCheckBox();
}

QLabel* MonitorWidget::viewFor(int channelId) const
{
    const int index = channelId - 1;
    if (index < 0 || index >= m_views.size()) {
        return nullptr;
    }
    return m_views.at(index);
}

void MonitorWidget::applyLayout(bool fourChannel)
{
    // 布局切换会改变开关的作用范围（单通道 vs 四路总开关），
    // 统一先停掉全部侦测，避免「界面显示一路、实际四路在跑」的状态错位
    if (m_controller != nullptr && !m_controller->detectingChannels().isEmpty()) {
        m_controller->stopAllDetection();
    }

    m_fourChannel = fourChannel;
    (fourChannel ? m_channel4Btn : m_channel1Btn)->setChecked(true);

    // 只摘布局项，不删除控件
    while (QLayoutItem* item = m_grid->takeAt(0)) {
        delete item;
    }

    if (fourChannel) {
        m_controller->setVisibleChannel(0);
        for (int i = 0; i < m_views.size(); ++i) {
            m_views.at(i)->show();
            m_grid->addWidget(m_views.at(i), i / 2, i % 2);
        }
        refreshMotionCheckBox();
        return;
    }

    const int index = m_singleChannelId - 1;
    m_controller->setVisibleChannel(m_singleChannelId);
    for (int i = 0; i < m_views.size(); ++i) {
        if (i == index) {
            m_views.at(i)->show();
            m_grid->addWidget(m_views.at(i), 0, 0, 2, 2);
        } else {
            m_views.at(i)->hide();
        }
    }
    refreshMotionCheckBox();
}

void MonitorWidget::refreshChannelViews()
{
    if (m_controller == nullptr || m_deviceList == nullptr) {
        return;
    }

    // RAII：构造/析构即完成屏蔽与恢复，变量本身不需要再使用
    [[maybe_unused]] const QSignalBlocker blocker(m_deviceList);
    m_deviceList->clear();
    for (const auto& channel : m_controller->channels()) {
        auto* item = new QListWidgetItem(QIcon(":/image/monitor.png"), QString());
        item->setData(Qt::UserRole, channel.channelId);
        item->setData(kChannelNameRole,
                      QStringLiteral("通道%1  %2").arg(channel.channelId).arg(channel.channelName));
        applyDeviceItemState(item, channel.channelId);
        m_deviceList->addItem(item);
    }

    for (int i = 0; i < m_deviceList->count(); ++i) {
        if (m_deviceList->item(i)->data(Qt::UserRole).toInt() == m_singleChannelId) {
            m_deviceList->setCurrentRow(i);
            break;
        }
    }
}

void MonitorWidget::onDeviceSelected(int row)
{
    if (row < 0) {
        return;
    }
    auto* item = m_deviceList->item(row);
    if (item == nullptr) {
        return;
    }

    const int channelId = item->data(Qt::UserRole).toInt();
    if (channelId <= 0 || channelId == m_singleChannelId) {
        return;
    }

    // 单通道下切换通道时，原通道的侦测随之停止，避免新通道误继承开启态；
    // 先停侦测再改当前通道
    if (m_controller != nullptr && !m_controller->detectingChannels().isEmpty()) {
        m_controller->stopAllDetection();
        [[maybe_unused]] const QSignalBlocker blocker(m_motionCheckBox);
        m_motionCheckBox->setChecked(false);
    }

    m_singleChannelId = channelId;
    if (!m_fourChannel) {
        applyLayout(false);
    }
    refreshMotionCheckBox();
}

void MonitorWidget::onRecordingStateChanged(int channelId, RecState state, const QString& message)
{
    const int index = channelId - 1;
    if (index < 0 || index >= m_recStates.size()) {
        return;
    }

    m_recStates[index] = state;
    updateRecordingBadge(channelId, state);

    // 只刷新本通道那一行，避免整表重建导致滚动位置与选中项跳动
    for (int row = 0; row < m_deviceList->count(); ++row) {
        QListWidgetItem* item = m_deviceList->item(row);
        if (item != nullptr && item->data(Qt::UserRole).toInt() == channelId) {
            applyDeviceItemState(item, channelId);
            break;
        }
    }

    if (state == RecState::Failed && !message.isEmpty()) {
        qWarning() << "通道" << channelId << "录制失败:" << message;
    }
}

void MonitorWidget::applyDeviceItemState(QListWidgetItem* item, int channelId)
{
    if (item == nullptr) {
        return;
    }

    const int index = channelId - 1;
    const RecState state =
        (index >= 0 && index < m_recStates.size()) ? m_recStates.at(index) : RecState::Off;

    QString text = item->data(kChannelNameRole).toString();
    if (state == RecState::Recording) {
        text.prepend(QStringLiteral("[录制中] "));
    } else if (state == RecState::Failed) {
        text.prepend(QStringLiteral("[录制失败] "));
    }

    item->setText(text);
    item->setForeground(state == RecState::Failed ? QBrush(QColor("#FF4D4F")) : QBrush());
}

void MonitorWidget::updateRecordingBadge(int channelId, RecState state)
{
    const int index = channelId - 1;
    if (index < 0 || index >= m_recordingBadges.size()) {
        return;
    }

    QLabel* badge = m_recordingBadges.at(index);
    switch (state) {
    case RecState::Recording:
        badge->setText(QStringLiteral("● 录制中"));
        badge->setProperty(kBadgeProperty, "recording");
        badge->show();
        break;
    case RecState::Failed:
        badge->setText(QStringLiteral("● 录制失败"));
        badge->setProperty(kBadgeProperty, "failed");
        badge->show();
        break;
    case RecState::Off:
    case RecState::Waiting:
        badge->hide();
        break;
    }

    // 动态属性变化不会自动触发重绘，必须手动刷新样式
    badge->style()->unpolish(badge);
    badge->style()->polish(badge);
}

void MonitorWidget::onMotionToggled(bool checked)
{
    if (m_controller == nullptr) {
        return;
    }

    // 四通道布局下是总开关：勾选即四路同时开始侦测；
    // 单通道布局下只作用于当前显示通道
    const bool ok = m_fourChannel ? m_controller->setAllDetectionEnabled(checked)
                                  : m_controller->setDetectionEnabled(m_singleChannelId, checked);

    if (!ok) {
        // 失败原因由 detectionStateChanged 回填提示，这里只把勾选状态摆正
        [[maybe_unused]] const QSignalBlocker blocker(m_motionCheckBox);
        m_motionCheckBox->setChecked(false);
    }
    refreshMotionCheckBox();
}

void MonitorWidget::onDetectionStateChanged(int /*channelId*/, bool /*enabled*/,
                                            const QString& message)
{
    // 四路可同时侦测，单个通道的状态不再单独反映到开关上，
    // 统一由 detectingChannels() 的数量决定勾选态
    if (!message.isEmpty()) {
        QMessageBox::warning(this, "移动侦测", message);
    }
    refreshMotionCheckBox();
}

void MonitorWidget::refreshMotionCheckBox()
{
    if (m_controller == nullptr || m_motionCheckBox == nullptr) {
        return;
    }

    // 已登录 + 模型可用；四通道布局下同样允许开启（总开关）
    const bool permitted = m_controller->isDetectionPermitted();
    const bool available = m_controller->isDetectorAvailable() && permitted;
    m_motionCheckBox->setEnabled(available);

    const QList<int> active = m_controller->detectingChannels();
    // 四通道：全部运行中的通道都在侦测才显示勾选；单通道：只看当前通道
    const bool allActive = !active.isEmpty() && active.size() >= m_controller->channels().size();
    const bool checked   = m_fourChannel ? allActive : active.contains(m_singleChannelId);
    {
        [[maybe_unused]] const QSignalBlocker blocker(m_motionCheckBox);
        m_motionCheckBox->setChecked(available && checked);
    }

    // 这里只做 UI 投影，不得调用控制器改状态：登出时 setDetectionPremitted(false)
    // 已经负责停掉侦测，若在此处再兜底 stopAllDetection，会与信号回调形成
    // refreshMotionCheckBox → stopAllDetection → detectionStateChanged 的无界递归

    QString tip;
    if (available) {
        tip = m_fourChannel ? QStringLiteral("四路同时开启移动侦测")
                            : QStringLiteral("仅对当前显示通道生效");
    } else if (!permitted) {
        tip = QStringLiteral("请先登录后开启移动侦测");
    } else {
        tip = QStringLiteral("检测模型加载失败，移动侦测不可用");
    }
    m_motionCheckBox->setToolTip(tip);
}
