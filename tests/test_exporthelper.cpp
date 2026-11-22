#include "../util/exporthelper.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QVector>
#include <gtest/gtest.h>

// 导出逻辑全部在 QTemporaryDir 里构造输入，不依赖仓库的 storage/，
// 避免测试随真实数据变化而时好时坏。

namespace {

bool writeFile(const QString& path, const QByteArray& content)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    return file.write(content) == content.size();
}

QString readFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

} // namespace

TEST(IsDirWritableTest, WritableTemporaryDirectory)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());

    QString error;
    EXPECT_TRUE(isDirWritable(dir.path(), &error));
    EXPECT_TRUE(error.isEmpty());
}

TEST(IsDirWritableTest, MissingDirectoryReturnsFalse)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString missing = QDir(dir.path()).filePath(QStringLiteral("no_such_dir"));

    QString error;
    EXPECT_FALSE(isDirWritable(missing, &error));
    EXPECT_FALSE(error.isEmpty());
}

TEST(IsDirWritableTest, RegularFileIsNotWritableDirectory)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString filePath = QDir(dir.path()).filePath(QStringLiteral("a.txt"));
    ASSERT_TRUE(writeFile(filePath, "x"));

    EXPECT_FALSE(isDirWritable(filePath));
}

TEST(ExportFilesTest, AllFilesExportedAndProgressCounted)
{
    QTemporaryDir sourceDir;
    QTemporaryDir targetDir;
    ASSERT_TRUE(sourceDir.isValid());
    ASSERT_TRUE(targetDir.isValid());

    const QStringList sources{
        QDir(sourceDir.path()).filePath(QStringLiteral("a.jpg")),
        QDir(sourceDir.path()).filePath(QStringLiteral("b.jpg")),
        QDir(sourceDir.path()).filePath(QStringLiteral("c.jpg")),
    };
    for (const QString& source : sources) {
        ASSERT_TRUE(writeFile(source, "content"));
    }

    QVector<QPair<int, int>> progress;
    const ExportReport report =
        exportFiles(sources, targetDir.path(), [&progress](int done, int total) {
            progress.append(qMakePair(done, total));
        });

    EXPECT_EQ(report.successCount, 3);
    EXPECT_TRUE(report.failedFiles.isEmpty());
    EXPECT_EQ(report.exportedPaths.size(), 3);
    // 每个文件处理完回调一次，且最后一次的 done 必须等于总数
    EXPECT_EQ(progress.size(), sources.size());
    EXPECT_EQ(progress.last().first, sources.size());
    EXPECT_EQ(progress.last().second, sources.size());

    EXPECT_EQ(readFile(QDir(targetDir.path()).filePath(QStringLiteral("a.jpg"))),
              QStringLiteral("content"));
}

TEST(ExportFilesTest, MissingSourceIsReportedButOthersContinue)
{
    QTemporaryDir sourceDir;
    QTemporaryDir targetDir;
    ASSERT_TRUE(sourceDir.isValid());
    ASSERT_TRUE(targetDir.isValid());

    const QString existing = QDir(sourceDir.path()).filePath(QStringLiteral("ok.jpg"));
    ASSERT_TRUE(writeFile(existing, "ok"));
    const QString missing = QDir(sourceDir.path()).filePath(QStringLiteral("gone.jpg"));

    int progressCalls = 0;
    const ExportReport report = exportFiles({existing, missing}, targetDir.path(),
                                            [&progressCalls](int, int) { ++progressCalls; });

    EXPECT_EQ(report.successCount, 1);
    ASSERT_EQ(report.failedFiles.size(), 1);
    EXPECT_EQ(report.failedFiles.at(0), QStringLiteral("gone.jpg"));
    EXPECT_EQ(progressCalls, 2);
}

TEST(ExportFilesTest, DuplicateNameGetsSuffixAndNeverOverwrites)
{
    QTemporaryDir sourceDir;
    QTemporaryDir targetDir;
    ASSERT_TRUE(sourceDir.isValid());
    ASSERT_TRUE(targetDir.isValid());

    const QString source = QDir(sourceDir.path()).filePath(QStringLiteral("x.txt"));
    ASSERT_TRUE(writeFile(source, "new"));
    const QString existingTarget = QDir(targetDir.path()).filePath(QStringLiteral("x.txt"));
    ASSERT_TRUE(writeFile(existingTarget, "old"));

    const ExportReport report = exportFiles({source}, targetDir.path());

    EXPECT_EQ(report.successCount, 1);
    ASSERT_EQ(report.exportedPaths.size(), 1);
    // 后缀加在扩展名前，且原文件内容保持不动
    EXPECT_EQ(QFileInfo(report.exportedPaths.at(0)).fileName(), QStringLiteral("x_1.txt"));
    EXPECT_EQ(readFile(existingTarget), QStringLiteral("old"));
    EXPECT_EQ(readFile(report.exportedPaths.at(0)), QStringLiteral("new"));
}

TEST(ExportFilesTest, DuplicateNamesWithinOneBatchDoNotCollide)
{
    QTemporaryDir firstDir;
    QTemporaryDir secondDir;
    QTemporaryDir targetDir;
    ASSERT_TRUE(firstDir.isValid());
    ASSERT_TRUE(secondDir.isValid());
    ASSERT_TRUE(targetDir.isValid());

    const QString first = QDir(firstDir.path()).filePath(QStringLiteral("same.jpg"));
    const QString second = QDir(secondDir.path()).filePath(QStringLiteral("same.jpg"));
    ASSERT_TRUE(writeFile(first, "first"));
    ASSERT_TRUE(writeFile(second, "second"));

    const ExportReport report = exportFiles({first, second}, targetDir.path());

    EXPECT_EQ(report.successCount, 2);
    ASSERT_EQ(report.exportedPaths.size(), 2);
    EXPECT_EQ(readFile(QDir(targetDir.path()).filePath(QStringLiteral("same.jpg"))),
              QStringLiteral("first"));
    EXPECT_EQ(readFile(QDir(targetDir.path()).filePath(QStringLiteral("same_1.jpg"))),
              QStringLiteral("second"));
}

TEST(ExportFilesTest, UnwritableTargetFailsWholeBatchWithProgress)
{
    QTemporaryDir sourceDir;
    QTemporaryDir targetRoot;
    ASSERT_TRUE(sourceDir.isValid());
    ASSERT_TRUE(targetRoot.isValid());

    const QString source = QDir(sourceDir.path()).filePath(QStringLiteral("a.jpg"));
    ASSERT_TRUE(writeFile(source, "a"));
    // 不存在的目标目录必然不可写
    const QString missingTarget = QDir(targetRoot.path()).filePath(QStringLiteral("missing"));

    int progressCalls = 0;
    const ExportReport report = exportFiles({source}, missingTarget,
                                            [&progressCalls](int, int) { ++progressCalls; });

    EXPECT_EQ(report.successCount, 0);
    ASSERT_EQ(report.failedFiles.size(), 1);
    EXPECT_EQ(report.failedFiles.at(0), QStringLiteral("a.jpg"));
    EXPECT_EQ(progressCalls, 1);
}
