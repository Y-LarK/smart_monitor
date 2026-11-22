#include "photogallerywidget.h"
#include "../controller/imagecontroller.h"
#include "../model/photopaging.h"
#include "../util/exporthelper.h"
#include "../util/filterpanel.h"
#include "../util/usbdetector.h"
#include "photoviewerwidget.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QCoreApplication>
#include <QEvent>
#include <QFileDialog>
#include <QGridLayout>
#include <QImage>
#include <QImageReader>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPixmap>
#include <QProgressDialog>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSize>
#include <QStringList>
#include <QStyle>
#include <QString>
#include <QWidget>
#include <qlogging.h>

namespace {

/// 缩略图框，与 qss 里 #play_photo_item 的规格一致。
/// 240x180 是按右侧标签页放得下三列三行、同时比 160x120 明显可辨的折中值
const QSize kThumbSize(240, 180);

/**
 * @brief 只解码到缩略图大小
 * @param path 图片绝对路径
 * @return 失败返回空 QPixmap
 * @note 先 setScaledSize 再 read：1080p 原图不必整张解码进内存再缩放，
 *       9 张一起读时这是内存与耗时的主要差别。
 */
QPixmap loadThumbnail(const QString& path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true); // 部分手机/相机照片带 EXIF 方向

    const QSize original = reader.size();
    QImage image;
    if (original.isValid()) {
        reader.setScaledSize(original.scaled(kThumbSize, Qt::KeepAspectRatio));
        image = reader.read();
    } else {
        // 极少见格式拿不到尺寸，只能整张读出后自己缩，兜底路径
        QImage full(path);
        image = full.isNull() ? QImage()
                              : full.scaled(kThumbSize, Qt::KeepAspectRatio,
                                            Qt::SmoothTransformation);
    }

    if (image.isNull()) {
        return QPixmap();
    }
    return QPixmap::fromImage(image);
}

/// 导出结果文案：全成功只报数量，有失败则逐行列出文件名便于补导
QString exportSummary(const ExportReport& report)
{
    if (report.failedFiles.isEmpty()) {
        return QStringLiteral("导出完成：成功 %1 张").arg(report.successCount);
    }
    return QStringLiteral("导出完成：成功 %1 张，失败 %2 张\n%3")
        .arg(report.successCount)
        .arg(report.failedFiles.size())
        .arg(report.failedFiles.join(QStringLiteral("\n")));
}

/**
 * @brief 用窗口模态进度条执行批量导出
 * @note exportFiles 没有中断接口，因此不提供取消按钮，避免「点了取消但文件
 *       仍在复制」的假象；回调里 processEvents 只为让进度条能重绘。
 */
