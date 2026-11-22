#include "logwidget.h"

#include "../controller/logcontroller.h"
#include "../model/logpaging.h"
#include "../util/stylehelper.h"
#include "logdetaildialog.h"

#include <QAbstractItemView>
#include <QBoxLayout>
#include <QButtonGroup>
#include <QDateTime>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QShowEvent>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QWidget>
#include <qlogging.h>

namespace {

/// 勾选列宽，够放一个复选框
constexpr int kCheckColumnWidth = 44;

QString timeText(const QDateTime& time)
{
    return time.isValid() ? time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                          : QStringLiteral("-");
}

QString operatorText(const OperationLogRecord& record)
{
    return record.userName.isEmpty() ? QStringLiteral("用户#%1").arg(record.userId)
                                     : record.userName;
}

QString channelText(const AbnormalLogRecord& record)
{
    return record.channelName.isEmpty() ? QStringLiteral("通道%1").arg(record.channelId)
                                        : record.channelName;
}

/// 第一列复选框；只允许勾选，不可编辑
QTableWidgetItem* makeCheckItem()
{
    auto* item = new QTableWidgetItem;
    item->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    item->setCheckState(Qt::Unchecked);
    return item;
}

/// 只读单元格
QTableWidgetItem* makeTextItem(const QString& text)
{
    auto* item = new QTableWidgetItem(text);
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    return item;
}

} // namespace

LogWidget::LogWidget(LogController* controller, QWidget* parent)
    : QWidget{parent}, m_controller(controller)
{
    setUpUI();
    initConnect();
    if (!StyleHelper::initQSS(":/qss/log.qss", this)) {
        qWarning() << "日志页面 QSS 加载失败";
    }
    // 构造期间不查库：页面还没显示，且此时可能尚未登录
    updatePageBar();
}

void LogWidget::setUpUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 12, 16, 12);
    mainLayout->setSpacing(10);

    // 顶部标签：默认停留在「操作日志」
    auto* tabRow          = new QHBoxLayout;
    m_operationBtn        = new QPushButton(QStringLiteral("操作日志"), this);
    m_abnormalBtn         = new QPushButton(QStringLiteral("异常日志"), this);
    m_kindGroup           = new QButtonGroup(this);
    m_kindGroup->setExclusive(true);
    m_operationBtn->setCheckable(true);
    m_abnormalBtn->setCheckable(true);
    m_operationBtn->setChecked(true);
    m_operationBtn->setMinimumSize(120, 40);
    m_abnormalBtn->setMinimumSize(120, 40);
    m_kindGroup->addButton(m_operationBtn, 0);
    m_kindGroup->addButton(m_abnormalBtn, 1);
    tabRow->addWidget(m_operationBtn);
    tabRow->addWidget(m_abnormalBtn);
    tabRow->addStretch(1);
    mainLayout->addLayout(tabRow);

    // 表格：列结构在 fill*Table 里按类型重建
    m_table = new QTableWidget(0, 5, this);
    m_table->setHorizontalHeaderLabels(
        {QString(), QStringLiteral("日志ID"), QStringLiteral("操作内容"),
         QStringLiteral("操作员"), QStringLiteral("操作时间")});
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    m_table->setColumnWidth(0, kCheckColumnWidth);
    mainLayout->addWidget(m_table, 1);

    m_messageLab = new QLabel(this);
    m_messageLab->setAlignment(Qt::AlignCenter);
    m_messageLab->setVisible(false);
    mainLayout->addWidget(m_messageLab);

    // 操作栏：批量删除 + 分页
    auto* actionRow       = new QHBoxLayout;
    m_batchDeleteBtn      = new QPushButton(QStringLiteral("批量删除"), this);
    m_batchDeleteBtn->setEnabled(false);
    actionRow->addWidget(m_batchDeleteBtn);
    actionRow->addStretch(1);

    m_prevBtn = new QPushButton(QStringLiteral("上一页"), this);
    m_pageLab = new QLabel(this);
    m_pageLab->setAlignment(Qt::AlignCenter);
    m_nextBtn = new QPushButton(QStringLiteral("下一页"), this);
    actionRow->addWidget(m_prevBtn);
    actionRow->addWidget(m_pageLab);
    actionRow->addWidget(m_nextBtn);
    mainLayout->addLayout(actionRow);
}

void LogWidget::initConnect()
{
    connect(m_kindGroup, &QButtonGroup::idClicked, this, &LogWidget::onKindChanged);
    connect(m_prevBtn, &QPushButton::clicked, this, &LogWidget::onPrevPage);
    connect(m_nextBtn, &QPushButton::clicked, this, &LogWidget::onNextPage);
    connect(m_batchDeleteBtn, &QPushButton::clicked, this, &LogWidget::onBatchDelete);
    connect(m_table, &QTableWidget::cellClicked, this, &LogWidget::onCellClicked);
    // 勾选变化只影响按钮可用性，不重新查询
    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (item != nullptr && item->column() == 0) {
            m_batchDeleteBtn->setEnabled(!checkedIds().isEmpty());
        }
    });
}

void LogWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    reload();
}

