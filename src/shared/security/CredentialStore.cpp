// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/security/CredentialStore.h"

#include "shared/domain/JsonUtils.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTimer>
#include <qt6keychain/keychain.h>

#include <nlohmann/json.hpp>

#include <string>

namespace btsearcher {
namespace {

constexpr int kKeychainTimeoutMs = 3000;

bool runKeychainJob(QKeychain::Job& job) {
    if (!QCoreApplication::instance()) {
        return false;
    }

    QEventLoop loop;
    bool finished = false;
    QObject::connect(&job, &QKeychain::Job::finished, &loop, [&](QKeychain::Job*) {
        finished = true;
        loop.quit();
    });

    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);

    job.setAutoDelete(false);
    timeout.start(kKeychainTimeoutMs);
    job.start();
    if (!finished) {
        loop.exec();
    }
    return finished;
}

} // namespace

CredentialStore::CredentialStore(QString serviceName) : m_serviceName(std::move(serviceName)) {}

void CredentialStore::setFallbackPath(const QString& path) {
    m_fallbackPath = path;
}

QString CredentialStore::fallbackPath() const {
    return effectiveFallbackPath();
}

void CredentialStore::setForceFallback(bool force) noexcept {
    m_forceFallback = force;
}

bool CredentialStore::forceFallback() const noexcept {
    return m_forceFallback;
}

QString CredentialStore::effectiveFallbackPath() const {
    if (!m_fallbackPath.isEmpty()) {
        return m_fallbackPath;
    }
    const QString configDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return QDir(configDir).filePath(QStringLiteral("secrets.json"));
}

std::expected<QString, QString> CredentialStore::readFromFallback(const QString& key) const {
    QFile file(effectiveFallbackPath());
    if (!file.exists()) {
        return std::unexpected(QStringLiteral("Secret not found: %1").arg(key));
    }
    if (!file.open(QIODevice::ReadOnly)) {
        return std::unexpected(QStringLiteral("Failed to open fallback secret store: %1").arg(file.errorString()));
    }

    const QByteArray raw = file.readAll();
    const nlohmann::json doc = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size(), nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return std::unexpected(QStringLiteral("Corrupted fallback secret store"));
    }

    const std::string keyUtf8 = key.toStdString();
    const auto it = doc.find(keyUtf8);
    if (it == doc.end()) {
        return std::unexpected(QStringLiteral("Secret not found: %1").arg(key));
    }
    return jsonString(*it);
}

std::expected<void, QString> CredentialStore::writeToFallback(const QString& key, const QString& value) const {
    const QString path = effectiveFallbackPath();
    const QFileInfo info(path);
    if (!info.dir().exists() && !QDir().mkpath(info.dir().absolutePath())) {
        return std::unexpected(
            QStringLiteral("Failed to create secret store directory: %1").arg(info.dir().absolutePath()));
    }

    nlohmann::json obj = nlohmann::json::object();
    QFile existing(path);
    if (existing.exists() && existing.open(QIODevice::ReadOnly)) {
        const QByteArray raw = existing.readAll();
        const nlohmann::json doc = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size(), nullptr, false);
        if (!doc.is_discarded() && doc.is_object()) {
            obj = doc;
        }
        existing.close();
    }

    obj[key.toStdString()] = value.toStdString();

    QFile out(path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return std::unexpected(QStringLiteral("Failed to write fallback secret store: %1").arg(out.errorString()));
    }
    const std::string dumped = obj.dump(2);
    const QByteArray payload(dumped.data(), static_cast<qsizetype>(dumped.size()));
    if (out.write(payload) != payload.size()) {
        return std::unexpected(QStringLiteral("Short write to fallback secret store"));
    }
    out.close();

    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return {};
}

std::expected<void, QString> CredentialStore::deleteFromFallback(const QString& key) const {
    const QString path = effectiveFallbackPath();
    QFile file(path);
    if (!file.exists()) {
        return {};
    }
    if (!file.open(QIODevice::ReadOnly)) {
        return std::unexpected(QStringLiteral("Failed to read fallback secret store: %1").arg(file.errorString()));
    }

    nlohmann::json obj = nlohmann::json::object();
    const QByteArray raw = file.readAll();
    file.close();
    const nlohmann::json doc = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size(), nullptr, false);
    if (!doc.is_discarded() && doc.is_object()) {
        obj = doc;
    }

    const std::string keyUtf8 = key.toStdString();
    if (!obj.contains(keyUtf8)) {
        return {};
    }
    obj.erase(keyUtf8);

    QFile out(path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return std::unexpected(QStringLiteral("Failed to update fallback secret store: %1").arg(out.errorString()));
    }
    const std::string dumped = obj.dump(2);
    out.write(dumped.data(), static_cast<qsizetype>(dumped.size()));
    out.close();
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return {};
}

std::expected<QString, QString> CredentialStore::readSecret(const QString& key) const {
    if (key.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Secret key cannot be empty"));
    }

    if (!m_forceFallback) {
        QKeychain::ReadPasswordJob job(m_serviceName);
        job.setKey(key);
        if (runKeychainJob(job)) {
            if (job.error() == QKeychain::NoError) {
                return job.textData();
            }
            if (job.error() == QKeychain::EntryNotFound) {
                if (auto fallback = readFromFallback(key); fallback.has_value()) {
                    return fallback;
                }
                return std::unexpected(QStringLiteral("Secret not found: %1").arg(key));
            }
        }
    }

    return readFromFallback(key);
}

std::expected<void, QString> CredentialStore::writeSecret(const QString& key, const QString& value) {
    if (key.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Secret key cannot be empty"));
    }

    if (!m_forceFallback) {
        QKeychain::WritePasswordJob job(m_serviceName);
        job.setKey(key);
        job.setTextData(value);
        if (runKeychainJob(job) && job.error() == QKeychain::NoError) {
            if (const auto cleanup = deleteFromFallback(key); !cleanup.has_value()) {
            }
            return {};
        }
    }

    return writeToFallback(key, value);
}

std::expected<void, QString> CredentialStore::deleteSecret(const QString& key) {
    if (key.trimmed().isEmpty()) {
        return std::unexpected(QStringLiteral("Secret key cannot be empty"));
    }

    if (!m_forceFallback) {
        QKeychain::DeletePasswordJob job(m_serviceName);
        job.setKey(key);
        (void)runKeychainJob(job);
    }

    return deleteFromFallback(key);
}

} // namespace btsearcher
