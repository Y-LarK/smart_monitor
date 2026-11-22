#include "datepicker.h"

#include <QBoxLayout>
#include <QCalendarWidget>
#include <QDateTime>
#include <QFrame>
#include <QGuiApplication>
#include <QLineEdit>
#include <QObject>
#include <QPoint>
#include <QPushButton>
#include <QSizePolicy>
#include <QtMinMax>
#include <qcoreevent.h>
#include <qnamespace.h>
#include <qtmetamacros.h>

datePicker::datePicker(QWidget* parent) : QWidget{parent}
{
    this->m_displayFormat = "yyyy-MM-dd";

    // 输入框初始化
    this->m_lineEdit = new QLineEdit(this);
    m_lineEdit->setReadOnly(true);
    m_lineEdit->setPlaceholderText("请选择日期");
    m_lineEdit->setCursor(Qt::PointingHandCursor); // 鼠标✋

    // 按钮初始化
    this->m_btn = new QPushButton(this);
    m_btn->setCursor(Qt::PointingHandCursor);
    m_btn->setText("...");

    // 日历控件容器初始化
    // 工具窗口，置顶（避免被遮挡）
    this->m_calendarFram = new QFrame(this, Qt::Tool | Qt::WindowStaysOnTopHint);
    // 设置样式
    m_calendarFram->setFrameShape(QFrame::StyledPanel);
    m_calendarFram->setFrameShadow(QFrame::Raised); // 立体阴影
    m_calendarFram->setVisible(false);

    // 日历控件初始化
    this->m_calendar = new QCalendarWidget(m_calendarFram);
    m_calendar->setGridVisible(true);
    m_calendar->setMinimumDate(QDate(1900, 1, 1));
    m_calendar->setMaximumDate(QDate(2100, 12, 31));

    // 设置默认显示日期
    setDate(QDate::currentDate());

    // 布局
    QHBoxLayout* main_layout = new QHBoxLayout(this);
    main_layout->addWidget(m_lineEdit);
    main_layout->addWidget(m_btn);
    main_layout->setContentsMargins(0, 0, 0, 0);

    QVBoxLayout* calender_layout = new QVBoxLayout(m_calendarFram);
    calender_layout->addWidget(m_calendar);
    calender_layout->setContentsMargins(2, 2, 2, 2);

    connect(this->m_btn, &QPushButton::clicked, this, &datePicker::toggleClanderVisbility);
    connect(this->m_calendar, &QCalendarWidget::clicked, this, &datePicker::onDateSelected);

    this->m_lineEdit->installEventFilter(this);
}

void datePicker::setDate(const QDate& date)
{
    if (date.isValid()) {
        this->m_lineEdit->setText(date.toString(m_displayFormat));
        this->m_calendar->setSelectedDate(date);
    }
}

QDate datePicker::getDate() const
{
    return this->m_calendar->selectedDate();
}

void datePicker::setDisplayFormat(const QString& format)
{
    this->m_displayFormat = format;
}

bool datePicker::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_lineEdit && event->type() == QEvent::MouseButtonPress) {
        this->toggleClanderVisbility();
        return true;
    }
    return QObject::eventFilter(watched, event);
}

void datePicker::onDateSelected(const QDate& date)
{
    setDate(date);
    m_calendarFram->setVisible(false);
    emit dateSelected(date);
}

void datePicker::toggleClanderVisbility()
{
    if (this->m_calendarFram->isVisible()) {
        this->m_calendarFram->hide();
    } else {
        // 计算默认位置, 输入框正下方
        QPoint pos = mapToGlobal(this->m_lineEdit->geometry().bottomLeft());

        // 强制刷新日历大小，避免太小
        // 自适应日历控件的大小
        this->m_calendarFram->adjustSize();

        QSize calendarSize = this->m_calendarFram->size();

        // 屏幕边界检查，避免日历超出屏幕
        QRect screenRect = QGuiApplication::primaryScreen()->availableGeometry();

        // 若超出屏幕底部显示在输入框上方
        if (pos.y() + calendarSize.height() > screenRect.bottom()) {
            pos.setY(mapToGlobal(m_lineEdit->geometry().topLeft()).y() - calendarSize.height());
        }

        // 若超出屏幕右侧则左移对齐
        if (pos.x() + calendarSize.width() > screenRect.right()) {
            pos.setX(screenRect.right() - calendarSize.width());
        }

        // 确保不超出屏幕左上角
        pos.setX(qMax(screenRect.left(), pos.x()));
        pos.setY(qMax(screenRect.top(), pos.y()));

        // 移动日历控件到上述位置, 并显示
        m_calendarFram->move(pos);
        m_calendarFram->show();
    }
}
