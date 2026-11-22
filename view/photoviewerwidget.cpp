#include "photoviewerwidget.h"

#include <QBoxLayout>
#include <QColor>
#include <QFileInfo>
#include <QFont>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QWheelEvent>
#include <QtGlobal>
#include <functional>
#include <utility>

namespace {

/// 缩放上下限，需求 3.5：0.5—2 倍，到边界停止且不报错
constexpr double kMinZoom = 0.5;
constexpr double kMaxZoom = 2.0;
/// 滚轮每格倍率；1.15 让 0.5→2 大约 10 格走完，手感接近常见的看图软件
constexpr double kWheelStep = 1.15;

using ZoomHandler    = std::function<void(double)>;
using KeyHandler     = std::function<bool(QKeyEvent*)>;
using ResizeHandler  = std::function<void()>;

/**
 * @class PhotoCanvas
 * @brief 只做三件事的 QGraphicsView：鼠标锚点缩放、左键拖拽平移、键盘转发
 * @note 缩放与导航的「做不做」判断留在对话框里，这里只把用户动作转成回调：
 *       视图本身不持有业务状态，最多算一个更趁手的输入设备。
 */
class PhotoCanvas : public QGraphicsView
{
public:
    explicit PhotoCanvas(QGraphicsScene* scene, QWidget* parent = nullptr)
        : QGraphicsView(scene, parent)
    {
        // 以鼠标位置为锚点：滚轮缩放时，光标下的像素保持不动
        setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
        setResizeAnchor(QGraphicsView::AnchorViewCenter);
        // 左键拖拽平移；松开后 QGraphicsView 不会回弹，位移自然保持
        setDragMode(QGraphicsView::ScrollHandDrag);
        setAlignment(Qt::AlignCenter);
        setFocusPolicy(Qt::StrongFocus);
        // 平移依然走内部滚动条，但滚动条本身不显示，画面更干净
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setBackgroundBrush(QColor(QStringLiteral("#2C2F36")));
    }

    void setZoomHandler(ZoomHandler handler) { m_zoomHandler = std::move(handler); }
    void setKeyHandler(KeyHandler handler) { m_keyHandler = std::move(handler); }
    void setResizeHandler(ResizeHandler handler) { m_resizeHandler = std::move(handler); }

protected:
    void wheelEvent(QWheelEvent* event) override
    {
        if (!m_zoomHandler || event->angleDelta().y() == 0) {
            event->ignore();
            return;
        }
        // 只取方向：一格一次缩放，触控板的小增量也按一格处理，避免抖动
        m_zoomHandler(event->angleDelta().y() > 0 ? kWheelStep : 1.0 / kWheelStep);
        event->accept();
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        // 左右键必须先于 QGraphicsView 自身的滚动处理，否则会变成挪动画布
        if (m_keyHandler && m_keyHandler(event)) {
            event->accept();
            return;
        }
        QGraphicsView::keyPressEvent(event);
    }

