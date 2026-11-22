#ifndef MONITORWIDGET_H
#define MONITORWIDGET_H

#include "../model/recordingtypes.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QGridLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QStackedLayout>
#include <QWidget>
#include <QtContainerFwd>
#include <qwindowdefs.h>

class MonitorController;
class QButtonGroup;

class MonitorWidget : public QWidget
{
    Q_OBJECT
public:
    explicit MonitorWidget(MonitorController* controller, QWidget* parent = nullptr);

private slots:
    void refreshChannelViews();
    void onDeviceSelected(int row);
    /// 录制状态变化：更新画面角标与设备列表标记
    void onRecordingStateChanged(int channelId, RecState state, const QString& message);
    /// 移动侦测开关：单通道下作用于当前通道，四通道下为四路总开关
    void onMotionToggled(bool checked);
    /// 侦测开关状态变化（含模型不可用），同步控件状态
    void onDetectionStateChanged(int channelId, bool enabled, const QString& message);

private:
    void setUpUI();
    void initConnect();
    void applyLayout(bool fourChannel);
    QLabel* viewFor(int channelId) const;

    void updateRecordingBadge(int channelId, RecState state);
    /// 按当前录制状态刷新设备列表中的一行（不重建整表）
    void applyDeviceItemState(QListWidgetItem* item, int channelId);

    /// 按「模型是否可用 + 登录态 + 当前侦测通道数」重算开关可用性与勾选态
    void refreshMotionCheckBox();

    static constexpr int kChannelCout = 4;

    MonitorController* m_controller = nullptr;
    QGridLayout* m_grid             = nullptr;
    QVector<QLabel*> m_views;
    QVector<QLabel*> m_recordingBadges;
    QVector<RecState> m_recStates;
    QPushButton* m_channel1Btn      = nullptr;
    QPushButton* m_channel4Btn      = nullptr;
    QCheckBox* m_motionCheckBox     = nullptr;
    QListWidget* m_deviceList       = nullptr;
    QButtonGroup* m_channelBtnGroup = nullptr;

    int m_singleChannelId = 1;    ///< 单通道模式当前显示的通道 1-4
    bool m_fourChannel    = true; ///< 当前是否为四通道布局

    /// 每通道上次渲染时刻，用于丢弃采集快于界面刷新时积压的帧
    QHash<int, qint64> m_lastRenderMs;
    static constexpr int m_renderIntervalMs = 33; ///< 约 30Hz
};

#endif // MONITORWIDGET_H
