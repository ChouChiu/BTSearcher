// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/logging/Logger.h"

#include <QDir>
#include <QFileInfo>

#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>

#include <cstdio>
#include <mutex>
#include <vector>

namespace btsearcher {
namespace {

std::mutex& loggerMutex() {
    static std::mutex mutex;
    return mutex;
}

std::shared_ptr<spdlog::logger>& globalLogger() {
    static std::shared_ptr<spdlog::logger> logger;
    return logger;
}

std::shared_ptr<spdlog::logger> createDefaultLogger() {
    auto sink = std::make_shared<spdlog::sinks::stderr_color_sink_mt>();
    sink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] %v");
    auto logger = std::make_shared<spdlog::logger>("btsearcher", sink);
    logger->set_level(spdlog::level::warn);
    return logger;
}

} // namespace

void Logger::initialize(const QString& logFilePath, bool verbose) {
    std::scoped_lock lock(loggerMutex());

    std::vector<spdlog::sink_ptr> sinks;
    auto consoleSink = std::make_shared<spdlog::sinks::stderr_color_sink_mt>();
    consoleSink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] %v");
    sinks.push_back(std::move(consoleSink));

    const QString trimmedPath = logFilePath.trimmed();
    if (!trimmedPath.isEmpty()) {
        const QFileInfo fi(trimmedPath);
        QDir().mkpath(fi.absolutePath());
        try {
            constexpr std::size_t kMaxFileBytes = 2U * 1024U * 1024U;
            constexpr std::size_t kMaxFiles = 3U;
            auto fileSink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(trimmedPath.toStdString(),
                                                                                   kMaxFileBytes, kMaxFiles);
            fileSink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
            sinks.push_back(std::move(fileSink));
        } catch (const spdlog::spdlog_ex& ex) {
            (void)std::fprintf(stderr, "[BTSearcher] Rotating file logger disabled: %s\n", ex.what());
        }
    }

    auto logger = std::make_shared<spdlog::logger>("btsearcher", sinks.begin(), sinks.end());
    logger->set_level(verbose ? spdlog::level::debug : spdlog::level::info);
    logger->flush_on(spdlog::level::warn);
    globalLogger() = std::move(logger);
}

std::shared_ptr<spdlog::logger> Logger::instance() {
    std::scoped_lock lock(loggerMutex());
    auto& logger = globalLogger();
    if (!logger) {
        logger = createDefaultLogger();
    }
    return logger;
}

void Logger::debug(const QString& component, const QString& message) {
    const auto logger = instance();
    logger->debug("[{}] {}", component.toStdString(), message.toStdString());
}

void Logger::info(const QString& component, const QString& message) {
    const auto logger = instance();
    logger->info("[{}] {}", component.toStdString(), message.toStdString());
}

void Logger::warn(const QString& component, const QString& message) {
    const auto logger = instance();
    logger->warn("[{}] {}", component.toStdString(), message.toStdString());
}

void Logger::error(const QString& component, const QString& message) {
    const auto logger = instance();
    logger->error("[{}] {}", component.toStdString(), message.toStdString());
}

} // namespace btsearcher
