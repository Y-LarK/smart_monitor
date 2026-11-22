#include "motionwidget.h"
#include "../controller/playbackcontroller.h"
#include "../util/videopanel.h"
#include "photogallerywidget.h"

MotionWidget::MotionWidget(PlaybackController* controller, ImageController* imageController,
                           QWidget* parent)
    : VideoReplayWidget{controller, imageController, parent}
{
    // 必须在构造完成后才装配右侧：基类构造期间虚表尚未指向本类，
    // 直接调 createPhotoPage() 会触发纯虚调用而终止进程
    buildRightPanel();
    initPlaybackConnect(m_videoPanel);
}

int MotionWidget::videoTypeFilter() const
{
    return 1; ///< 只查移动侦测录制
}

int MotionWidget::photoTypeFilter() const
{
    return 1; ///< 只查异常自动截图
}

PhotoGalleryWidget* MotionWidget::createPhotoPage()
{
    // 与普通回看页共用同一套网格，仅图片类型不同
    return new PhotoGalleryWidget(m_imageController, m_filterPanel, photoTypeFilter());
}
