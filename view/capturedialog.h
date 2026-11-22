#ifndef CAPTUREDIALOG_H
#define CAPTUREDIALOG_H

#include <QDialog>
#include <QString>
#include <qtmetamacros.h>

class QLabel;
class QLineEdit;
class QPushButton;

/**
 * @class CaptureDialog
 * @brief 截取保存前的命名对话框：文件名 + 目标文件夹
 * @note 只负责收集与检查输入，不碰磁盘、不存图；
 *       保存动作由 PlaybackController 完成，失败原因回填到本对话框，
 *       用户可改完名再试，输入内容不丢（需求 3.5.3）。
 */
class CaptureDialog : public QDialog
{
    Q_OBJECT
public:
    /**
     * @param defaultName 默认文件名（含扩展名）
     * @param defaultDir 默认目标文件夹
     */
    CaptureDialog(const QString& defaultName, const QString& defaultDir,
                  QWidget* parent = nullptr);

    /// 用户确认的完整路径（文件夹 + 文件名）
    QString targetFilePath() const;

    /**
     * @brief 在对话框内显示错误并保留输入
     * @param message
     */
    void showError(const QString& message);

    /**
     * @brief 正在保存时禁用按钮，避免连点产生并发写
     * @param busy
     */
    void setBusy(bool busy);

signals:
    /// 用户点了确定，由外部执行保存；成功则调 done(Accepted)，失败用 showError()
    void captureConfirmed();

private slots:
    void onBrowseClicked();
    /// 确定按钮：先做输入检查，通过才发 captureConfirmed，避免覆盖 QDialog::accept
    void onOkClicked();

private:
    void setUpUI();
    bool validateInput();

    QString m_defaultDir;
    QLineEdit* m_nameEdit = nullptr;
    QLineEdit* m_dirEdit  = nullptr;
    QLabel* m_errorLab    = nullptr;
    QPushButton* m_okBtn  = nullptr;
    QPushButton* m_cancelBtn = nullptr;
};

#endif // CAPTUREDIALOG_H
