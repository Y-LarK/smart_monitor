# smart_monitor 智能监控系统

纯本地运行的桌面监控客户端：1–4 路摄像头接入、分段录像与回放、基于 YOLOv8n 的人体移动侦测、图片与日志管理。不依赖互联网，录像落本地磁盘，索引与日志落 MySQL。

## 功能特性

- **实时监控**：1–4 路摄像头接入，单画面 / 四画面切换；未绑定设备的通道播放占位视频；画面带录制状态角标。
- **录制与存储**：登录后自动录制，每段固定 60 秒，段间间隔可配（10/30/60/120 秒）；H.264 编码落盘并写入数据库；编码失败或 0 秒的空段直接丢弃。
- **录像回看**：按日期、时间段、通道组合筛选，分页倒序；支持播放 / 暂停 / 拖动 / 2x、4x 倍速；可截取当前画面入库。
- **移动侦测回看**：普通录像与侦测录像分两个页面，播放状态互不干扰。
- **移动侦测**：YOLOv8n 人体检测（512×512 输入，置信度 0.45、NMS 0.5），画面绘制绿框；触发后自动截取 3 张图、录制一段侦测视频，事件与图片在同一事务内入库。
- **图片管理**：九宫格缩略图浏览，大图缩放 / 拖拽 / 切换，跳转关联视频，单张与批量删除，USB 导出（仅 Linux）。
- **日志查看**：操作日志与异常日志双标签，分页、详情、跳转到关联图片或视频，单条与批量删除。
- **系统设置**：存储根目录、分段间隔、通道名称与通道号（1–4，不可重复），带字段级校验。
- **磁盘告警**：定时检测存储盘剩余空间，结果提示在主窗口底部。

## 技术栈

| 组件   | 版本 / 说明                                                  |
| ------ | ------------------------------------------------------------ |
| C++    | C++17                                                        |
| Qt     | 6.5+，使用 Core / Widgets / Sql / Multimedia，需 QMYSQL 驱动 |
| OpenCV | 4.x，使用 core / imgproc / videoio / dnn / flann             |
| 数据库 | MySQL 8.0+                                                   |
| 构建   | CMake ≥ 3.21（presets），Ninja                               |
| 测试   | GoogleTest v1.15.2，经 FetchContent 拉取                     |

> OpenCV 的 `flann` 组件必须显式声明：OpenCV 4.13 的 dnn 头文件内部用到 `cv::flann` 模板，Release（-O3）会实例化其析构函数，而 dnn 的 CMake 声明没有把它传递出来。

## 目录结构

```
smart_monitor/
├── main.cpp           入口：控制器装配、跨线程类型注册、启动自检、退出收尾
├── view/              界面层，只收集输入、展示输出
├── controller/        用例编排：采集、录制入库、回看检索、设置、用户、磁盘告警
├── model/             设备采集、YOLO 推理、数据结构、持久化仓储
├── util/              与业务无关的组件：视频面板、筛选栏、日期选择、DB 连接、启动自检
├── qss/               Qt 样式表
├── image/             图标与占位图资源
├── sql/               建库脚本（含 7 张表与初始数据）与 ER 图
├── tests/             GTest 单元测试与性能基准 sm_bench
├── CMakePresets.json  Linux / Windows 构建预设
└── doc/               架构地图、用户说明书、模块完成情况等交付文档（本地保留，不入库）
```

依赖方向单向：`view → controller → model → util/外部`。

**线程模型**：主线程负责 UI 与**全部数据库写入**；每个通道一个采集线程（无事件循环，靠停止标志退出）逐帧读流、录制、切换侦测、截图；每个通道一个检测线程跑 YOLO 推理，结果加锁供采集线程读取。跨线程只通过队列信号传值，不共享可变状态；跨线程传递的自定义类型必须在 `main.cpp` 中注册，否则队列连接会静默丢弃。

## 构建

### 依赖准备

- Qt 6.5 及以上（含 Qt Sql 的 MySQL 驱动插件）
- OpenCV 4.x 开发包（需带 dnn 与 flann）
- MySQL 8.0 及以上服务端
- CMake ≥ 3.21、Ninja

