#include "playbackwidget.h"
#include "../controller/playbackcontroller.h"
#include "photogallerywidget.h"

PlaybackWidget::PlaybackWidget(PlaybackController* controller, ImageController* imageController,
                               QWidget* parent)
    : VideoReplayWidget{controller, imageController, parent}
{
    // 必须在构造完成后才装配右侧：基类构造期间虚表尚未指向本类，
    // 直接调 createPhotoPage() 会触发纯虚调用而终止进程
    buildRightPanel();
    initPlaybackConnect(m_videoPanel);
}

int PlaybackWidget::videoTypeFilter() const
{
    return 0; ///< 只查普通录制
}

int PlaybackWidget::photoTypeFilter() const
{
    return 0; ///< 只查手动截图
}

PhotoGalleryWidget* PlaybackWidget::createPhotoPage()
{
    // 九宫格与分页全部收在 PhotoGalleryWidget：
    // 两个回看页只有图片类型不同，没必要各维护一份网格代码
    return new PhotoGalleryWidget(m_imageController, m_filterPanel, photoTypeFilter());
}