    /**
     * @brief 视口尺寸变化时通知对话框重算「适应窗口」
     * @note 必须在视图层监听：对话框尺寸固定为 960x720 时，show() 不会触发
     *       QDialog::resizeEvent，只有 viewport 的尺寸会在布局后变化。
     *       放在这里才能覆盖「首次打开大图」这个场景。
     */
    void resizeEvent(QResizeEvent* event) override
    {
        QGraphicsView::resizeEvent(event);
        if (m_resizeHandler) {
            m_resizeHandler();
        }
    }

private:
    ZoomHandler m_zoomHandler;
    KeyHandler m_keyHandler;
    ResizeHandler m_resizeHandler;
};

/// 时间统一按秒显示；无效时间不打印 1900 年那种占位值
QString formatTime(const QDateTime& time)
{
    if (!time.isValid()) {
        return QStringLiteral("无");
    }
    return time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

} // namespace

PhotoViewerWidget::PhotoViewerWidget(QWidget* parent) : QDialog{parent}
{
    setUpUI();
}

void PhotoViewerWidget::setUpUI()
{
    setWindowTitle(QStringLiteral("图片预览"));
    resize(960, 720);

    auto* mainLayout = new QVBoxLayout(this);

    // 画面区
    m_scene       = new QGraphicsScene(this);
    auto* canvas  = new PhotoCanvas(m_scene, this);
    m_view        = canvas;
    canvas->setZoomHandler([this](double factor) { applyZoom(factor); });
    // Esc 在对话框层处理；左右键需要在视图层就被截走（见 PhotoCanvas 注释）
    canvas->setKeyHandler([this](QKeyEvent* event) { return handleNavigationKey(event); });
    // 视口尺寸变化时重算适应窗口：首次打开时 setImage 早于 exec()，
    // 那时 viewport 还是初始小尺寸，只有靠这里在布局完成后补一次
    canvas->setResizeHandler([this] {
        if (qFuzzyCompare(m_zoom, 1.0)) {
            resetZoomToFit();
        }
    });
    mainLayout->addWidget(canvas, 1);

    // 信息区
    m_nameLab = new QLabel;
    m_channelLab = new QLabel;
    m_timeLab    = new QLabel;
    m_triggerLab = new QLabel;
    m_videoLab   = new QLabel;

    m_nameLab->setWordWrap(false);
    mainLayout->addWidget(m_nameLab);

    auto* channelRow = new QHBoxLayout;
    channelRow->addWidget(m_channelLab);
    channelRow->addSpacing(24);
    channelRow->addWidget(m_timeLab, 1);
    mainLayout->addLayout(channelRow);

    auto* abnormalRow = new QHBoxLayout;
    abnormalRow->addWidget(m_triggerLab);
    abnormalRow->addSpacing(24);
    abnormalRow->addWidget(m_videoLab, 1);
    mainLayout->addLayout(abnormalRow);
    // 手动截图没有关联事件，默认隐藏这两项
    m_triggerLab->setVisible(false);
    m_videoLab->setVisible(false);

    m_hintLab = new QLabel;
    // 首/尾提示用强调色，且不弹模态框，不打断浏览
    m_hintLab->setStyleSheet(QStringLiteral("color:#FF9F43;"));
    mainLayout->addWidget(m_hintLab);

    // 底部按钮
    auto* buttonRow = new QHBoxLayout;
    m_prevBtn       = new QPushButton(QStringLiteral("上一张"));
    m_nextBtn       = new QPushButton(QStringLiteral("下一张"));
    m_closeBtn      = new QPushButton(QStringLiteral("关闭"));
    // 关联视频按钮与翻页按钮分开：前者是「跳到另一类内容」，后者留在图片里
    m_videoBtn      = new QPushButton(QStringLiteral("查看对应视频"));
    m_videoBtn->setObjectName(QStringLiteral("photo_view_video"));
    // 默认不可用：首帧信息到达前不知道图片类型，置灰比误点更安全
    m_videoBtn->setEnabled(false);
    m_prevBtn->setEnabled(false);
    m_nextBtn->setEnabled(false);

    buttonRow->addWidget(m_videoBtn);
    buttonRow->addSpacing(24);
    buttonRow->addWidget(m_prevBtn);
    buttonRow->addWidget(m_nextBtn);
    buttonRow->addStretch(1);
    buttonRow->addWidget(m_closeBtn);
    mainLayout->addLayout(buttonRow);

    connect(m_prevBtn, &QPushButton::clicked, this, &PhotoViewerWidget::previousRequested);
    connect(m_nextBtn, &QPushButton::clicked, this, &PhotoViewerWidget::nextRequested);
    connect(m_videoBtn, &QPushButton::clicked, this, &PhotoViewerWidget::viewVideoRequested);
    connect(m_closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    // 打开即把焦点给画面，方向键不必先点一下图
    canvas->setFocus();
}

void PhotoViewerWidget::setImage(const ImageRecord& record)
{
    updateInfo(record);

    // 换图先清空场景：旧 pixmap 与错误文字随之释放，缩放位移也一并归零
    m_scene->clear();
    m_pixmap = nullptr;
    m_message = nullptr;

    QPixmap pixmap;
    if (!record.imagePath.isEmpty()) {
        pixmap.load(record.imagePath);
    }

    if (pixmap.isNull()) {
        // 文件被删除或格式不识别：画面区给出原因，其余信息照常显示
        const QString fileName = record.imageName.isEmpty() ? QFileInfo(record.imagePath).fileName()
                                                            : record.imageName;
        showCanvasMessage(QStringLiteral("图片文件不存在：%1").arg(fileName));
        return;
    }

    m_pixmap = m_scene->addPixmap(pixmap);
    // 放大查看时用平滑插值，避免像素块状锯齿
    m_pixmap->setTransformationMode(Qt::SmoothTransformation);
    m_scene->setSceneRect(m_pixmap->boundingRect());
    resetZoomToFit();
    // fitInView 会按窗口算基准比例，之后滚轮只是在这个基准上乘倍数
    m_view->setFocus();
}

void PhotoViewerWidget::setNavigationEnabled(bool hasPrev, bool hasNext)
{
    m_prevBtn->setEnabled(hasPrev);
    m_nextBtn->setEnabled(hasNext);
}

void PhotoViewerWidget::showEndHint(bool atEnd)
{
    m_hintLab->setText(atEnd ? QStringLiteral("已经是最后一张")
                             : QStringLiteral("已经是第一张"));
}

void PhotoViewerWidget::setVideoAvailable(bool available)
{
    m_videoBtn->setEnabled(available);
    // 置灰时说明原因，避免用户以为按钮坏了
    m_videoBtn->setToolTip(available
                               ? QString()
                               : QStringLiteral("仅异常自动截图可查看关联视频"));
}

void PhotoViewerWidget::keyPressEvent(QKeyEvent* event)
{
    // 焦点落在按钮等子控件时事件到不了 PhotoCanvas，这里兜底
    if (handleNavigationKey(event)) {
        return;
    }
    QDialog::keyPressEvent(event);
}

bool PhotoViewerWidget::handleNavigationKey(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Left:
        emit previousRequested();
        return true;
    case Qt::Key_Right:
        emit nextRequested();
        return true;
    case Qt::Key_Escape:
        reject();
        return true;
    default:
        return false;
    }
}

void PhotoViewerWidget::resetZoomToFit()
{
    m_zoom = 1.0;
    m_view->resetTransform();
    if (m_pixmap != nullptr) {
        // 1 倍 = 适应窗口，后续缩放都是相对这个基准的倍数
        m_view->fitInView(m_pixmap, Qt::KeepAspectRatio);
        m_view->centerOn(m_pixmap);
    } else if (m_message != nullptr) {
        m_view->fitInView(m_message, Qt::KeepAspectRatio);
    }
}

void PhotoViewerWidget::applyZoom(double factor)
{
    // 没有图片（加载失败）时滚轮什么都不做
    if (m_pixmap == nullptr) {
        return;
    }

    // 先夹到边界再比较：这样既能精确停在 0.5 / 2.0，也不会因浮点误差越过界限
    const double target = qBound(kMinZoom, m_zoom * factor, kMaxZoom);
    if (qFuzzyCompare(target, m_zoom)) {
        return; // 已在上/下限，直接忽略，不报错
    }

    const double applied = target / m_zoom;
    m_zoom               = target;
    m_view->scale(applied, applied); // AnchorUnderMouse 让缩放锚在光标处
}

void PhotoViewerWidget::updateInfo(const ImageRecord& record)
{
    m_nameLab->setText(QStringLiteral("文件名：%1").arg(record.imageName));
    m_channelLab->setText(QStringLiteral("通道%1").arg(record.channelId));
    m_timeLab->setText(QStringLiteral("拍摄时间：%1").arg(formatTime(record.createTime)));

    // 只有异常自动截图才有关联事件；手动截图保持这两行隐藏
    const bool isAbnormal = record.imageType == 1;
    m_triggerLab->setVisible(isAbnormal);
    m_videoLab->setVisible(isAbnormal);
    if (isAbnormal) {
        m_triggerLab->setText(QStringLiteral("触发时间：%1").arg(formatTime(record.triggerTime)));
        m_videoLab->setText(QStringLiteral("关联录像：%1").arg(
            record.videoPath.isEmpty() ? QStringLiteral("无") : record.videoPath));
    }
    // 只按图片类型决定按钮可用性：关联录像不存在时也要允许点击，
    // 点了才能按需求提示「关联录像不存在」，提前置灰用户就得不到原因
    setVideoAvailable(isAbnormal);

    // 换图后清掉上一张留下的首/尾提示
    m_hintLab->clear();
}

void PhotoViewerWidget::showCanvasMessage(const QString& text)
{
    m_message = m_scene->addText(text);
    m_message->setDefaultTextColor(QColor(QStringLiteral("#DADCE0")));
    QFont font = m_message->font();
    font.setPointSize(14);
    m_message->setFont(font);
    m_scene->setSceneRect(m_message->boundingRect());
    resetZoomToFit();
}
