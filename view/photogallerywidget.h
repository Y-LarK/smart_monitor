#ifndef PHOTOGALLERYWIDGET_H
#define PHOTOGALLERYWIDGET_H

#include "../model/imagedto.h"

#include <QDateTime>
#include <QList>
#include <QSet>
#include <QStringList>
#include <QWidget>
#include <qtmetamacros.h>

class FilterPanel;
class ImageController;
class PhotoViewerWidget;
class QCheckBox;
class QGridLayout;
class QLabel;
class QPushButton;
class UsbDetector;

/**
 * @class PhotoGalleryWidget
 * @brief 图片管理页：3×3 缩略图 + 分页 + 大图预览
 * @note 查询条件直接取左侧已有的 FilterPanel（日期/时间/通道），
 *       再叠加构造时传入的图片类型：
 *       普通视频回看页看手动截图（0），移动侦测回看页看异常截图（1）。
 */
class PhotoGalleryWidget : public QWidget
{
    Q_OBJECT
public:
    /**
     * @param controller 图片检索用例，可为空（空时页面显示未初始化而不是崩溃）
     * @param filterPanel 左侧筛选面板，可为空
     * @param imageType 0=手动截图，1=异常自动截图
     */
    PhotoGalleryWidget(ImageController* controller, FilterPanel* filterPanel, int imageType,
                       QWidget* parent = nullptr);

    /**
     * @brief 把筛选收窄到事件触发时段，并定位到该事件的第一张图片
     * @param eventId     abnormal_event.event_id
     * @param triggerTime 事件触发时间
     * @param channelId   触发通道
     * @param error       失败原因，可直接展示
     * @return 找到并打开大图返回 true
     * @note 时间窗取触发前后各留余量，覆盖三张截图约 0~2 秒的拍摄间隔；
     *       跨午夜时退回查询当天全天。图片已被删除时返回 false。
     */
    bool locateEvent(qint64 eventId, const QDateTime& triggerTime, int channelId,
                     QString* error = nullptr);

signals:
    /// 大图里点了「查看对应视频」，转交回看页按录像定位
    void viewVideoRequested(const ImageRecord& record);

protected:
    /// 每次切到「图片预览」标签时按当前筛选刷新
    void showEvent(QShowEvent* event) override;
    /// 缩略图没有 clicked 信号，用事件过滤器接左键
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    static constexpr int kCellCount = 9;

    void setUpUI();
    void initConnect();

    /// 收集筛选条件并叠加本页的图片类型
    ImageQuery currentQuery() const;

    /// 查第 page 页并刷新网格；页码越界时夹取后重查一次
    /// @return 查询成功返回 true；失败时原因留在 m_lastQueryError
    bool query(int page);
    /// 用 m_records 填充九宫格，多于 9 条的不会有（每页固定 9 条）
    void renderRecords();
    void updatePageBar();
    /// 隐藏九宫格并显示一行提示（空结果、未初始化、查询失败共用）
    void showMessage(const QString& text);
    void hideMessage();

    /// 打开大图；大图内的上一张/下一张由本控件驱动
    void openViewer(int index);
    void goPrev(PhotoViewerWidget* viewer);
    void goNext(PhotoViewerWidget* viewer);
    /// 把 m_selectedIndex 对应的记录推给大图，并同步导航按钮与高亮
    void syncViewer(PhotoViewerWidget* viewer);
    /// 高亮当前页内的第 index 格；-1 表示取消全部高亮
    void setSelectedCell(int index);
    bool hasPrevImage() const;
    bool hasNextImage() const;

    void onFilterChanged();
    void onPrevPageClicked();
    void onNextPageClicked();

    /// 勾选变化：按 imageId 记入 m_checkedIds 并重算按钮可用性
    void onCheckToggled(int index, bool checked);
    /// 清空本页勾选（翻页/重查/删除成功后调用）
    void clearChecks();
    /// 按本页记录顺序返回已勾选的记录
    QList<ImageRecord> checkedRecords() const;
    /**
     * @brief 重算「删除」「导出」按钮
     * @note 只在 showEvent 与勾选变化时调用：需求不要求实时监听登录信号，
     *       切页/切标签时的 showEvent 足以覆盖登录、登出后的状态刷新。
     *       导出还要求检测到 USB，无 USB 时置灰并给出 tooltip。
     */
    void updateActionButtons();

    void onDeleteClicked();
    void onExportClicked();

    ImageController* m_controller = nullptr;
    FilterPanel* m_filterPanel    = nullptr;
    const int m_imageType         = 0;

    QWidget* m_gridWidget           = nullptr;
    QGridLayout* m_gridLayout       = nullptr;
    QLabel* m_thumbs[kCellCount]    = {};
    QLabel* m_names[kCellCount]     = {};
    QCheckBox* m_checks[kCellCount] = {};
    QLabel* m_messageLab            = nullptr;
    QPushButton* m_prevPageBtn      = nullptr;
    QPushButton* m_nextPageBtn      = nullptr;
    QPushButton* m_deleteBtn        = nullptr;
    QPushButton* m_exportBtn        = nullptr;
    QLabel* m_pageLab               = nullptr;
    UsbDetector* m_usbDetector      = nullptr; ///< USB 检测，父对象为本控件

    QList<ImageRecord> m_records; ///< 当前页的记录
    QSet<qint64> m_checkedIds;    ///< 当前页已勾选的 imageId，翻页/重查后清空
    QString m_lastQueryError;     ///< 最近一次 query 的失败原因，定位流程要原样透传
    int m_currentPage   = 1;
    int m_totalPages    = 1;
    int m_totalCount    = 0;
    int m_selectedIndex = -1; ///< 当前页内高亮/浏览的格子，-1 表示无
};

#endif // PHOTOGALLERYWIDGET_H
