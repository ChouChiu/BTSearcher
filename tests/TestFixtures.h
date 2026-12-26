// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QString>

#include <gtest/gtest.h>

namespace btsearcher::test {

inline QByteArray loadFixtureBytes(const QString& relativeName) {
    const QString path = QDir(QStringLiteral(TEST_FIXTURES_DIR)).filePath(relativeName);
    QFile file(path);
    EXPECT_TRUE(file.open(QIODevice::ReadOnly))
        << "Failed to open fixture: " << path.toStdString();
    return file.readAll();
}

} // namespace btsearcher::test
