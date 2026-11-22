#ifndef VIDEOREPLAYWIDGET_H
#define VIDEOREPLAYWIDGET_H

#include "../model/imagedto.h"
#include "../model/videorecord.h"

#include <QLabel>
#include <QListWidget>
#include <QObject>
#include <QPushButton>
#include <QWidget>
#include <qevent.h>
#include <qtmetamacros.h>

class FilterPanel;
class ImageController;
class PhotoGalleryWidget;
class PlaybackController;
class QTabWidget;
class VideoPanel;
class QHBoxLayout;

/**
 * @class VideoReplayWidget
 * @brief 录像回看的公共骨架：左侧筛选+列表+分页，右侧「视频/图片」双标签页
 *
 * 「普通视频回看」与「移动侦测回看」两个页面在检索、分页、选中即打开、
 * 播放/暂停/倍速/拖动、截取上的交互完全一致，差别只有三处：
 *   1. 查哪种录像 —— 由 videoTypeFilter() 决定，注入到 SQL 的 video_type
 *   2. 查哪种图片 —— 由 photoTypeFilter() 决定，图片页只显示对应类型
 *   3. 图片标签页内容 —— 由 createPhotoPage() 决定
 *
 * 右侧容器的形状（标签页顺序与标题）是公共约定，收在基类里，
 * 子类只提供图片页的内容。
 *
 * @note 构造顺序约束：m_videoPanel 由基类 setUpUI() 先创建，之后才经
 *       buildRightPanel() 调 createPhotoPage()，子类可直接使用 m_videoPanel。
 */
class VideoReplayWidget : public QWidget
{
    Q_OBJECT
public:
    /**
     * @param controller 录像检索与播放
     * @param imageController 图片检索；可为空，图片页会提示「图片功能未初始化」
     * @param parent
     */
    VideoReplayWidget(PlaybackController* controller, ImageController* imageController,
                      QWidget* parent = nullptr);

public slots:
    /**
     * @brief 按关联录像定位并打开，seek 到图片拍摄时间点
     * @param videoPath abnormal_event.video_path
     * @param shotTime  图片拍摄时间
     * @param error     失败原因，可直接展示
     * @return 成功切换到视频页并打开录像
     * @note 筛选会静默切到该录像所在日期/通道，列表随之变成那一天的录像
     */
    bool locateVideoByShot(const QString& videoPath, const QDateTime& shotTime,
                           QString* error = nullptr);

    /**
     * @brief 切到图片标签并定位到某个异常事件的图片
     * @param eventId     abnormal_event.event_id
     * @param triggerTime 事件触发时间，用于把筛选收窄到该时段
     * @param channelId   触发通道
     * @param error       失败原因，可直接展示
     * @return 找到并打开对应图片返回 true
     * @note 图片已被删除或时间窗内查不到时返回 false
     */
    bool locateImageByEvent(qint64 eventId, const QDateTime& triggerTime, int channelId,
                            QString* error = nullptr);

protected:
    /**
     * @brief 本页只检索哪种录像，对应 video.video_type
     * @return 0=普通录制，1=移动侦测录制
     */
    virtual int videoTypeFilter() const = 0;

    /**
     * @brief 本页图片标签页只显示哪类图片，对应 feature_image.image_type
     * @return 0=手动截图，1=异常自动截图
     */
    virtual int photoTypeFilter() const = 0;

    /**
     * @brief 组装图片标签页的内容
     * @return 已完成布局的页面，所有权转移给本 widget
     * @note 只需返回内容，标签页容器与标题由基类固定装配。
     *       返回类型收窄为 PhotoGalleryWidget*：基类要接它的
     *       viewVideoRequested 信号做「查看对应视频」定位。
     *       禁止在基类构造函数期间被调用：子类尚未构造完成，
     *       虚表仍指向基类，纯虚调用会 terminate
     */
    virtual PhotoGalleryWidget* createPhotoPage() = 0;

    /**
     * @brief 子类构造完成后调用，装配右侧标签页并接上播放信号
     * @note 子类构造函数体里调用。基类构造期间不能调用 createPhotoPage()
     *       （纯虚方法在子类构造完成前无法派发），因此分为两步。
     */
    void buildRightPanel();

    /// 切回本页时按当前筛选条件刷新
    void showEvent(QShowEvent* event) override;

    /// 收集筛选面板的输入，并叠加本页的录像类型
    VideoQuery currentQuery() const;

    /// 按当前筛选查第 page 页并刷新列表与页码，越界时夹取后重查
    void query(int page);

    /**
     * @brief 接线播放控件与 controller 的信号
     * @param videoPanel 实际承载画面的控件
     * @note 子类在 buildRightPanel() 之后调用
     */
    void initPlaybackConnect(VideoPanel* videoPanel);

    // 左侧控件，子类可能需要（如普通页的截取按钮需要 controller）
    PlaybackController* m_controller = nullptr;
    /// 图片页的数据入口，子类在 createPhotoPage() 里交给 PhotoGalleryWidget
    ImageController* m_imageController = nullptr;
    FilterPanel* m_filterPanel         = nullptr;
    QListWidget* m_fileList            = nullptr;
    QPushButton* m_prevPageBtn         = nullptr;
    QPushButton* m_nextPageBtn         = nullptr;
    QLabel* m_pageLab                  = nullptr;

    /// 右侧画面控件，基类创建，供子类装配进标签页
    VideoPanel* m_videoPanel = nullptr;

    int m_currentPage = 1; ///< 当前页，从 1 开始
    int m_totalPages  = 1; ///< 总页数，空结果也按 1 显示
    int m_totalCount  = 0; ///< 满足条件的总条数

private slots:
    void onFilterChanged();
    void onPrevPageClicked();
    void onNextPageClicked();
    /// 单击列表条目：打开录像并停在首帧等用户点播放
    void onRecordClicked(QListWidgetItem* item);
    /// 双击列表条目：打开录像并立即开始播放
    void onRecordDoubleClicked(QListWidgetItem* item);
    /// 截取当前画面并入库。两个回看页行为一致，故收在基类
    void onCaptureClicked();
    /// 图片页请求查看关联视频：定位成功切入视频页，失败弹提示并停在回看页
    void onViewVideoRequested(const ImageRecord& record);

private:
    void setUpUI();
    void initConnect();

    /// 在当前筛选下的所有分页里找该录像条目；未找到返回 nullptr（占位提示项会被跳过）
    QListWidgetItem* findRecordItem(const VideoRecord& record);

    QHBoxLayout* m_mainLayout = nullptr; ///< 主横向布局，右侧内容在子类构造后加入
    QWidget* m_rightPanel     = nullptr; ///< 子类产出的右侧容器，防重复装配
    QTabWidget* m_tabWidget   = nullptr; ///< 右侧「视频/图片」标签容器，定位时要切回视频页
    /// 图片页，定位图片时要切到该标签；由 buildRightPanel() 保存
    PhotoGalleryWidget* m_photoPage = nullptr;

    void renderRecords(const QList<VideoRecord>& records);
    void showListMessage(const QString& text);
    void updatePageBar();
};

#endif // VIDEOREPLAYWIDGET_H
