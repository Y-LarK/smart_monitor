#include "videoreplaywidget.h"
#include "../controller/playbackcontroller.h"
#include "../model/videorepository.h"
#include "../util/filterpanel.h"
#include "../util/stylehelper.h"
#include "../util/videopanel.h"
#include "capturedialog.h"
#include "photogallerywidget.h"

#include <QBoxLayout>
#include <QDateTime>
#include <QDialog>
#include <QLabel>
#include <QList>
#include <QListWidget>
#include <QMessageBox>
#include <QSize>
#include <QTabWidget>
#include <QVariant>
#include <QWidget>
#include <QtMinMax>
#include <qlogging.h>
#include <qnamespace.h>

VideoReplayWidget::VideoReplayWidget(PlaybackController* controller,
                                     ImageController* imageController, QWidget* parent)
    : QWidget{parent}, m_controller(controller), m_imageController(imageController)
{
    setUpUI();
    initConnect();
    updatePageBar();
    if (!StyleHelper::initQSS(":/qss/playback.qss", this)) {
        qWarning() << "回看页面 QSS 加载失败";
    }
}

void VideoReplayWidget::buildRightPanel()
{
    // 由子类构造函数体调用：此时子类已构造完成，虚表指向子类，
    // createPhotoPage() 才能正确派发。基类构造期间调用会触发纯虚调用而终止进程。
    if (m_rightPanel != nullptr) {
        return; // 防重复调用
    }

    // 标签页形状是公共约定：视频页固定，图片页由子类提供内容
    m_tabWidget = new QTabWidget;
    m_tabWidget->addTab(m_videoPanel, QStringLiteral("视频预览"));
    PhotoGalleryWidget* photoPage = createPhotoPage();
    m_tabWidget->addTab(photoPage, QStringLiteral("图片预览"));
    m_photoPage = photoPage;

    m_rightPanel = m_tabWidget;
    if (m_mainLayout != nullptr) {
        m_mainLayout->addWidget(m_rightPanel, 8);
    }

    // 「查看对应视频」的定位逻辑收在基类，两个回看页共用；
    // 手动截图页的按钮本就置灰，信号不会发出，这里不必区分页面
    connect(photoPage, &PhotoGalleryWidget::viewVideoRequested, this,
            &VideoReplayWidget::onViewVideoRequested);
}

void VideoReplayWidget::setUpUI()
{
    // 整体横向：左侧筛选+列表分页 右侧由子类组装
    QHBoxLayout* mainLayout = new QHBoxLayout(this);
    m_mainLayout            = mainLayout;

    // 左侧
    QWidget* leftWidget = new QWidget;
    leftWidget->setObjectName("play_left_box");
    QVBoxLayout* leftLayout = new QVBoxLayout;
    leftWidget->setLayout(leftLayout);
    // 筛选控件
    m_filterPanel = new FilterPanel;
    leftLayout->addWidget(m_filterPanel);

    m_fileList = new QListWidget;
    m_fileList->setObjectName("play_file_list");
    m_fileList->setIconSize(QSize(48, 48));
    m_fileList->setSpacing(2);
    leftLayout->addWidget(m_fileList, 1);

    m_pageLab = new QLabel;
    m_pageLab->setAlignment(Qt::AlignCenter);
    leftLayout->addWidget(m_pageLab);

    QHBoxLayout* pageLayout = new QHBoxLayout;
    m_prevPageBtn           = new QPushButton("上一页");
    m_nextPageBtn           = new QPushButton("下一页");
    pageLayout->addWidget(m_prevPageBtn);
    pageLayout->addStretch(1);
    pageLayout->addWidget(m_nextPageBtn);
    leftLayout->addLayout(pageLayout);

    mainLayout->addWidget(leftWidget, 1);

    // 画面控件先建好，供子类的 createRightPanel() 直接取用。
    // 右侧容器的装配延后到 buildRightPanel()：基类构造期间不能调用纯虚函数
    m_videoPanel = new VideoPanel;
}

void VideoReplayWidget::initConnect()
{
    connect(m_filterPanel, &FilterPanel::filterChanged, this, &VideoReplayWidget::onFilterChanged);
    connect(m_prevPageBtn, &QPushButton::clicked, this, &VideoReplayWidget::onPrevPageClicked);
    connect(m_nextPageBtn, &QPushButton::clicked, this, &VideoReplayWidget::onNextPageClicked);
}

void VideoReplayWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    // 首次进入或从其他页面切回时，按当前筛选条件刷新；
    // 未做任何筛选时就是当天 + 全部通道（FilterPanel 的默认值）
    query(m_currentPage);
}

VideoQuery VideoReplayWidget::currentQuery() const
{
    VideoQuery filter;
    filter.date      = m_filterPanel->date();
    filter.startTime = m_filterPanel->startTime();
    filter.endTime   = m_filterPanel->endTime();
    filter.channelId = m_filterPanel->channel();
    // 两个回看页共用 video 表，靠这一项把普通录像与侦测录像分开
    filter.videoType = videoTypeFilter();
    return filter;
}

void VideoReplayWidget::onFilterChanged()
{
    // 需求要求切换通道或日期后回到第 1 页；时间段一并按此处理，避免筛选后停留在越界页
    query(1);
}

void VideoReplayWidget::onPrevPageClicked()
{
    if (m_currentPage > 1) {
        query(m_currentPage - 1);
    }
}

void VideoReplayWidget::onNextPageClicked()
{
    if (m_currentPage < m_totalPages) {
        query(m_currentPage + 1);
    }
}

void VideoReplayWidget::query(int page)
{
    if (m_controller == nullptr) {
        return;
    }

    m_fileList->clear();

    QList<VideoRecord> records;
    int total = 0;
    QString error;
    if (!m_controller->query(currentQuery(), page, PlaybackController::kPageSize, &records, &total,
                             &error)) {
        m_currentPage = 1;
        m_totalPages  = 1;
        m_totalCount  = 0;
        showListMessage(QStringLiteral("查询失败：%1").arg(error));
        updatePageBar();
        return;
    }

    m_totalCount = total;
    m_totalPages =
        qMax(1, (total + PlaybackController::kPageSize - 1) / PlaybackController::kPageSize);
    m_currentPage = qBound(1, page, m_totalPages);

    // 录像被删除等情况下页码可能越界，用夹取后的页码重查一次，避免显示空页
    if (m_currentPage != page) {
        query(m_currentPage);
        return;
    }

    renderRecords(records);
    updatePageBar();
}