Linux 下用发行版包管理器安装上述组件即可；Windows 下使用 Qt 自带的 MinGW 工具链与自编译的 OpenCV。

### Linux

```bash
cmake --preset debug            # Debug，开启 BUILD_TESTING，生成 compile_commands.json
cmake --build --preset debug
./build/Debug/smart_monitor

cmake --preset release          # Release
cmake --build --preset release
```

### Windows

`CMakePresets.json` 里的 `windows-release` / `windows-debug` 预设写死了本机的 Qt、MinGW 与 OpenCV 路径（`D:/Environment/...`），换机器需先改这几项。

```bash
cmake --preset windows-release
cmake --build --preset windows-release
```

## 数据库初始化

1. 导入脚本（脚本开头会 `DROP DATABASE IF EXISTS smart_monitor`，重复执行会清空数据）：

   ```bash
   mysql -u root -p < sql/smart_monitor.sql
   ```

   脚本创建 `smart_monitor` 库、7 张业务表，并写入默认管理员与 4 个通道记录。

2. 在**可执行文件同目录**创建 `db.ini`：

   ```ini
   [mysql]
   host=127.0.0.1
   port=3306
   database=smart_monitor
   user=root
   password=<你的密码>
   ```

   程序按 `QCoreApplication::applicationDirPath() + "/db.ini"` 读取；`host` / `database` / `user` 缺一不可。连接建立后会把会话时区固定为 UTC，展示层统一转本地时间。

## 运行前提

可执行文件同目录需要以下文件：

| 文件              | 说明                                                                 |
| ----------------- | -------------------------------------------------------------------- |
| `db.ini`          | 数据库连接配置，必需                                                 |
| `config.json`     | 存储路径、分段间隔、4 路通道配置；首次运行由「初次设置」对话框生成   |
| `yolov8n.onnx`    | 人体检测模型；**缺失不阻塞启动**，仅禁用移动侦测，预览与普通录制照常 |
| `placeholder.mp4` | 未绑定摄像头的通道播放的占位视频                                     |

启动自检依次检查：数据库可连接 → 7 张必需表齐全 → 存储目录可创建且可写。任一项失败会弹窗指明原因并退出。

首次运行若没有有效 `config.json`，程序先弹出「初次设置」，要求选择存储根目录、分段间隔并配置 4 路通道。

## 存储布局

程序在用户选择的存储根目录下自动创建：

```
<存储根目录>/
├── videos/            正常录像与侦测录像
├── pictures/
│   ├── 手动/          手动截图
│   └── 异常/          移动侦测自动截图
└── logs/              程序运行日志
```

| 类型     | 命名格式                              |
| -------- | ------------------------------------- |
| 正常录像 | `正常_通道X_YYYYMMDDHHMMSS.mp4`       |
| 侦测录像 | `异常_通道X_YYYYMMDDHHMMSS.mp4`       |
| 手动截图 | `手动_通道X_YYYYMMDDHHMMSS.jpg`       |
| 自动截图 | `异常_通道X_YYYYMMDDHHMMSS_1/2/3.jpg` |

文件名同时作为数据库检索记录的名称，程序运行期间不要手动改名或移动这些文件。路径派生规则集中在 `model/storagepaths`，其他层不应自行拼接。

## 测试

```bash
cmake --preset debug                       # 默认 BUILD_TESTING=OFF，preset 已打开
cmake --build --preset debug-tests         # 只构建 sm_tests
ctest --preset debug --output-on-failure   # 或直接运行 build/Debug/sm_tests
```

- `sm_tests`：只编译**不依赖数据库、OpenCV、UI** 的纯逻辑模块（查询条件构建、分页、日志格式化、USB 检测、导出命名等），因此不需要链接 Qt Sql 与 OpenCV。
- `sm_bench`：性能基准，用文件视频复现「四路采集 + 四路推理 + 四路录制」负载，需链接 OpenCV 与 Qt Core。

## 默认账号

| 项目 | 值                              |
| ---- | ------------------------------- |
| 账号 | `admin1`                        |
| 密码 | `123456`（库内以 MD5 密文保存） |
