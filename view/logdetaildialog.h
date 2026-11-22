#ifndef LOGDETAILDIALOG_H
#define LOGDETAILDIALOG_H

#include "../model/logrecords.h"

#include <QDialog>
#include <qtmetamacros.h>

class QFormLayout;
class QPushButton;
class QVBoxLayout;

/**
 * @class LogDetailDialog
 * @brief 日志详情弹窗：完整字段 + 异常日志的关联入口
 * @note 操作日志只展示字段；异常日志额外提供「查看关联图片」「查看对应视频」，
 *       点击后先关闭本弹窗再发信号，避免模态窗口挡住跳转结果。
 *       关联录像不存在时按钮仍可点，点后提示「文件不存在」，弹窗保持可关闭。
 */
class LogDetailDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LogDetailDialog(const OperationLogRecord& record, QWidget* parent = nullptr);
    explicit LogDetailDialog(const AbnormalLogRecord& record, QWidget* parent = nullptr);

signals:
    /// 请求跳转到该事件的关联图片
    void viewImagesRequested();
    /// 请求跳转到该事件对应的录像
    void viewVideoRequested();
    /// 请求删除当前这条日志，由列表页做二次确认
    void deleteRequested();

private:
    void setUpUI(const QString& title);
    void addField(const QString& label, const QString& value);

    /// 关联录像路径为空或磁盘上不存在
    bool m_videoMissing = false;

    QVBoxLayout* m_mainLayout = nullptr;
    QFormLayout* m_formLayout = nullptr;
    QPushButton* m_imagesBtn  = nullptr;
    QPushButton* m_videoBtn   = nullptr;
};

#endif // LOGDETAILDIALOG_H