void LogWidget::onKindChanged(int id)
{
    const bool abnormal = (id == 1);
    if (abnormal == m_showingAbnormal) {
        return;
    }
    m_showingAbnormal = abnormal;
    m_currentPage     = 1;
    reload();
}

void LogWidget::onPrevPage()
{
    if (m_currentPage > 1) {
        --m_currentPage;
        reload();
    }
}

void LogWidget::onNextPage()
{
    if (m_currentPage < m_totalPages) {
        ++m_currentPage;
        reload();
    }
}

void LogWidget::onCellClicked(int row, int column)
{
    // 勾选列只负责选择，不打开详情
    if (column == 0) {
        return;
    }
    openDetail(row);
}

void LogWidget::reload()
{
    m_messageLab->setVisible(false);

    if (m_controller == nullptr) {
        m_operationRecords.clear();
        m_abnormalRecords.clear();
        m_totalCount = 0;
        m_totalPages = 1;
        if (m_showingAbnormal) {
            fillAbnormalTable();
        } else {
            fillOperationTable();
        }
        updatePageBar();
        showMessage(QStringLiteral("日志功能未初始化"));
        return;
    }

    int total   = 0;
    QString error;
    bool ok = false;
    if (m_showingAbnormal) {
        ok = m_controller->queryAbnormal(m_currentPage, &m_abnormalRecords, &total, &error);
    } else {
        ok = m_controller->queryOperation(m_currentPage, &m_operationRecords, &total, &error);
    }

    if (!ok) {
        m_abnormalRecords.clear();
        m_operationRecords.clear();
        m_totalCount  = 0;
        m_totalPages  = 1;
        m_currentPage = 1;
        if (m_showingAbnormal) {
            fillAbnormalTable();
        } else {
            fillOperationTable();
        }
        updatePageBar();
        showMessage(QStringLiteral("查询失败：%1").arg(error));
        return;
    }

    m_totalCount = total;
    m_totalPages = LogPaging::totalPages(total);
    // 删除后末页可能变空，夹取页码后重查一次，避免停在空页
    const int clamped = LogPaging::clampPage(m_currentPage, m_totalPages);
    if (clamped != m_currentPage) {
        m_currentPage = clamped;
        reload();
        return;
    }

    if (m_showingAbnormal) {
        fillAbnormalTable();
    } else {
        fillOperationTable();
    }
    updatePageBar();

    if (m_totalCount == 0) {
        showMessage(m_showingAbnormal ? QStringLiteral("暂无异常日志")
                                      : QStringLiteral("暂无操作日志"));
    }
}

