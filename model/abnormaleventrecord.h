#ifndef ABNORMALEVENTRECORD_H
#define ABNORMALEVENTRECORD_H

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>

/**
 * @struct AbnormalImageItem
 * @brief 一张已落盘的异常截图
 */
struct AbnormalImageItem
{
    QString imageName;    ///< 异常_通道X_YYYYMMDDHHMMSS_N.jpg
    QString imagePath;    ///< 图片绝对路径
    QDateTime createTime; ///< 真实拍摄时刻，三张相隔约 1 秒；文件名仍用触发时刻
};

/**
 * @struct AbnormalEventRecord
 * @brief 一次侦测事件触发的截图结果
 * @note 一次事件 = N 张截图 + 1 段侦测录像（录像路径要等段收尾才知道，
 *       所以分两步入库）。结构在采集线程填充，经队列信号交给主线程，
 *       必须 Q_DECLARE_METATYPE 并在 main.cpp 注册。
 */
struct AbnormalEventRecord
{
    int channelId = 0;
    QDateTime triggerTime;           ///< 事件触发时刻
    QList<AbnormalImageItem> images; ///< 实际成功落盘的张数，通常为 3
};

/**
 * @brief 异常截图的文件名
 * @param channelId 通道号，从 1 开始
 * @param triggerTime 事件触发时刻
 * @param index 第几张，从 1 开始
 * @return 异常_通道X_YYYYMMDDHHMMSS_N.jpg
 * @note 同一事件的三张图共用触发时刻，只靠尾部序号区分 —— 与需求 3.5 的命名规则一致；
 *       通道写法与手动截图（手动_通道2_...jpg）保持一致，不加空格
 */
QString abnormalImageName(int channelId, const QDateTime& triggerTime, int index);

Q_DECLARE_METATYPE(AbnormalEventRecord)

#endif // ABNORMALEVENTRECORD_H
