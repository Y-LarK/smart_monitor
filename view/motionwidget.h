#ifndef MOTIONWIDGET_H
#define MOTIONWIDGET_H

#include "videoreplaywidget.h"

#include <QWidget>
#include <qtmetamacros.h>

class PhotoGalleryWidget;

/**
 * @class MotionWidget
 * @brief 移动侦测回看页：图片标签页显示异常自动截图的九宫格
 * @note 检索、分页、选中播放、暂停/倍速/拖动、截取全部复用 VideoReplayWidget，
 *       与普通视频回看的操作方式完全一致（需求 3.4 第 3 条）。
 */
class MotionWidget : public VideoReplayWidget
{
    Q_OBJECT
public:
    MotionWidget(PlaybackController* controller, ImageController* imageController,
                 QWidget* parent = nullptr);

protected:
    int videoTypeFilter() const override;
    /// 移动侦测回看页的图片标签只看异常自动截图
    int photoTypeFilter() const override;
    /// 返回类型与基类一致（PhotoGalleryWidget*），基类要接它的 viewVideoRequested
    PhotoGalleryWidget* createPhotoPage() override;
};

#endif // MOTIONWIDGET_H
