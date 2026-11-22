#include "controller/diskalertcontroller.h"
#include "controller/imagecontroller.h"
#include "controller/logcontroller.h"
#include "controller/monitorcontroller.h"
#include "controller/playbackcontroller.h"
#include "controller/recordingcontroller.h"
#include "controller/settingscontroller.h"
#include "controller/usercontroller.h"
#include "model/abnormaleventrecord.h"
#include "model/applogger.h"
#include "model/objectdetector.h"
#include "model/storagepaths.h"
#include "util/dbconn.h"
#include "util/startupcheck.h"
#include "view/loginwidget.h"
#include "view/logwidget.h"
#include "view/mainwidget.h"
#include "view/monitorwidget.h"
#include "view/motionwidget.h"
#include "view/playbackwidget.h"
#include "view/settingswidget.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QMessageBox>
#include <QMetaType>
#include <QObject>
#include <QStyleFactory>
#include <QWidget>
#include <QtContainerFwd>
#include <QtGlobal>
#include <opencv2/core.hpp>

int main(int argc, char* argv[])
{
    QApplication a(argc, argv);
    a.setStyle(QStyleFactory::create("Fusion"));

    // OpenCV 全局线程数：四路推理 + 四路录制在同机上实测的最优值。
    // 默认值等于核数（本机 24），多路 forward 时工作线程会成倍增长，
    // 反而把单帧从 57ms 拖到 300ms 以上；限制到 8 并在 ObjectDetector 内
    // 串行 forward 后，四路并发单帧稳定在 57-62ms。必须在创建 Net 之前设置。
    cv::setNumThreads(8);

    // 跨线程信号携带的自定义类型必须先注册，否则队列连接会静默丢弃录像段
    qRegisterMetaType<RecState>("RecState");
    qRegisterMetaType<SegmentRecord>("SegmentRecord");
    // 检测结果从检测线程队列投递到主线程，不注册会被静默丢弃
    qRegisterMetaType<std::vector<Detection>>("std::vector<Detection>");
    // 异常事件同样从采集线程队列投递到主线程，不注册会被静默丢弃
    qRegisterMetaType<AbnormalEventRecord>("AbnormalEventRecord");

    // 日志路径分两步确定：启动早期先落在程序目录，保证「初次设置」期间的
    // 保存动作也有文件日志；读到配置后再切到 <存储根>/logs（logcore 支持重配）
    AppLogger::instance().configure(
        QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/logs"))
            .filePath(QStringLiteral("smart_monitor.log")));

    // 读配置 → 同步设备 → 变化则回写，三步都在 load() 内完成
    SettingsController settingsController;
    const bool loaded = settingsController.load();

    if (!loaded) {
        SettingsWidget settings(&settingsController);
        settings.setWindowTitle("初次设置");
        settings.setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint);

        while (settings.exec() != QDialog::Accepted) {
            const QMessageBox::StandardButton ret = QMessageBox::question(
                &settings, "确认退出", "尚未完成初始设置，退出后将无法正常录像。\n确定要退出吗？",
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (ret == QMessageBox::Yes) {
                return 0;
            }
        }
    }

    // 拿到存储根后改写到 <存储根>/logs，与录像、图片分开。
    // 初次设置走完时 loaded 仍为 false，但 draft() 已有新路径，故按路径判断
    if (!settingsController.draft().filePath.isEmpty()) {
        AppLogger::instance().configure(
            QDir(StoragePaths::logDir(settingsController.draft().filePath))
                .filePath(QStringLiteral("smart_monitor.log")));
    }

    QStringList checkFailures;
    if (!StartupCheck::runAll(settingsController.filePath(), &checkFailures)) {
        const QString detail = checkFailures.join(QStringLiteral("\n\n"));
        QMessageBox::critical(nullptr, "启动自检失败",
                              QString("以下检查未通过：\n\n%1\n\n即将退出程序!").arg(detail),
                              QMessageBox::Yes);
        return 1;
    }

    MonitorController monitorController(settingsController);

    // 检测模型与 config.json / placeholder.mp4 同目录随程序分发。
    // 缺失时不阻塞启动：setModelPath 为空 -> 侦测开关置灰，预览与录制照常
    monitorController.setModelPath(QCoreApplication::applicationDirPath() + "/yolov8n.onnx");

    RecordingController recordingController(&monitorController);

    // 截取要把图片存到「存储根目录/pictures/手动」，故需要设置模块
    PlaybackController playbackController(&settingsController);
    // 两个回看页各用一个 controller：播放状态互不干扰，
    // 在普通页播着 A 时切到侦测页播 B，切回来 A 仍停在原处
    PlaybackController motionPlaybackController(&settingsController);

    // 登录控制器必须早于 ImageController 创建：删除/导出用例通过注入的
    // 查询函数读取当前用户，而该函数按引用捕获 userController，
    // 声明在前才能保证它比两个图片控制器活得更久
    UserController userController;

    // 日志写库要取当前登录用户，注入方式与图片页一致：
    // 登出后 provider 自然返回 0，日志退化为只写文件
    AppLogger::instance().setUserIdProvider(
        [&userController] { return userController.currentUser().userId; });

    // 日志页的查询与删除无状态，生命周期覆盖整个窗口
    LogController logController;

    // 图片检索无状态，两个回看页各持一个实例即可；
    // 与 PlaybackController 同层级创建，生命周期覆盖整个窗口
    ImageController playbackImageController;
    ImageController motionImageController;
    // 未登录时返回 0，图片页据此把「删除」「导出」置灰
    playbackImageController.setUserIdProvider(
        [&userController] { return userController.currentUser().userId; });
    motionImageController.setUserIdProvider(
        [&userController] { return userController.currentUser().userId; });

    // 组合页面
    MainWidget window;
    window.addPage("监控主页面", QIcon(":/image/monitor.png"),
                   new MonitorWidget(&monitorController));
    window.addPage("普通视频回看", QIcon(":/image/replay.png"),
                   new PlaybackWidget(&playbackController, &playbackImageController));
    // 异常日志的关联图片/录像都在移动侦测回看页，故保留指针供跳转使用
    MotionWidget* motionPage = new MotionWidget(&motionPlaybackController, &motionImageController);
    window.addPage("移动侦测回看", QIcon(":/image/replay.png"), motionPage);
    LogWidget* logPage = new LogWidget(&logController);
    window.addPage("日志查看", QIcon(":/image/log.png"), logPage);

    // 日志详情「查看关联图片」：切到移动侦测回看页并定位到大图
    QObject::connect(
        logPage, &LogWidget::viewImagesRequested, &window,
        [&window, motionPage](qint64 eventId, const QDateTime& triggerTime, int channelId) {
            window.showPage(MainWidget::MotionPage);
            QString error;
            if (!motionPage->locateImageByEvent(eventId, triggerTime, channelId, &error)) {
                QMessageBox::information(&window, QStringLiteral("无法定位"), error);
            }
        });

    // 日志详情「查看对应视频」：异常录像 video_type=1，定位逻辑与图片页的同名入口一致
    QObject::connect(logPage, &LogWidget::viewVideoRequested, &window,
                     [&window, motionPage](const QString& videoPath, const QDateTime& triggerTime) {
                         window.showPage(MainWidget::MotionPage);
                         QString error;
                         if (!motionPage->locateVideoByShot(videoPath, triggerTime, &error)) {
                             QMessageBox::information(&window, QStringLiteral("无法定位"), error);
                         }
                     });

    // 磁盘告警 定时检测视频存储盘，提示显示在主窗口最底部
    DiskAlertController diskAlertController(settingsController, &window);
    QObject::connect(&diskAlertController, &DiskAlertController::diskLow, &window,
                     &MainWidget::showDiskWarning);
    QObject::connect(&diskAlertController, &DiskAlertController::diskRecovered, &window,
                     &MainWidget::hideDiskWarning);

    // 登录对话框: 父窗口与 controller 都明确，exec 返回即析构
    QObject::connect(&window, &MainWidget::loginRequested, &window, [&] {
        LoginWidget login(&userController, &window);
        login.setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint);
        if (login.exec() == QDialog::Accepted) {
            window.setSessionState(true, userController.currentUser().userName);
            recordingController.setEnabled(true);
            monitorController.setDetectionPremitted(true);
            // 认证已成功、用户态已建立，再记日志；写库失败不影响登录结果
            AppLogger::instance().logOperation(QStringLiteral("登录系统"));
        }
    });
    QObject::connect(&window, &MainWidget::logoutRequested, &window, [&] {
        QMessageBox::StandardButton ret = QMessageBox::question(
            &window, "退出登录", "确定要退出登录吗？", QMessageBox::Yes | QMessageBox::No);
        if (ret != QMessageBox::Yes) {
            return;
        }
        // 必须先写日志再清会话：logOperation 通过 provider 取 user_id，
        // logout() 之后取到的是 0，这条记录就只能落在文件里
        AppLogger::instance().logOperation(QStringLiteral("退出登录"));
        userController.logout();
        window.setSessionState(false);
        recordingController.setEnabled(false);
        monitorController.setDetectionPremitted(false);
    });

    // 设置
    QObject::connect(&window, &MainWidget::settingsRequested, &window, [&] {
        SettingsWidget settings(&settingsController, &window);
        settings.setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint);
        if (settings.exec() == QDialog::Accepted) {
            monitorController.reload();
        }
    });

    monitorController.startAll();
    window.show();
    // 启动即检测一次，之后每 60 秒一次
    diskAlertController.start();

    const int ret = QApplication::exec();

    // 退出登录后立刻关程序时，队列里可能还有未处理的收尾段，先冲一次事件队列
    QCoreApplication::processEvents();
    // stop() 内部 join 后在主线程同步投递最后一段，DbConn 必须保持打开
    monitorController.stopAll();
    DbConn::instance().close();
    // provider 以引用捕获栈上的 userController；AppLogger 是静态对象，
    // 不解除绑定的话 main 返回后仍会持有悬垂引用
    AppLogger::instance().setUserIdProvider(nullptr);
    // 等文件日志队列排空再退出，否则最后几条会丢在内存里
    AppLogger::instance().shutdown();
    return ret;
}
