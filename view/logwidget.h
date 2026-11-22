#ifndef LOGWIDGET_H
#define LOGWIDGET_H

#include "../model/logrecords.h"

#include <QDateTime>
#include <QList>
#include <QWidget>
#include <qtmetamacros.h>
#include <qtypes.h>

class LogController;
class QButtonGroup;
class QLabel;
class QPushButton;
class QTableWidget;

/**
 * @class LogWidget
 * @brief 日志页：顶部「操作日志 / 异常日志」两个标签 + 表格 + 分页 + 删除
 * @note 登录态门禁由主窗口的导航负责，本页不重复判断；controller 为空时
 *       显示提示而不是崩溃。当前页与总页数由本页自己维护，controller 无状态。
 */
class LogWidget : public QWidget
{
    Q_OBJECT
public:
    explicit LogWidget(LogController* controller, QWidget* parent = nullptr);

signals:
    /// 异常日志详情请求查看关联图片
    void viewImagesRequested(qint64 eventId, const QDateTime& triggerTime, int channelId);
    /// 异常日志详情请求查看对应视频
    void viewVideoRequested(const QString& videoPath, const QDateTime& triggerTime);

protected:
    /// 切回本页时按当前类型与页码刷新，覆盖期间产生的日志
    void showEvent(QShowEvent* event) override;

private slots:
    void onKindChanged(int id);
    void onPrevPage();
    void onNextPage();
    /// 单击非勾选列打开详情；勾选列只切换勾选
    void onCellClicked(int row, int column);
    void onBatchDelete();

private:
    void setUpUI();
    void initConnect();

    /// 按当前类型与页码查询并刷新整页
    void reload();
    /// 查询失败或空结果时在表格下方提示
    void showMessage(const QString& text);

    void fillOperationTable();
    void fillAbnormalTable();
    void updatePageBar();

    void openDetail(int row);
    void onDeleteOperation(qint64 logId);
    void onDeleteAbnormal(qint64 eventId);

    /// 表格第 0 列处于勾选状态的主键（日志ID 或 事件ID）
    QList<qint64> checkedIds() const;

    LogController* m_controller = nullptr;
    bool m_showingAbnormal      = false; ///< 当前标签，false=操作日志

    int m_currentPage            = 1;
    int m_totalPages             = 1;
    int m_totalCount             = 0;
    QList<OperationLogRecord> m_operationRecords;
    QList<AbnormalLogRecord> m_abnormalRecords;

    QPushButton* m_operationBtn   = nullptr;
    QPushButton* m_abnormalBtn    = nullptr;
    QButtonGroup* m_kindGroup     = nullptr;
    QTableWidget* m_table         = nullptr;
    QPushButton* m_batchDeleteBtn = nullptr;
    QPushButton* m_prevBtn        = nullptr;
    QPushButton* m_nextBtn        = nullptr;
    QLabel* m_pageLab             = nullptr;
    QLabel* m_messageLab          = nullptr;
};

#endif // LOGWIDGET_H