void VideoReplayWidget::renderRecords(const QList<VideoRecord>& records)
{
    if (records.isEmpty()) {
        showListMessage(QStringLiteral("当前条件下没有录像"));
        return;
    }

    for (const auto& record : records) {
        const QString typeText =
            record.videoType == 1 ? QStringLiteral("移动侦测") : QStringLiteral("正常录制");

        const QString text = QStringLiteral("%1\n通道%2 · %3")
                                 .arg(record.createTime.toString(QStringLiteral("HH:mm:ss")))
                                 .arg(record.channelId)
                                 .arg(typeText);

        auto* item = new QListWidgetItem(text, m_fileList);
        // 整条记录留给后续「播放与暂停录像」任务直接取用
        item->setData(Qt::UserRole, QVariant::fromValue(record));
        item->setToolTip(QStringLiteral("%1\n录制时间：%2\n时长：%3 秒\n路径：%4")
                             .arg(record.name)
                             .arg(record.createTime.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")))
                             .arg(record.durationSec)
                             .arg(record.path));
    }
}

void VideoReplayWidget::showListMessage(const QString& text)
{
    auto* item = new QListWidgetItem(text, m_fileList);
    item->setFlags(Qt::NoItemFlags); // 占位提示词不可选中
    item->setTextAlignment(Qt::AlignCenter);
}

void VideoReplayWidget::updatePageBar()
{
    m_pageLab->setText(QStringLiteral("第 %1/%2 页（共 %3 条）")
                           .arg(m_currentPage)
                           .arg(m_totalPages)
                           .arg(m_totalCount));
    m_prevPageBtn->setEnabled(m_currentPage > 1);
    m_nextPageBtn->setEnabled(m_currentPage < m_totalPages);
}

void VideoReplayWidget::onRecordClicked(QListWidgetItem* item)
{
    if (item == nullptr) {
        return;
    }

    // 占位提示项没有 UserRole，不播放
    auto data = item->data(Qt::UserRole);
    if (!data.isValid()) {
        return;
    }

    m_controller->openRecord(data.value<VideoRecord>());
}

void VideoReplayWidget::onRecordDoubleClicked(QListWidgetItem* item)
{
    if (item == nullptr) {
        return;
    }

    // 占位提示项没有 UserRole，双击不播放
    auto data = item->data(Qt::UserRole);
    if (!data.isValid()) {
        return;
    }

    const VideoRecord record = data.value<VideoRecord>();

    // Qt 的双击必定先发过一次 itemClicked（qabstractitemview.cpp 里
    // releaseFromDoubleClick 只挡掉第二次 release 的 clicked），
    // 所以此刻这条录像通常已经打开并停在首帧 —— 直接起播，不重开文件。
    // 若打开失败过（currentVideoId 不匹配），退回完整打开 + 自动播放。
    if (m_controller->currentVideoId() == record.videoId) {
        m_controller->startPlayback();
    } else {
        m_controller->openRecord(record, true);
    }
}

void VideoReplayWidget::onCaptureClicked()
{
    // 无画面时按钮本应禁用，这里再挡一次，防止状态不同步时点到
    if (!m_controller->hasFrame()) {
        QMessageBox::information(this, "无法截取", "当前没有可截取的画面，请先选择录像并播放");
        return;
    }

    // 默认落在 <存储根>/pictures/手动，两个回看页一致；
    // 异常自动截图属后续模块，不走这条路径
    CaptureDialog dialog(m_controller->defaultCaptureName(), m_controller->defaultCaptureDir(),
                         this);

    // 保存失败不关对话框：错误回填到框内，用户改个名就能重试（需求 3.5.3）
    connect(&dialog, &CaptureDialog::captureConfirmed, &dialog, [this, &dialog] {
        dialog.setBusy(true);

        QString error;
        if (!m_controller->captureCurrentFrame(dialog.targetFilePath(), &error)) {
            dialog.showError(error);
            return;
        }
        dialog.done(QDialog::Accepted);
    });

    if (dialog.exec() == QDialog::Accepted) {
        QMessageBox::information(this, "截取成功", "截图已保存");
    }
}

void VideoReplayWidget::initPlaybackConnect(VideoPanel* videoPanel)
{
    if (videoPanel == nullptr) {
        qWarning() << "回看页面缺少画面控件，跳过播放信号连接";
        return;
    }
    m_videoPanel = videoPanel;

    connect(m_fileList, &QListWidget::itemClicked, this, &VideoReplayWidget::onRecordClicked);
    connect(m_fileList, &QListWidget::itemDoubleClicked, this,
            &VideoReplayWidget::onRecordDoubleClicked);

    // View → Controller：只传用户动作，播放状态全部由 controller 维护
    connect(m_videoPanel, &VideoPanel::playPauseClicked, m_controller,
            &PlaybackController::togglePlay);
    connect(m_videoPanel, &VideoPanel::sliderPressed, m_controller, &PlaybackController::beginSeek);
    connect(m_videoPanel, &VideoPanel::sliderMoved, m_controller, &PlaybackController::previewSeek);
    connect(m_videoPanel, &VideoPanel::sliderReleased, this,
            [this] { m_controller->endSeek(m_videoPanel->progress()); });
    connect(m_videoPanel, &VideoPanel::speedChanged, m_controller, &PlaybackController::setSpeed);
    // 截取两个回看页行为一致，统一在这里接线，子类无需关心
    connect(m_videoPanel, &VideoPanel::captureClicked, this,
            &VideoReplayWidget::onCaptureClicked);

    // Controller → View：画面、进度、按钮状态
    connect(m_controller, &PlaybackController::frameReady, m_videoPanel, &VideoPanel::setFrame);
    connect(m_controller, &PlaybackController::positionChanged, m_videoPanel,
            &VideoPanel::setPosition);
    connect(m_controller, &PlaybackController::playingChanged, m_videoPanel,
            &VideoPanel::setPlaying);
    connect(m_controller, &PlaybackController::speedReset, this,
            [this] { m_videoPanel->setSpeedIndex(0); });
    connect(m_controller, &PlaybackController::videoOpened, this,
            [this](const QString& tittle, int totalMs) {
                m_videoPanel->setPlaybackEnabled(true);
                m_videoPanel->setProgressRange(totalMs);
                m_videoPanel->setPlaying(false);
                // 「暂停或播放中均可截取」：录像一打开就有首帧，按钮即可用
                m_videoPanel->setCaptureEnabled(true);
                m_videoPanel->setVideoText(QStringLiteral("已选择：%1\n点击播放开始").arg(tittle));
            });
    connect(m_controller, &PlaybackController::playbackError, this, [this](const QString& message) {
        m_videoPanel->setPlaying(false);
        m_videoPanel->setPlaybackEnabled(false);
        m_videoPanel->setCaptureEnabled(false);
        m_videoPanel->setVideoText(message);
        m_videoPanel->setPosition(0, 0);
    });
    m_videoPanel->setCaptureEnabled(false);
}

QListWidgetItem* VideoReplayWidget::findRecordItem(const VideoRecord& record)
{
    // 目标记录不一定在第 1 页：从第 1 页逐页查到为止。上限取 m_totalPages
    // （每次 query 后更新），命中即停，找不到时也会在最后一页结束，不会死循环
    for (int page = 1; page <= m_totalPages; ++page) {
        query(page);
        for (int i = 0; i < m_fileList->count(); ++i) {
            QListWidgetItem* item = m_fileList->item(i);
            const QVariant data   = item->data(Qt::UserRole);
            // 占位提示项（空结果、查询失败）没有 UserRole，跳过
            if (data.isValid() && data.value<VideoRecord>().videoId == record.videoId) {
                return item;
            }
        }
    }
    return nullptr;
}

bool VideoReplayWidget::locateVideoByShot(const QString& videoPath, const QDateTime& shotTime,
                                          QString* error)
{
    if (m_controller == nullptr || m_filterPanel == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("回看功能未初始化");
        }
        return false;
    }

    // 空路径不必查库；对外统一报「关联录像不存在」，
    // 与 findByPath 未命中的提示保持一致（需求 3.5.4）
    if (videoPath.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("关联录像不存在");
        }
        return false;
    }

    VideoRecord record;
    if (!VideoRepository::findByPath(videoPath, &record, error)) {
        return false; // error 已是「关联录像不存在」或数据库错误
    }

    // 静默切筛选：逐个触发 filterChanged 会连续查询，每次都把列表刷回第 1 页
    m_filterPanel->setConditionSilently(record.createTime.date(), QTime(0, 0), QTime(23, 59),
                                        record.channelId);

    // 目标记录不一定在第 1 页，交给 findRecordItem 逐页查找
    QListWidgetItem* target = findRecordItem(record);
    if (target == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("关联录像不存在");
        }
        return false;
    }

    m_fileList->setCurrentItem(target);
    target->setSelected(true);

    // 异常截图本来就在本页：切到「视频预览」标签即可，不跨页跳转
    if (m_tabWidget != nullptr) {
        m_tabWidget->setCurrentWidget(m_videoPanel);
    }

    m_controller->openRecord(record);

    // 拍摄时间 - 录像起始时间 = 目标位置；负值（时钟回拨或拍摄早于录像）按 0 处理
    const qint64 durationMs = static_cast<qint64>(record.durationSec) * 1000;
    qint64 offsetMs         = qMax<qint64>(0, record.createTime.msecsTo(shotTime));
    if (durationMs > 0 && offsetMs > durationMs - 1000) {
        // 直接夹到末尾会被 seek 到最后一帧，看起来像没定位；提前 1 秒留出可辨认画面
        offsetMs = qMax<qint64>(0, durationMs - 1000);
    }
    m_controller->endSeek(static_cast<int>(offsetMs));
    return true;
}

bool VideoReplayWidget::locateImageByEvent(qint64 eventId, const QDateTime& triggerTime,
                                           int channelId, QString* error)
{
    if (m_photoPage == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("图片功能未初始化");
        }
        return false;
    }

    // 异常图片本来就在本页：先切到「图片预览」标签，再在网格里定位
    if (m_tabWidget != nullptr) {
        m_tabWidget->setCurrentWidget(m_photoPage);
    }
    return m_photoPage->locateEvent(eventId, triggerTime, channelId, error);
}

void VideoReplayWidget::onViewVideoRequested(const ImageRecord& record)
{
    // 手动截图没有关联事件；按钮本就置灰，这里再挡一次防止状态不同步
    if (record.imageType != 1) {
        return;
    }

    QString error;
    if (!locateVideoByShot(record.videoPath, record.createTime, &error)) {
        // 失败时页面停在回看页，筛选可能已切到该录像所在日期，用户可自行重选
        QMessageBox::information(this, QStringLiteral("无法定位"), error);
    }
}
