// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QString>

#include <memory>
#include <spdlog/logger.h>
#include <spdlog/spdlog.h>

namespace btsearcher {

class Logger {
public:
    static void initialize(const QString& logFilePath = {}, bool verbose = false);
    [[nodiscard]] static std::shared_ptr<spdlog::logger> instance();

    static void debug(const QString& component, const QString& message);
    static void info(const QString& component, const QString& message);
    static void warn(const QString& component, const QString& message);
    static void error(const QString& component, const QString& message);
};

} // namespace btsearcher
