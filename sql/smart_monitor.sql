DROP DATABASE IF EXISTS smart_monitor;
CREATE DATABASE IF NOT EXISTS smart_monitor
    DEFAULT CHARACTER SET utf8mb4
    DEFAULT COLLATE utf8mb4_0900_ai_ci;

USE smart_monitor;

-- 1. 管理员表（§3.1 登录/退出）
CREATE TABLE user
(
    user_id      INT UNSIGNED    NOT NULL AUTO_INCREMENT COMMENT '用户ID',
    username     VARCHAR(10)     NOT NULL                COMMENT '账号（6-10位数字或字母）',
    password     CHAR(32)        NOT NULL                COMMENT '密码（MD5密文，6-8位明文哈希后存储）',
    create_time  DATETIME        NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '创建时间',
    PRIMARY KEY (user_id),
    UNIQUE KEY uk_username (username)
) ENGINE = InnoDB COMMENT ='用户';

-- 2. 摄像头通道表（§3.6 通道命名与归属）
CREATE TABLE camera_channel
(
    channel_id   TINYINT UNSIGNED NOT NULL AUTO_INCREMENT COMMENT '通道ID（1-4）',
    channel_name VARCHAR(32)      NOT NULL                COMMENT '通道标识（通道1...通道4）',
    camera_name  VARCHAR(64)      NOT NULL DEFAULT ''     COMMENT '摄像头名称（如：客厅摄像头）',
    is_online    TINYINT(1)       NOT NULL DEFAULT 0      COMMENT '是否在线：0=离线（播占位视频）1=在线',
    create_time  DATETIME         NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '创建时间',
    update_time  DATETIME         NOT NULL DEFAULT CURRENT_TIMESTAMP
                              ON UPDATE CURRENT_TIMESTAMP      COMMENT '更新时间',
    PRIMARY KEY (channel_id)
) ENGINE = InnoDB COMMENT ='摄像头通道';

-- 3. 视频表（§3.3 本地数据存储与回放：正常录制 + 侦测录制）
CREATE TABLE video
(
    video_id       INT UNSIGNED  NOT NULL AUTO_INCREMENT COMMENT '视频ID',
    video_name     VARCHAR(128)  NOT NULL                COMMENT '视频文件名（如：异常_通道1_20260127143000）',
    video_path     VARCHAR(512)  NOT NULL                COMMENT '视频存储绝对路径（H.264）',
    video_duration INT UNSIGNED  NOT NULL DEFAULT 0      COMMENT '时长（秒，暂定1分钟/段）',
    create_time    DATETIME      NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '录制时间（=检索用的时间字段）',
    video_type     TINYINT       NOT NULL DEFAULT 0      COMMENT '类型：0=正常录制 1=移动目标侦测录制',
    channel_id     TINYINT UNSIGNED NOT NULL            COMMENT '所属通道',
    PRIMARY KEY (video_id),
    CONSTRAINT fk_video_channel FOREIGN KEY (channel_id)
        REFERENCES camera_channel (channel_id)
) ENGINE = InnoDB COMMENT ='视频';

-- 4. 异常事件表（§3.4 移动目标侦测，§3.7 异常日志）
--    一次事件 = 3张截图 + 1段侦测视频
CREATE TABLE abnormal_event
(
    event_id    INT UNSIGNED  NOT NULL AUTO_INCREMENT COMMENT '事件ID',
    channel_id  TINYINT UNSIGNED NOT NULL            COMMENT '触发通道',
    trigger_time DATETIME     NOT NULL                COMMENT '触发时间',
    event_type  VARCHAR(32)   NOT NULL DEFAULT 'motion' COMMENT '事件类型（motion=移动目标侦测）',
    image_count TINYINT UNSIGNED NOT NULL DEFAULT 3   COMMENT '关联图片数量',
    video_path  VARCHAR(512)           DEFAULT NULL  COMMENT '关联侦测视频路径（录制失败时为NULL）',
    PRIMARY KEY (event_id),
    CONSTRAINT fk_event_channel FOREIGN KEY (channel_id)
        REFERENCES camera_channel (channel_id)
) ENGINE = InnoDB COMMENT ='异常事件';

