#ifndef PLAYBACKWIDGET_H
#define PLAYBACKWIDGET_H

#include "videoreplaywidget.h"

#include <QWidget>
#include <qtmetamacros.h>

class PhotoGalleryWidget;

/**
 * @class PlaybackWidget
 * @brief 普通视频回看页：只提供「图片预览」标签页的内容（手动截图九宫格）
 * @note 只检索 video_type = 0 的普通录制，侦测录像由 MotionWidget 负责。
 *       标签页容器、标题、截取功能都在基类，本类不再重复。
 */
class PlaybackWidget : public VideoReplayWidget
{
    Q_OBJECT
public:
    PlaybackWidget(PlaybackController* controller, ImageController* imageController,
                   QWidget* parent = nullptr);

protected:
    int videoTypeFilter() const override;
    /// 普通回看页的图片标签只看手动截图
    int photoTypeFilter() const override;
    /// 返回类型与基类一致（PhotoGalleryWidget*），基类要接它的 viewVideoRequested
    PhotoGalleryWidget* createPhotoPage() override;
};

#endif // PLAYBACKWIDGET_H