ExportReport exportWithProgress(QWidget* parent, const QStringList& paths,
                                const QString& targetDir)
{
    QProgressDialog progress(QStringLiteral("正在导出图片…"), QString(), 0,
                             static_cast<int>(paths.size()), parent);
    progress.setWindowTitle(QStringLiteral("导出"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setCancelButton(nullptr);
    progress.setMinimumDuration(0);
    progress.setAutoClose(false);
    progress.setValue(0);

    const ExportReport report = exportFiles(paths, targetDir, [&progress](int done, int total) {
        progress.setMaximum(total);
        progress.setValue(done);
        QCoreApplication::processEvents();
    });
    progress.setValue(progress.maximum());
    return report;
}

} // namespace

PhotoGalleryWidget::PhotoGalleryWidget(ImageController* controller, FilterPanel* filterPanel,
                                       int imageType, QWidget* parent)
    : QWidget{parent}, m_controller(controller), m_filterPanel(filterPanel),
      m_imageType(imageType)
{
    // USB 检测先于 UI 创建：工具栏按钮的可用性要读 hasUsb()
    m_usbDetector = new UsbDetector(this);
    setUpUI();
    initConnect();
    m_usbDetector->start();
    // 首次查询交给 showEvent：页面还没显示时查库没有意义
    updateActionButtons();
    updatePageBar();
}

void PhotoGalleryWidget::setUpUI()
{
    auto* mainLayout = new QVBoxLayout(this);

    // 九宫格容器：空结果时整块隐藏，让位给提示文字
    m_gridWidget = new QWidget(this);
    m_gridLayout = new QGridLayout(m_gridWidget);
    m_gridLayout->setContentsMargins(0, 0, 0, 0);
    m_gridLayout->setSpacing(8);

    for (int i = 0; i < kCellCount; ++i) {
        auto* cell       = new QWidget(m_gridWidget);
        auto* cellLayout = new QVBoxLayout(cell);
        cellLayout->setContentsMargins(0, 0, 0, 0);
        cellLayout->setSpacing(4);

        m_thumbs[i] = new QLabel(cell);
        m_thumbs[i]->setObjectName("play_photo_item");
        m_thumbs[i]->setFixedSize(kThumbSize);
        m_thumbs[i]->setAlignment(Qt::AlignCenter);
        m_thumbs[i]->installEventFilter(this);

        m_names[i] = new QLabel(cell);
        m_names[i]->setObjectName("play_photo_name");
        m_names[i]->setAlignment(Qt::AlignCenter);
        m_names[i]->setWordWrap(false);
        // 不固定宽度：文件名完整显示，网格列宽由最长文件名决定；
        // 之前按 160px 截断会丢掉时间戳尾部，反而看不出是哪一张

        cellLayout->addWidget(m_thumbs[i], 0, Qt::AlignHCenter);
        // 与缩略图同为固定 160 宽，必须同样水平居中：
        // 否则网格列被拉宽时文件名会落在 cell 最左侧、与图片错位
        cellLayout->addWidget(m_names[i], 0, Qt::AlignHCenter);

        // 勾选行放在文件名下方、靠左：与缩略图同属 cell 布局，
        // 作为独立控件接收点击，不会触发缩略图的事件过滤器进入大图。
        // 初始隐藏：空白格在 renderRecords 之前不应出现勾选框。
        auto* checkRow = new QHBoxLayout;
        checkRow->setContentsMargins(0, 0, 0, 0);
        m_checks[i] = new QCheckBox(cell);
        m_checks[i]->setObjectName("photo_check");
        m_checks[i]->setVisible(false);
        checkRow->addWidget(m_checks[i]);
        checkRow->addStretch(1);
        cellLayout->addLayout(checkRow);

        m_gridLayout->addWidget(cell, i / 3, i % 3);
    }
    mainLayout->addWidget(m_gridWidget, 1);

    m_messageLab = new QLabel(this);
    m_messageLab->setAlignment(Qt::AlignCenter);
    m_messageLab->setVisible(false);
    mainLayout->addWidget(m_messageLab, 1);

    // 操作栏：删除/导出，右侧留空；可用性统一由 updateActionButtons() 计算
    auto* actionBar = new QHBoxLayout;
    m_deleteBtn     = new QPushButton(QStringLiteral("删除"));
    m_exportBtn     = new QPushButton(QStringLiteral("导出"));
    actionBar->addWidget(m_deleteBtn);
    actionBar->addWidget(m_exportBtn);
    actionBar->addStretch(1);
    mainLayout->addLayout(actionBar);

    // 分页，样式与录像列表一致
    auto* pageBar   = new QHBoxLayout;
    m_prevPageBtn   = new QPushButton(QStringLiteral("上一页"));
    m_nextPageBtn   = new QPushButton(QStringLiteral("下一页"));
    m_pageLab       = new QLabel;
    m_pageLab->setAlignment(Qt::AlignCenter);
    pageBar->addWidget(m_prevPageBtn);
    pageBar->addWidget(m_pageLab, 1);
    pageBar->addWidget(m_nextPageBtn);
    mainLayout->addLayout(pageBar);
}

void PhotoGalleryWidget::initConnect()
{
    connect(m_prevPageBtn, &QPushButton::clicked, this, &PhotoGalleryWidget::onPrevPageClicked);
    connect(m_nextPageBtn, &QPushButton::clicked, this, &PhotoGalleryWidget::onNextPageClicked);
    connect(m_deleteBtn, &QPushButton::clicked, this, &PhotoGalleryWidget::onDeleteClicked);
    connect(m_exportBtn, &QPushButton::clicked, this, &PhotoGalleryWidget::onExportClicked);

    for (int i = 0; i < kCellCount; ++i) {
        connect(m_checks[i], &QCheckBox::toggled, this,
                [this, i](bool checked) { onCheckToggled(i, checked); });
    }

    if (m_usbDetector != nullptr) {
        // 插拔只改变导出按钮可用性，不需要重建网格
        connect(m_usbDetector, &UsbDetector::usbChanged, this,
                [this](bool, const QStringList&) { updateActionButtons(); });
    }

    if (m_filterPanel != nullptr) {
        connect(m_filterPanel, &FilterPanel::filterChanged, this,
                &PhotoGalleryWidget::onFilterChanged);
    }
}

void PhotoGalleryWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    // 登录/登出没有通知信号，切回本页时按当前登录态刷新按钮
    updateActionButtons();
    // 切回「图片预览」标签时按当前筛选重查；页码保留，
    // 总数变化导致的越界由 query() 内部夹取后重查
    query(m_currentPage);
}

