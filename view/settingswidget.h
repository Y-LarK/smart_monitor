#ifndef SETTINGSWIDGET_H
#define SETTINGSWIDGET_H

#include "../model/settingsdata.h"

#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QWidget>
#include <qevent.h>

class SettingsController;
class QShowEvent;

class SettingsWidget : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsWidget(SettingsController* controller, QWidget* parent = nullptr);

protected:
    void showEvent(QShowEvent* event) override;

private slots:
    void onBrowse();
    void onSave();
    void onCancel();

private:
    void setUpUI();
    void initConnect();

    /// 以控制器持有的快照为准，覆盖控件上的临时修改
    void refreshFromModel();

    /// 控件 → 数据，只读控件不写 Model
    SettingsDraft collectDraft() const;

    /// 按错误定位到控件：高亮、聚焦第一个出错的
    void showErrors(const QList<FieldError>& errors);

    /// 唯一知道"字段 → 控件"映射的地方
    QWidget* widgetFor(SettingsField field, int index) const;

    SettingsController* m_controller = nullptr;

    QLineEdit* m_pathEdit;
    QPushButton* m_browseBtn;
    QComboBox* m_intervalBox;
    QLineEdit* m_cameraNameEdits[SettingsDraft::Channels];
    QComboBox* m_channelBoxes[SettingsDraft::Channels];
    QLabel* m_cameraLabs[SettingsDraft::Channels];
    QPushButton* m_saveBtn;
    QPushButton* m_cancelBtn;
};

#endif // SETTINGSWIDGET_H
