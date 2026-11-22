#ifndef PHOTOVIEWERWIDGET_H
#define PHOTOVIEWERWIDGET_H

#include "../model/imagedto.h"

#include <QDialog>
#include <QString>
#include <qtmetamacros.h>

class QGraphicsPixmapItem;
class QGraphicsScene;
class QGraphicsTextItem;
class QGraphicsView;
class QKeyEvent;
class QLabel;
class QPushButton;
class QResizeEvent;

/**
 * @class PhotoViewerWidget
 * @brief 图片大图预览对话框：滚轮缩放、拖拽平移、左右键切换
 * @note 本类只负责「显示一张图 + 发出切换请求」，不在内部查库或翻页：
 *       上一张/下一张由 PhotoGalleryWidget 结合当前页与总页数决定，
 *       这样页码与九宫格高亮始终和图片页保持一致。
 */
class PhotoViewerWidget : public QDialog
{
    Q_OBJECT
public:
    explicit PhotoViewerWidget(QWidget* parent = nullptr);

    /**
     * @brief 显示一张图片，并重置缩放与位移
     * @param record 图片记录，路径来自 ImageRecord::imagePath
     * @note 1 倍 = 适应窗口；换图一律回到 1 倍并居中
     */
    void setImage(const ImageRecord& record);

    /// 控制「上一张/下一张」按钮可用性；键盘切换不在此限制内，由调用方给边界提示
    void setNavigationEnabled(bool hasPrev, bool hasNext);

    /**
     * @brief 在信息区显示首/尾提示，不弹模态框
     * @param atEnd true=已经是最后一张，false=已经是第一张
     */
    void showEndHint(bool atEnd);

    /**
     * @brief 控制「查看对应视频」按钮可用性
     * @param available 仅异常自动截图（imageType=1）为 true
     * @note 置灰时带 tooltip 说明原因；按钮点击只发信号，不做业务
     */
    void setVideoAvailable(bool available);

signals:
    void previousRequested();
    void nextRequested();
    /// 用户点击「查看对应视频」，定位与提示由回看页负责
    void viewVideoRequested();

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    void setUpUI();
    /// 处理左右键与 Esc；命中返回 true，其余交给基类
    bool handleNavigationKey(QKeyEvent* event);
    /// 重置变换并按「适应窗口」重新定位，同时把倍数归为 1
    void resetZoomToFit();
    /// 相对当前倍数缩放，自动夹到 [0.5, 2.0]，到边界直接忽略
    void applyZoom(double factor);
    /// 刷新文件名/通道/拍摄时间（异常图再加触发时间与关联录像）
    void updateInfo(const ImageRecord& record);
    /// 在画面区居中显示一行文字（加载失败时用）
    void showCanvasMessage(const QString& text);

    QGraphicsScene* m_scene       = nullptr;
    QGraphicsView* m_view         = nullptr;
    QGraphicsPixmapItem* m_pixmap = nullptr;
    QGraphicsTextItem* m_message  = nullptr;

    QLabel* m_nameLab    = nullptr;
    QLabel* m_channelLab = nullptr;
    QLabel* m_timeLab    = nullptr;
    QLabel* m_triggerLab = nullptr;
    QLabel* m_videoLab   = nullptr;
    QLabel* m_hintLab    = nullptr;

    QPushButton* m_prevBtn  = nullptr;
    QPushButton* m_nextBtn  = nullptr;
    QPushButton* m_closeBtn = nullptr;
    QPushButton* m_videoBtn = nullptr; ///< 「查看对应视频」；手动截图置灰

    double m_zoom = 1.0; ///< 相对「适应窗口」的缩放倍数
};

#endif // PHOTOVIEWERWIDGET_H