bool PhotoGalleryWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonRelease) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            for (int i = 0; i < kCellCount; ++i) {
                // 空白格没有记录，点击不响应
                if (watched == m_thumbs[i] && i < m_records.size()) {
                    openViewer(i);
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

ImageQuery PhotoGalleryWidget::currentQuery() const
{
    ImageQuery filter;
    filter.date      = m_filterPanel->date();
    filter.startTime = m_filterPanel->startTime();
    filter.endTime   = m_filterPanel->endTime();
    filter.channelId = m_filterPanel->channel();
    // 本页只看一类图片：普通回看=手动截图，侦测回看=异常截图
    filter.imageType = m_imageType;
    return filter;
}

bool PhotoGalleryWidget::query(int page)
{
    m_lastQueryError.clear();
    // 翻页/重查后本页记录整体替换，旧勾选不再对应任何可见图片
    clearChecks();
    updateActionButtons();

    // controller 为空说明主程序没装配图片模块：显示提示而不是空指针崩溃
    if (m_controller == nullptr || m_filterPanel == nullptr) {
        m_records.clear();
        m_totalCount  = 0;
        m_totalPages  = 1;
        m_currentPage = 1;
        m_selectedIndex = -1;
        renderRecords();
        updatePageBar();
        m_lastQueryError = QStringLiteral("图片功能未初始化");
        showMessage(m_lastQueryError);
        return false;
    }

    QList<ImageRecord> records;
    int total = 0;
    QString error;
    if (!m_controller->query(currentQuery(), page, &records, &total, &error)) {
        m_records.clear();
        m_totalCount    = 0;
        m_totalPages    = 1;
        m_currentPage   = 1;
        m_selectedIndex = -1;
        renderRecords();
        updatePageBar();
        // 保留原始失败原因：定位流程不能把它错报成「关联图片不存在」
        m_lastQueryError = error;
        showMessage(QStringLiteral("查询失败：%1").arg(error));
        return false;
    }

    m_totalCount = total;
    m_totalPages = PhotoPaging::totalPages(total);
    m_currentPage = PhotoPaging::clampPage(page, m_totalPages);

    // 图片被删除等情况下页码可能越界，用夹取后的页码重查一次，避免停在空页
    if (m_currentPage != page) {
        return query(m_currentPage);
    }

    m_records = records;
    if (m_selectedIndex >= m_records.size()) {
        m_selectedIndex = -1;
    }
    renderRecords();
    updatePageBar();

    if (m_records.isEmpty()) {
        showMessage(QStringLiteral("当前条件下没有图片"));
    } else {
        hideMessage();
    }
    return true;
}

bool PhotoGalleryWidget::locateEvent(qint64 eventId, const QDateTime& triggerTime, int channelId,
                                     QString* error)
{
    if (eventId <= 0 || !triggerTime.isValid()) {
        if (error != nullptr) {
            *error = QStringLiteral("关联图片参数无效");
        }
        return false;
    }

    if (m_controller == nullptr || m_filterPanel == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("图片功能未初始化");
        }
        return false;
    }

    // 定位要改筛选，先存一份原值：失败时恢复，
    // 否则用户点一次「查看关联图片」失败后，自己的筛选被悄悄改掉
    const QDate oldDate  = m_filterPanel->date();
    const QTime oldStart = m_filterPanel->startTime();
    const QTime oldEnd   = m_filterPanel->endTime();
    const int oldChannel = m_filterPanel->channel();
    const int oldPage    = m_currentPage;

    const auto restoreCondition = [&] {
        m_filterPanel->setConditionSilently(oldDate, oldStart, oldEnd, oldChannel);
        query(oldPage);
    };

    // 三张截图在触发后约 0~2 秒；前后各留一分钟余量覆盖跨分钟边界，
    // 若因此跨到前一天/后一天，就退回当天全天，保证能查到而不是漏掉
    const QDateTime startDt = triggerTime.addSecs(-60);
    const QDateTime endDt   = triggerTime.addSecs(180);
    const QDate date        = triggerTime.date();
    const QTime start       = (startDt.date() == date) ? startDt.time() : QTime(0, 0);
    const QTime end         = (endDt.date() == date) ? endDt.time() : QTime(23, 59);

    // 静默切筛选：逐个触发 filterChanged 会连续查询，每次都把列表刷回第 1 页
    m_filterPanel->setConditionSilently(date, start, end, channelId);

    // 目标图片不一定在第 1 页，逐页查到为止；上限取每次 query 后更新的总页数
    int page = 1;
    while (true) {
        if (!query(page)) {
            // 查询失败原样透传，不能说成「关联图片不存在」
            if (error != nullptr) {
                *error = m_lastQueryError.isEmpty() ? QStringLiteral("关联图片查询失败")
                                                    : m_lastQueryError;
            }
            restoreCondition();
            return false;
        }
        for (int i = 0; i < m_records.size(); ++i) {
            if (m_records.at(i).eventId != eventId) {
                continue;
            }
            m_selectedIndex = i;
            setSelectedCell(i);
            openViewer(i);
            return true;
        }
        if (page >= m_totalPages) {
            break;
        }
        ++page;
    }

    if (error != nullptr) {
        *error = QStringLiteral("关联图片不存在");
    }
    restoreCondition();
    return false;
}

void PhotoGalleryWidget::renderRecords()
{
    const int count = static_cast<int>(m_records.size());

    for (int i = 0; i < kCellCount; ++i) {
        // 先彻底复位：上一次的图、省略后的名字、高亮、可点击光标都可能残留
        m_thumbs[i]->clear();
        m_thumbs[i]->setCursor(Qt::ArrowCursor);
        m_thumbs[i]->setToolTip(QString());
        m_names[i]->clear();
        m_names[i]->setToolTip(QString());
        if (m_thumbs[i]->property("selected").toBool()) {
            m_thumbs[i]->setProperty("selected", false);
            // 动态属性变化不会自动重算样式，必须手动 polish
            m_thumbs[i]->style()->unpolish(m_thumbs[i]);
            m_thumbs[i]->style()->polish(m_thumbs[i]);
        }

        // 空白格隐藏勾选框；有记录的格子按 imageId 回填勾选态。
        // blocker 必不可少：setChecked 会发 toggled，不能让它改写 m_checkedIds。
        m_checks[i]->setVisible(i < count);
        if (i >= count) {
            continue;
        }
        [[maybe_unused]] const QSignalBlocker blocker(m_checks[i]);
        m_checks[i]->setChecked(m_checkedIds.contains(m_records.at(i).imageId));

        const ImageRecord& record = m_records.at(i);
        const QPixmap thumb       = loadThumbnail(record.imagePath);
        if (thumb.isNull()) {
            // 文件缺失只影响本格，其余格照常显示
            m_thumbs[i]->setText(QStringLiteral("图片缺失"));
        } else {
            m_thumbs[i]->setPixmap(thumb);
        }

        // 完整显示文件名：命名规则里时间戳与序号都在尾部，截断后无法区分同一秒的多张图
        m_names[i]->setText(record.imageName);
        m_names[i]->setToolTip(record.imageName);
        m_thumbs[i]->setToolTip(QStringLiteral("%1\n拍摄时间：%2")
                                    .arg(record.imageName)
                                    .arg(record.createTime.toString(
                                        QStringLiteral("yyyy-MM-dd HH:mm:ss"))));
        m_thumbs[i]->setCursor(Qt::PointingHandCursor);
    }
}

void PhotoGalleryWidget::updatePageBar()
{
    m_pageLab->setText(QStringLiteral("第 %1/%2 页（共 %3 条）")
                           .arg(m_currentPage)
                           .arg(m_totalPages)
                           .arg(m_totalCount));
    m_prevPageBtn->setEnabled(m_currentPage > 1);
    m_nextPageBtn->setEnabled(m_currentPage < m_totalPages);
}

void PhotoGalleryWidget::showMessage(const QString& text)
{
    m_messageLab->setText(text);
    m_messageLab->setVisible(true);
    m_gridWidget->setVisible(false);
}

void PhotoGalleryWidget::hideMessage()
{
    m_messageLab->setVisible(false);
    m_gridWidget->setVisible(true);
}

void PhotoGalleryWidget::openViewer(int index)
{
    if (index < 0 || index >= m_records.size()) {
        return;
    }

    m_selectedIndex = index;

    // 栈上创建 + exec()：大图是模态的，关闭即析构；
    // 浏览过程中本控件的页码、记录与高亮都跟着更新
    PhotoViewerWidget viewer(this);
    connect(&viewer, &PhotoViewerWidget::previousRequested, this,
            [this, &viewer] { goPrev(&viewer); });
    connect(&viewer, &PhotoViewerWidget::nextRequested, this,
            [this, &viewer] { goNext(&viewer); });
    // 大图内可以跨页翻动，m_records 会被整页替换，所以不捕获索引值，
    // 而是在点击时按当时的 m_selectedIndex 取记录副本，保证定位的就是屏幕上这张图
    connect(&viewer, &PhotoViewerWidget::viewVideoRequested, this, [this, &viewer] {
        // 先收起模态大图：定位会切换标签或弹出提示，停在对话框上用户看不到效果
        viewer.accept();
        if (m_selectedIndex >= 0 && m_selectedIndex < m_records.size()) {
            emit viewVideoRequested(m_records.at(m_selectedIndex));
        }
    });

    syncViewer(&viewer);
    viewer.exec();

    // 关闭后停在当前浏览的页，并保持当前图片高亮
    setSelectedCell(m_selectedIndex);
}

void PhotoGalleryWidget::goPrev(PhotoViewerWidget* viewer)
{
    if (m_selectedIndex > 0) {
        --m_selectedIndex;
    } else if (m_currentPage > 1) {
        // 跨页：上一页查询后从最后一张开始，页码同步更新
        query(m_currentPage - 1);
        if (m_records.isEmpty()) {
            viewer->showEndHint(false);
            return;
        }
        m_selectedIndex = static_cast<int>(m_records.size()) - 1;
    } else {
        viewer->showEndHint(false); // 已经是第一张
        return;
    }
    syncViewer(viewer);
}

void PhotoGalleryWidget::goNext(PhotoViewerWidget* viewer)
{
    if (m_selectedIndex + 1 < m_records.size()) {
        ++m_selectedIndex;
    } else if (m_currentPage < m_totalPages) {
        // 跨页：下一页查询后从第一张开始，页码同步更新
        query(m_currentPage + 1);
        if (m_records.isEmpty()) {
            viewer->showEndHint(true);
            return;
        }
        m_selectedIndex = 0;
    } else {
        viewer->showEndHint(true); // 已经是最后一张
        return;
    }
    syncViewer(viewer);
}

void PhotoGalleryWidget::syncViewer(PhotoViewerWidget* viewer)
{
    if (viewer == nullptr || m_selectedIndex < 0 || m_selectedIndex >= m_records.size()) {
        return;
    }

    // 每次换图都走 setImage：缩放与位移随之一并重置
    viewer->setImage(m_records.at(m_selectedIndex));
    viewer->setNavigationEnabled(hasPrevImage(), hasNextImage());
    setSelectedCell(m_selectedIndex);
}

void PhotoGalleryWidget::setSelectedCell(int index)
{
    for (int i = 0; i < kCellCount; ++i) {
        const bool selected = (i == index && i < m_records.size());
        if (m_thumbs[i]->property("selected").toBool() == selected) {
            continue;
        }
        // 动态属性 + qss 高亮：不临时改样式表，普通/选中两套外观都由 qss 管
        m_thumbs[i]->setProperty("selected", selected);
        m_thumbs[i]->style()->unpolish(m_thumbs[i]);
        m_thumbs[i]->style()->polish(m_thumbs[i]);
    }
}

bool PhotoGalleryWidget::hasPrevImage() const
{
    return m_selectedIndex > 0 || m_currentPage > 1;
}

bool PhotoGalleryWidget::hasNextImage() const
{
    return m_selectedIndex + 1 < m_records.size() || m_currentPage < m_totalPages;
}

void PhotoGalleryWidget::onFilterChanged()
{
    // 筛选变化回到第 1 页；沿用录像列表的约定
    m_selectedIndex = -1;
    query(1);
}

void PhotoGalleryWidget::onPrevPageClicked()
{
    if (m_currentPage > 1) {
        m_selectedIndex = -1;
        query(m_currentPage - 1);
    }
}

void PhotoGalleryWidget::onNextPageClicked()
{
    if (m_currentPage < m_totalPages) {
        m_selectedIndex = -1;
        query(m_currentPage + 1);
    }
}

void PhotoGalleryWidget::onCheckToggled(int index, bool checked)
{
    // 越界说明勾选信号与当前页记录不同步（例如重查正在进行），忽略更安全
    if (index < 0 || index >= m_records.size()) {
        return;
    }

    const qint64 imageId = m_records.at(index).imageId;
    if (checked) {
        m_checkedIds.insert(imageId);
    } else {
        m_checkedIds.remove(imageId);
    }
    updateActionButtons();
}

void PhotoGalleryWidget::clearChecks()
{
    m_checkedIds.clear();
    for (int i = 0; i < kCellCount; ++i) {
        // 程序性清空不应触发 onCheckToggled，否则会把刚清掉的ID又加回去
        [[maybe_unused]] const QSignalBlocker blocker(m_checks[i]);
        m_checks[i]->setChecked(false);
    }
}

QList<ImageRecord> PhotoGalleryWidget::checkedRecords() const
{
    QList<ImageRecord> selected;
    // 按当前页显示顺序收集，删除/导出日志里的文件名顺序与界面一致
    for (const ImageRecord& record : m_records) {
        if (m_checkedIds.contains(record.imageId)) {
            selected << record;
        }
    }
    return selected;
}

void PhotoGalleryWidget::updateActionButtons()
{
    const bool loggedIn     = (m_controller != nullptr) && m_controller->isLoggedIn();
    const bool hasSelection = !m_checkedIds.isEmpty();
    const bool hasUsb       = (m_usbDetector != nullptr) && m_usbDetector->hasUsb();

    m_deleteBtn->setEnabled(loggedIn && hasSelection);
    m_deleteBtn->setToolTip(loggedIn ? QString() : QStringLiteral("请先登录"));

    m_exportBtn->setEnabled(loggedIn && hasSelection && hasUsb);
    if (!loggedIn) {
        m_exportBtn->setToolTip(QStringLiteral("请先登录"));
    } else if (!hasUsb) {
        m_exportBtn->setToolTip(QStringLiteral("未检测到 USB 设备"));
    } else {
        m_exportBtn->setToolTip(QString());
    }
}

void PhotoGalleryWidget::onDeleteClicked()
{
    // 按钮置灰时点不到，这里再兜一层：控制器为空或未登录一律不动作
    if (m_controller == nullptr || !m_controller->isLoggedIn()) {
        return;
    }

    const QList<ImageRecord> selected = checkedRecords();
    if (selected.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先勾选要删除的图片"));
        return;
    }

    // 同一批里只要有一张异常截图，就要按「图片及关联日志」的口径提示
    bool hasAbnormal = false;
    for (const ImageRecord& record : selected) {
        if (record.imageType == 1) {
            hasAbnormal = true;
            break;
        }
    }
    const QString question = hasAbnormal ? QStringLiteral("确定删除该异常图片及关联日志？")
                                         : QStringLiteral("确定删除该图片？");
    if (QMessageBox::question(this, QStringLiteral("确认删除"), question,
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) !=
        QMessageBox::Yes) {
        return;
    }

    QString error;
    if (!m_controller->removeImages(selected, &error)) {
        QMessageBox::warning(this, QStringLiteral("删除失败"), error);
        return;
    }
    // 成功不弹提示；清空勾选后按当前页重查，页码越界由 query() 内部夹取
    query(m_currentPage);
}

void PhotoGalleryWidget::onExportClicked()
{
    if (m_controller == nullptr || !m_controller->isLoggedIn()) {
        return;
    }

    const QList<ImageRecord> selected = checkedRecords();
    if (selected.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先勾选要导出的图片"));
        return;
    }

    // 默认定位到第一个可移动卷；没有可用卷时交给系统默认目录
    const QString defaultDir = m_usbDetector->removableRoots().value(0);
    const QString targetDir  = QFileDialog::getExistingDirectory(
        this, QStringLiteral("选择导出目录"), defaultDir);
    if (targetDir.isEmpty()) {
        return; // 用户取消
    }

    QString error;
    if (!isDirWritable(targetDir, &error)) {
        QMessageBox::warning(this, QStringLiteral("导出失败"), error);
        return;
    }

    QStringList paths;
    paths.reserve(selected.size());
    for (const ImageRecord& record : selected) {
        paths << record.imagePath;
    }

    const ExportReport report = exportWithProgress(this, paths, targetDir);
    QMessageBox::information(this, QStringLiteral("导出完成"), exportSummary(report));

    // 导出的成败在导出报告里已经展示，日志失败不再打扰用户
    m_controller->logAction(QStringLiteral("导出图片 %1 张").arg(report.successCount));
}
