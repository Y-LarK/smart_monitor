#include "filterpanel.h"
#include "datepicker.h"

#include <QBoxLayout>
#include <QComboBox>
#include <QLabel>
#include <QObject>
#include <QSignalBlocker>
#include <QTimeEdit>

FilterPanel::FilterPanel(QWidget* parent) : QWidget{parent}
{
    // 布局必须安装到 this，否则内部控件没有可见父控件
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_datePicker = new datePicker(this);
    m_datePicker->setDisplayFormat("yyyy/MM/dd");
    m_datePicker->setDate(QDate::currentDate());

    // 时间段精确到分钟
    m_startTimeEdit = new QTimeEdit(QTime(0, 0), this);
    m_endTimeEdit   = new QTimeEdit(QTime(23, 59), this);
    m_startTimeEdit->setDisplayFormat("HH:mm");
    m_endTimeEdit->setDisplayFormat("HH:mm");

    m_channelBox = new QComboBox(this);
    // 用 itemData 存真实通道号：全部通道 = 0，不依赖行号（行号 0 会被当成通道 1）
    m_channelBox->addItem(QString("全部通道"), 0);
    for (int i = 1; i <= 4; ++i) {
        m_channelBox->addItem(QString("通道 %1").arg(i), i);
    }

    // 日期行
    QHBoxLayout* dateLayout = new QHBoxLayout;
    dateLayout->addWidget(new QLabel("日期:", this));
    dateLayout->addWidget(m_datePicker, 1);
    layout->addLayout(dateLayout);

    // 时间段行
    QHBoxLayout* timeLayout = new QHBoxLayout;
    timeLayout->addWidget(new QLabel("时间:", this));
    timeLayout->addWidget(m_startTimeEdit, 1);
    timeLayout->addWidget(new QLabel("至", this));
    timeLayout->addWidget(m_endTimeEdit, 1);
    layout->addLayout(timeLayout);

    // 通道行
    QHBoxLayout* channelLayout = new QHBoxLayout;
    channelLayout->addWidget(new QLabel("通道:", this));
    channelLayout->addWidget(m_channelBox, 1);
    layout->addLayout(channelLayout);

    initConnect();
}

QDate FilterPanel::date() const
{
    return m_datePicker->getDate();
}

QTime FilterPanel::startTime() const
{
    return m_startTimeEdit->time();
}

QTime FilterPanel::endTime() const
{
    return m_endTimeEdit->time();
}

int FilterPanel::channel() const
{
    return m_channelBox->currentData().toInt();
}

void FilterPanel::setDate(const QDate& date)
{
    // datePicker::setDate 只改显示与日历选中项，不会发 dateSelected，
    // 因此这里要自己补一次 filterChanged；值未变则不发，避免多余查询
    if (!date.isValid() || date == this->date()) {
        return;
    }
    m_datePicker->setDate(date);
    emit filterChanged();
}

void FilterPanel::setStartTime(const QTime& time)
{
    // QTimeEdit::setTime 在值变化时自动发 timeChanged，已连到 filterChanged，无需补发
    if (time.isValid()) {
        m_startTimeEdit->setTime(time);
    }
}

void FilterPanel::setEndTime(const QTime& time)
{
    if (time.isValid()) {
        m_endTimeEdit->setTime(time);
    }
}

void FilterPanel::setChannel(int channelId)
{
    // 按 itemData 找行，不能用行号：行号 0 是「全部通道」，通道 1 在第 1 行
    const int index = m_channelBox->findData(channelId);
    if (index >= 0) {
        m_channelBox->setCurrentIndex(index); // 变化时自动发 currentIndexChanged
    }
}

void FilterPanel::setConditionSilently(const QDate& date, const QTime& start, const QTime& end,
                                       int channelId)
{
    // 逐个屏蔽内部控件的信号：静默设置期间任何一次值变化都不外发 filterChanged，
    // 否则定位流程会连续触发多次查询，列表被刷回第 1 页
    const QSignalBlocker blockDate{m_datePicker};
    const QSignalBlocker blockStart{m_startTimeEdit};
    const QSignalBlocker blockEnd{m_endTimeEdit};
    const QSignalBlocker blockChannel{m_channelBox};

    if (date.isValid()) {
        m_datePicker->setDate(date);
    }
    if (start.isValid()) {
        m_startTimeEdit->setTime(start);
    }
    if (end.isValid()) {
        m_endTimeEdit->setTime(end);
    }
    const int index = m_channelBox->findData(channelId);
    if (index >= 0) {
        m_channelBox->setCurrentIndex(index);
    }
}

void FilterPanel::initConnect()
{
    connect(m_datePicker, &datePicker::dateSelected, this, &FilterPanel::filterChanged);
    connect(m_startTimeEdit, &QTimeEdit::timeChanged, this, &FilterPanel::filterChanged);
    connect(m_endTimeEdit, &QTimeEdit::timeChanged, this, &FilterPanel::filterChanged);
    connect(m_channelBox, &QComboBox::currentIndexChanged, this, &FilterPanel::filterChanged);
}