-- 5. 特征图片表（§3.5 截图：自动截图3张 + 手动截图）
--    event_id 为 NULL 表示手动截图
CREATE TABLE feature_image
(
    image_id   INT UNSIGNED  NOT NULL AUTO_INCREMENT COMMENT '图片ID',
    image_name VARCHAR(128)  NOT NULL                COMMENT '图片文件名（异常_通道X_时间戳_1/2/3 或 手动_通道X_时间戳）',
    image_path VARCHAR(512)  NOT NULL                COMMENT '图片存储绝对路径',
    create_time DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '拍摄时间',
    image_type TINYINT       NOT NULL DEFAULT 0      COMMENT '类型：0=手动截图 1=异常自动截图',
    channel_id TINYINT UNSIGNED NOT NULL            COMMENT '所属通道',
    event_id   INT UNSIGNED           DEFAULT NULL  COMMENT '所属异常事件（NULL=手动截图）',
    PRIMARY KEY (image_id),
    CONSTRAINT fk_image_channel FOREIGN KEY (channel_id)
        REFERENCES camera_channel (channel_id),
    CONSTRAINT fk_image_event FOREIGN KEY (event_id)
        REFERENCES abnormal_event (event_id)
        ON DELETE SET NULL
) ENGINE = InnoDB COMMENT ='特征图片';

-- 6. 操作日志表（§3.7 操作日志：记录人/时间/功能）
CREATE TABLE operation_log
(
    log_id      BIGINT UNSIGNED NOT NULL AUTO_INCREMENT COMMENT '日志ID',
    user_id     INT UNSIGNED    NOT NULL               COMMENT '操作员',
    action      VARCHAR(128)    NOT NULL               COMMENT '操作功能（登录、查看回放、截图、删除...）',
    create_time DATETIME        NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '操作时间',
    PRIMARY KEY (log_id),
    CONSTRAINT fk_log_user FOREIGN KEY (user_id)
        REFERENCES user (user_id)
) ENGINE = InnoDB COMMENT ='操作日志';

-- 7. 系统异常日志表（§3.3 磁盘空间告警等系统级异常）
--    与 abnormal_event 区分：这里记录与通道/媒体无关的系统异常
CREATE TABLE exception_log
(
    log_id      BIGINT UNSIGNED NOT NULL AUTO_INCREMENT COMMENT '异常日志ID',
    log_type    VARCHAR(32)     NOT NULL               COMMENT '异常类型（disk_low=磁盘空间低）',
    message     VARCHAR(512)    NOT NULL               COMMENT '异常描述',
    create_time DATETIME        NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '发生时间',
    PRIMARY KEY (log_id)
) ENGINE = InnoDB COMMENT ='系统异常日志';

-- 初始化数据

-- 默认管理员（密码明文 123456 → MD5）
INSERT INTO user (username, password) VALUES
('admin1', MD5('123456'));

-- 4 个通道（对应设置页"virtual camera 通道1-4"）
INSERT INTO camera_channel (channel_id, channel_name, camera_name, is_online) VALUES
(1, '通道1', '客厅摄像头', 0),
(2, '通道2', '书房摄像头', 0),
(3, '通道3', '测试通道名', 0),
(4, '通道4', '测试通道名', 0);

-- 已有库升级（本文件开头会 DROP DATABASE，重新初始化时无需执行）：
-- abnormal_event 新增事件类型列，历史数据默认为 motion
-- ALTER TABLE abnormal_event
--     ADD COLUMN event_type VARCHAR(32) NOT NULL DEFAULT 'motion'
--     COMMENT '事件类型（motion=移动目标侦测）' AFTER trigger_time;