void LogWidget::fillOperationTable()
{
    // 切换类型时列结构不同，统一在这里重建
    m_table->clear();
    m_table->setColumnCount(5);
    m_table->setHorizontalHeaderLabels(
        {QString(), QStringLiteral("日志ID"), QStringLiteral("操作内容"),
         QStringLiteral("操作员"), QStringLiteral("操作时间")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    m_table->setColumnWidth(0, kCheckColumnWidth);

    m_table->setRowCount(static_cast<int>(m_operationRecords.size()));
    for (int row = 0; row < m_operationRecords.size(); ++row) {
        const OperationLogRecord& record = m_operationRecords.at(row);
        m_table->setItem(row, 0, makeCheckItem());
        m_table->setItem(row, 1, makeTextItem(QString::number(record.logId)));
        m_table->setItem(row, 2, makeTextItem(record.action));
        m_table->setItem(row, 3, makeTextItem(operatorText(record)));
        m_table->setItem(row, 4, makeTextItem(timeText(record.createTime)));
    }

    m_batchDeleteBtn->setEnabled(false);
}

void LogWidget::fillAbnormalTable()
{
    m_table->clear();
    m_table->setColumnCount(7);
    m_table->setHorizontalHeaderLabels(
        {QString(), QStringLiteral("事件ID"), QStringLiteral("触发时间"),
         QStringLiteral("通道"), QStringLiteral("事件类型"),
         QStringLiteral("关联图片数"), QStringLiteral("视频路径")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    m_table->setColumnWidth(0, kCheckColumnWidth);

    m_table->setRowCount(static_cast<int>(m_abnormalRecords.size()));
    for (int row = 0; row < m_abnormalRecords.size(); ++row) {
        const AbnormalLogRecord& record = m_abnormalRecords.at(row);
        m_table->setItem(row, 0, makeCheckItem());
        m_table->setItem(row, 1, makeTextItem(QString::number(record.eventId)));
        m_table->setItem(row, 2, makeTextItem(timeText(record.triggerTime)));
        m_table->setItem(row, 3, makeTextItem(channelText(record)));
        m_table->setItem(row, 4, makeTextItem(eventTypeText(record.eventType)));
        m_table->setItem(row, 5, makeTextItem(QString::number(record.imageCount)));
        m_table->setItem(row, 6,
                         makeTextItem(record.videoPath.isEmpty() ? QStringLiteral("无")
                                                                 : record.videoPath));
    }

    m_batchDeleteBtn->setEnabled(false);
}

void LogWidget::updatePageBar()
{
    m_pageLab->setText(QStringLiteral("第 %1 / %2 页（共 %3 条）")
                           .arg(m_currentPage)
                           .arg(m_totalPages)
                           .arg(m_totalCount));
    m_prevBtn->setEnabled(m_currentPage > 1);
    m_nextBtn->setEnabled(m_currentPage < m_totalPages);
}

void LogWidget::showMessage(const QString& text)
{
    m_messageLab->setText(text);
    m_messageLab->setVisible(true);
}

void LogWidget::openDetail(int row)
{
    // 弹窗内的动作只做记录，等 exec() 返回后再执行：
    // 若在弹窗的信号槽里直接跳转，会在大图/回看页的模态循环里再套一层，
    // 且最终可能在 cellClicked 的调用栈里清空并重建表格
    int action = 0; ///< 0=关闭 1=查看图片 2=查看视频 3=删除

    if (m_showingAbnormal) {
        if (row < 0 || row >= m_abnormalRecords.size()) {
            return;
        }
        // 取记录副本而不是只记行号：删除后行号会失效
        const AbnormalLogRecord record = m_abnormalRecords.at(row);
        LogDetailDialog dialog(record, this);
        connect(&dialog, &LogDetailDialog::viewImagesRequested, this, [&action] { action = 1; });
        connect(&dialog, &LogDetailDialog::viewVideoRequested, this, [&action] { action = 2; });
        connect(&dialog, &LogDetailDialog::deleteRequested, this, [&action] { action = 3; });
        dialog.exec();

        switch (action) {
        case 1:
            emit viewImagesRequested(record.eventId, record.triggerTime, record.channelId);
            break;
        case 2:
            emit viewVideoRequested(record.videoPath, record.triggerTime);
            break;
        case 3:
            onDeleteAbnormal(record.eventId);
            break;
        default:
            break;
        }
        return;
    }

    if (row < 0 || row >= m_operationRecords.size()) {
        return;
    }
    const OperationLogRecord record = m_operationRecords.at(row);
    LogDetailDialog dialog(record, this);
    connect(&dialog, &LogDetailDialog::deleteRequested, this, [&action] { action = 3; });
    dialog.exec();

    if (action == 3) {
        onDeleteOperation(record.logId);
    }
}

void LogWidget::onDeleteOperation(qint64 logId)
{
    if (m_controller == nullptr) {
        return;
    }

    const QMessageBox::StandardButton ret =
        QMessageBox::question(this, QStringLiteral("确认删除"),
                              QStringLiteral("确定删除该条日志？删除后不可恢复。"),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes) {
        return;
    }

    QString error;
    if (!m_controller->removeOperation({logId}, &error)) {
        QMessageBox::warning(this, QStringLiteral("删除失败"), error);
        return;
    }
    reload();
}

void LogWidget::onDeleteAbnormal(qint64 eventId)
{
    if (m_controller == nullptr) {
        return;
    }

    const QMessageBox::StandardButton ret =
        QMessageBox::question(this, QStringLiteral("确认删除"),
                              QStringLiteral("确定删除该条异常日志？删除后不可恢复，"
                                             "关联图片与录像文件不会被删除。"),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes) {
        return;
    }

    QString error;
    if (!m_controller->removeAbnormal({eventId}, &error)) {
        QMessageBox::warning(this, QStringLiteral("删除失败"), error);
        return;
    }
    reload();
}

void LogWidget::onBatchDelete()
{
    if (m_controller == nullptr) {
        return;
    }

    const QList<qint64> ids = checkedIds();
    if (ids.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先勾选要删除的日志"));
        return;
    }

    // 需求 3.7.4：删除前显示预计删除条数并二次确认
    const QString question = m_showingAbnormal
                                 ? QStringLiteral("预计删除 %1 条异常日志，删除后不可恢复，"
                                                  "关联图片与录像文件不会被删除。是否继续？")
                                       .arg(ids.size())
                                 : QStringLiteral("预计删除 %1 条操作日志，删除后不可恢复。是否继续？")
                                       .arg(ids.size());
    const QMessageBox::StandardButton ret = QMessageBox::question(
        this, QStringLiteral("确认批量删除"), question, QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (ret != QMessageBox::Yes) {
        return;
    }

    QString error;
    const bool ok = m_showingAbnormal ? m_controller->removeAbnormal(ids, &error)
                                      : m_controller->removeOperation(ids, &error);
    if (!ok) {
        QMessageBox::warning(this, QStringLiteral("删除失败"), error);
        return;
    }
    reload();
}

QList<qint64> LogWidget::checkedIds() const
{
    QList<qint64> ids;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem* check = m_table->item(row, 0);
        if (check == nullptr || check->checkState() != Qt::Checked) {
            continue;
        }

        // 表格行与记录列表同序生成，直接取记录里的主键；
        // 不去解析单元格文本，避免格式变化时静默解析出错误ID
        if (m_showingAbnormal) {
            if (row < m_abnormalRecords.size()) {
                ids << m_abnormalRecords.at(row).eventId;
            }
        } else if (row < m_operationRecords.size()) {
            ids << m_operationRecords.at(row).logId;
        }
    }
    return ids;
}
