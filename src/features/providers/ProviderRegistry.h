// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"
#include "shared/domain/SiteConfig.h"

#include <QString>

#include <memory>
#include <vector>

namespace btsearcher {

class ProviderRegistry {
public:
    ProviderRegistry();

    void syncWithSettings(const AppSettings& settings);
    [[nodiscard]] std::vector<std::shared_ptr<ISiteProvider>> allProviders() const;
    [[nodiscard]] std::shared_ptr<ISiteProvider> findById(const QString& id) const;

private:
    std::vector<std::shared_ptr<ISiteProvider>> m_builtinProviders;
    std::vector<std::shared_ptr<ISiteProvider>> m_dynamicProviders;
};

} // namespace btsearcher
