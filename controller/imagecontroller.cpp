#include "imagecontroller.h"
#include "../model/abnormaleventrepository.h"
#include "../model/applogger.h"
#include "../model/eventaction.h"
#include "../model/imagerepository.h"
#include "../util/dbconn.h"

#include <QFile>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QStringList>
#include <qlogging.h>
#include <utility>

namespace {

/// 操作日志里最多列出的图片名数量，超出部分用省略号收尾
constexpr int kMaxLoggedNames = 5;

void setError(QString* error, const QString& message)
{
    if (error != nullptr) {
        *error = message;
    }
}

/// 拼「删除图片：a，b，…」日志文案，超过 kMaxLoggedNames 个只列前几个
QString deleteActionText(const QList<ImageRecord>& images)
{
    QStringList names;
    const int shown = qMin(static_cast<int>(images.size()), kMaxLoggedNames);
    names.reserve(shown);
    for (int i = 0; i < shown; ++i) {
        names << images.at(i).imageName;
    }

    QString text = QStringLiteral("删除图片：%1").arg(names.join(QStringLiteral("，")));
    if (images.size() > kMaxLoggedNames) {
        text += QStringLiteral("…");
    }
    return text;
}

/// 去重后的关联事件ID（手动截图的 eventId 为 0，不参与事件维护）
QList<qint64> relatedEventIds(const QList<ImageRecord>& images)
{
    QSet<qint64> seen;
    QList<qint64> eventIds;
    for (const ImageRecord& image : images) {
        if (image.eventId <= 0 || seen.contains(image.eventId)) {
            continue;
        }
        seen.insert(image.eventId);
        eventIds << image.eventId;
    }
    return eventIds;
}

/// 事务内维护单个事件：还有剩余图片就同步计数，删空则整条事件删除
bool applyEventAction(qint64 eventId, const QSqlDatabase& db, QString* error)
{
    int remaining = 0;
    if (!ImageRepository::countByEvent(eventId, db, &remaining, error)) {
        return false;
    }
    if (decideAction(remaining) == EventAction::Remove) {
        return AbnormalEventRepository::removeEvent(eventId, db, error);
    }
    return AbnormalEventRepository::updateImageCount(eventId, remaining, db, error);
}

/**
 * @brief 在一个事务里删图片记录并维护关联事件
 * @note 任一步失败都回滚，避免留下「图片没了但事件计数没同步」的脏数据
 */
bool removeRecordsInTransaction(const QList<ImageRecord>& images, const QList<qint64>& ids,
                                QSqlDatabase db, QString* error)
{
    if (!db.transaction()) {
        setError(error, QStringLiteral("开启事务失败：%1").arg(db.lastError().text()));
        return false;
    }

    if (!ImageRepository::removeByIds(ids, db, error)) {
        db.rollback();
        return false;
    }

    for (const qint64 eventId : relatedEventIds(images)) {
        if (!applyEventAction(eventId, db, error)) {
            db.rollback();
            return false;
        }
    }

    if (!db.commit()) {
        setError(error, QStringLiteral("提交事务失败：%1").arg(db.lastError().text()));
        db.rollback();
        return false;
    }
    return true;
}

} // namespace

ImageController::ImageController(QObject* parent) : QObject{parent}
{
}

bool ImageController::query(const ImageQuery& filter, int page, QList<ImageRecord>* records,
                            int* total, QString* error) const
{
    // 每页条数由本层钉死为 9：九宫格与翻页按钮的语义绑在一起，
    // 让调用方传 pageSize 只会制造出与界面不一致的分页
    return ImageRepository::queryPage(filter, page, kPageSize, records, total, error);
}

void ImageController::setUserIdProvider(std::function<int()> provider)
{
    m_userIdProvider = std::move(provider);
}

bool ImageController::isLoggedIn() const
{
    return currentUserId() > 0;
}

int ImageController::currentUserId() const
{
    return m_userIdProvider ? m_userIdProvider() : 0;
}

bool ImageController::removeImages(const QList<ImageRecord>& images, QString* error)
{
    if (images.isEmpty()) {
        setError(error, QStringLiteral("没有要删除的图片"));
        return false;
    }

    // 先把ID全部校验完再动数据库：半批合法半批非法时不应删掉任何一条
    QList<qint64> ids;
    ids.reserve(images.size());
    for (const ImageRecord& image : images) {
        if (image.imageId <= 0) {
            setError(error, QStringLiteral("图片ID无效"));
            return false;
        }
        ids << image.imageId;
    }

    const int userId = currentUserId();
    if (userId <= 0) {
        setError(error, QStringLiteral("请先登录"));
        return false;
    }

    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen()) {
        setError(error, QStringLiteral("数据库未连接"));
        return false;
    }

    if (!removeRecordsInTransaction(images, ids, db, error)) {
        return false;
    }

    // 事务已提交：文件删除失败不再回滚数据库，只告警。
    // 记录已删而文件残留最多是占一点磁盘，反过来回滚会造成界面与库不一致。
    for (const ImageRecord& image : images) {
        if (!image.imagePath.isEmpty() && !QFile::remove(image.imagePath)) {
            qWarning() << "删除图片文件失败:" << image.imagePath;
        }
    }

    // 删除已提交，日志走统一入口；写库失败由 AppLogger 自行告警，不影响结果
    AppLogger::instance().logOperation(deleteActionText(images));
    return true;
}

void ImageController::logAction(const QString& action) const
{
    if (currentUserId() <= 0) {
        // 未登录时没有可归属的操作员，AppLogger 也会跳过写库，这里提前返回更明确
        return;
    }
    AppLogger::instance().logOperation(action);
}
