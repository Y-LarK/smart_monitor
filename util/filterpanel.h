#ifndef FILTERPANEL_H
#define FILTERPANEL_H

#include <QDate>
#include <QTime>
#include <QWidget>

class QComboBox;
class QTimeEdit;
class datePicker;

/**
 * @brief 回看筛选面板：日期 + 时间段（精确到分钟） + 通道
 *        只负责收集输入，时间范围校验由使用方处理
 */
class FilterPanel : public QWidget
{
    Q_OBJECT

public:
    explicit FilterPanel(QWidget* parent = nullptr);

    QDate date() const;
    QTime startTime() const;
    QTime endTime() const;
    int channel() const; // 从 1 开始

    /// 与用户操作等价：值确实变化时才发 filterChanged
    void setDate(const QDate& date);
    void setStartTime(const QTime& time);
    void setEndTime(const QTime& time);
    /// @param channelId 0=全部通道；面板里不存在的通道号直接忽略
    void setChannel(int channelId);

    /**
     * @brief 批量设置日期/时间段/通道，且全程不触发 filterChanged
     * @param date 录像所在日期
     * @param start 起始时间
     * @param end   结束时间（含）
     * @param channelId 0=全部通道
     * @note 供「按关联录像定位」使用：定位要连改多个筛选项，
     *       逐个触发会引发多次查询，把列表刷回第 1 页并覆盖定位结果
     */
    void setConditionSilently(const QDate& date, const QTime& start, const QTime& end,
                              int channelId);

signals:
    void filterChanged();

private:
    void initConnect();

    datePicker* m_datePicker   = nullptr;
    QTimeEdit* m_startTimeEdit = nullptr;
    QTimeEdit* m_endTimeEdit   = nullptr;
    QComboBox* m_channelBox    = nullptr;
};

#endif // FILTERPANEL_H
