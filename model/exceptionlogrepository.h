#ifndef EXCEPTIONLOGREPOSITORY_H
#define EXCEPTIONLOGREPOSITORY_H

#include <QString>

class ExceptionLogRepository
{
public:
    /**
     * @brief  写入一条异常日志
     * @param logType 异常类型标识，disk_low
     * @param message 可读描述
     * @param error 失败原因
     * @return 成功返回true
     */
    static bool insert(const QString& logType, const QString& message, QString* error);
};

#endif // EXCEPTIONLOGREPOSITORY_H
