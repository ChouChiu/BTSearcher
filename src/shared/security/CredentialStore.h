// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QString>

#include <expected>

namespace btsearcher {

class CredentialStore {
public:
    static constexpr const char* kServiceName = "io.github.btsearcher";

    explicit CredentialStore(QString serviceName = QString::fromLatin1(kServiceName));

    void setFallbackPath(const QString& path);
    [[nodiscard]] QString fallbackPath() const;

    void setForceFallback(bool force) noexcept;
    [[nodiscard]] bool forceFallback() const noexcept;

    [[nodiscard]] std::expected<QString, QString> readSecret(const QString& key) const;
    [[nodiscard]] std::expected<void, QString> writeSecret(const QString& key, const QString& value);
    [[nodiscard]] std::expected<void, QString> deleteSecret(const QString& key);

private:
    [[nodiscard]] QString effectiveFallbackPath() const;
    [[nodiscard]] std::expected<QString, QString> readFromFallback(const QString& key) const;
    [[nodiscard]] std::expected<void, QString> writeToFallback(const QString& key, const QString& value) const;
    [[nodiscard]] std::expected<void, QString> deleteFromFallback(const QString& key) const;

    QString m_serviceName;
    QString m_fallbackPath;
    bool m_forceFallback = false;
};

} // namespace btsearcher
