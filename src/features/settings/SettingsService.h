// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"
#include "shared/net/HttpClient.h"
#include "shared/security/CredentialStore.h"

#include <QList>
#include <QObject>
#include <QString>

#include <expected>

namespace btsearcher {

struct SiteCredentials {
    QString username;
    QString password;

    bool operator==(const SiteCredentials&) const = default;
};

class SettingsService : public QObject {
    Q_OBJECT

public:
    explicit SettingsService(CredentialStore& credentials, QString customIniPath = {}, QObject* parent = nullptr);
    ~SettingsService() override = default;

    [[nodiscard]] static QList<SiteConfig> defaultSiteConfigs();

    AppSettings load();
    void save(const AppSettings& settings);
    [[nodiscard]] AppSettings current() const;

    void applyProxy(HttpClient& http) const;

    [[nodiscard]] SiteCredentials loadRuTrackerCredentials() const;
    [[nodiscard]] std::expected<void, QString> saveRuTrackerCredentials(const QString& username,
                                                                        const QString& password);
    [[nodiscard]] std::expected<void, QString> clearRuTrackerCredentials();

signals:
    void settingsChanged(const AppSettings& settings);

private:
    void writeOrDeleteSecret(const QString& key, const QString& value);
    [[nodiscard]] QString readSecretOrEmpty(const QString& key) const;
    [[nodiscard]] static QString torznabApiKeySecret(const QString& siteId);

    CredentialStore& m_credentials;
    QString m_customIniPath;
    AppSettings m_current;
};

} // namespace btsearcher
