#ifndef IMAGECONTROLLER_H
#define IMAGECONTROLLER_H

#include "../model/imagedto.h"
#include "../model/photopaging.h"

#include <QList>
#include <QObject>
#include <QString>
#include <functional>
#include <qtmetamacros.h>

/**
 * @class ImageController
 * @brief 图片管理的用例层：检索一页图片
 * @note 与 PlaybackController 的检索一致，采用同步返回值：分页查询是
 *       一次性的请求-应答，失败原因需要立刻显示在页面上，信号表达不了。
 *       本类无状态（不缓存当前页、不持有查询条件），两个回看页可以各持一个实例。
 */
class ImageController : public QObject
{
    Q_OBJECT
public:
    explicit ImageController(QObject* parent = nullptr);

    /// 每页条数，与九宫格 3×3 保持一致
    static constexpr int kPageSize = PhotoPaging::kPageSize;

    /**
     * @brief 按条件查询一页图片
     * @param filter  检索条件（日期/时间段/通道/图片类型）
     * @param page    页码，从 1 开始
     * @param records 输出当前页记录
     * @param total   输出满足条件的总条数
     * @param error   失败原因，可直接显示给用户
     * @return 成功返回 true
     * @note 只做参数转发，SQL、校验与分页都在 ImageRepository::queryPage
     */
    bool query(const ImageQuery& filter, int page, QList<ImageRecord>* records, int* total,
               QString* error = nullptr) const;

    /**
     * @brief 注入当前登录用户的查询函数
     * @param provider 返回 user_id，0 表示未登录
     * @note 用 std::function 而不是直接持有 UserController：本类在 main() 里
     *       先于登录控制器工作，且登录态是运行期才变化的，注入函数比传对象
     *       更不容易绑死生命周期。未注入时视为未登录。
     */
    void setUserIdProvider(std::function<int()> provider);

    /// 当前是否已登录；未注入 provider 也返回 false
    bool isLoggedIn() const;

    /**
     * @brief 删除一组图片：事务内删库 + 维护关联事件，提交后删文件并写日志
     * @param images 待删除记录，imageId 必须全部 > 0
     * @param error  失败原因，可直接显示给用户
     * @return 成功返回 true
     * @note 顺序不可调换：数据库事务提交成功后才删磁盘文件。
     *       文件删失败只告警，不回滚已提交的数据库记录；操作日志写失败同理，
     *       二者都不应把用户已经完成的删除动作报告成失败。
     */
    bool removeImages(const QList<ImageRecord>& images, QString* error = nullptr);

    /**
     * @brief 写一条操作日志（如导出完成）
     * @param action 操作描述
     * @note 抽到 controller 是因为本类持有登录态判断；实际写入由
     *       AppLogger 统一完成（文件 + operation_log），失败只告警，
     *       不因此中断用户已经完成的操作。
     */
    void logAction(const QString& action) const;

private:
    /// 取当前登录用户ID，未登录或未注入 provider 返回 0
    int currentUserId() const;

    std::function<int()> m_userIdProvider; ///< 未注入时为空，视为未登录
};

#endif // IMAGECONTROLLER_H
