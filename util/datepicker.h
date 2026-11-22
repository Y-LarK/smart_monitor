#ifndef DATEPICKER_H
#define DATEPICKER_H

#include <QCalendarWidget>
#include <QDate>
#include <QDateTime>
#include <QDebug>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QObject>
#include <QPushButton>
#include <QScreen>
#include <QWidget>
#include <qtmetamacros.h>

class datePicker : public QWidget
{
    Q_OBJECT
public:
    explicit datePicker(QWidget* parent = nullptr);

    /**
     * @brief  设置日期
     * @param date
     */
    void setDate(const QDate& date);
    /**
     * @brief  获取选中的日期
     * @return
     */
    QDate getDate() const;

    /**
     * @brief  设置日期的显示格式
     * @param format
     */
    void setDisplayFormat(const QString& format);

protected:
    /**
     * @brief  事件过滤器, 过滤点击事件
     * @param watched
     * @param event
     * @return
     */
    bool eventFilter(QObject* watched, QEvent* event) override;

signals:

    /**
     * @brief  日期被选中信号
     * @param date
     */
    void dateSelected(const QDate& date);

public slots:
    /**
     * @brief  在日历控件中选中日期后的槽函数
     * @param date
     */
    void onDateSelected(const QDate& date);

    /**
     * @brief  切换日历的显示/隐藏
     */
    void toggleClanderVisbility();

private:
    QLineEdit* m_lineEdit = nullptr;               ///< 日期显示输入框
    QPushButton* m_btn = nullptr;                  ///< 切换日历显示隐藏的按钮
    QFrame* m_calendarFram = nullptr;              ///< 日期的容器框架
    QCalendarWidget* m_calendar = nullptr;         ///< 日历控件
    QString m_displayFormat;                       ///< 日期显示的格式
};

#endif // DATEPICKER_H
