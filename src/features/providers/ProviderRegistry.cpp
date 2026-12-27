// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/ProviderRegistry.h"

#include "features/providers/aggregator/KnabenProvider.h"
#include "features/providers/aggregator/SolidTorrentsProvider.h"
#include "features/providers/aggregator/TorrentsCsvProvider.h"
#include "features/providers/anime/AnimeRssProvider.h"
#include "features/providers/anime/MikanProvider.h"
#include "features/providers/books/InternetArchiveProvider.h"
#include "features/providers/books/LibGenProvider.h"
#include "features/providers/games/ByrutGameProvider.h"
#include "features/providers/games/DodiProvider.h"
#include "features/providers/games/FitGirlProvider.h"
#include "features/providers/nyaa/NyaaProvider.h"
#include "features/providers/piratebay/PirateBayProvider.h"
#include "features/providers/rutracker/RuTrackerProvider.h"
#include "features/providers/torznab/TorznabProvider.h"
#include "features/providers/tv/EztvProvider.h"
#include "features/providers/x1337/Provider1337x.h"
#include "features/providers/yts/YtsProvider.h"

#include <QSet>

namespace btsearcher {

ProviderRegistry::ProviderRegistry() {
    m_builtinProviders.reserve(18);
    m_builtinProviders.push_back(std::make_shared<RuTrackerProvider>());
    m_builtinProviders.push_back(std::make_shared<PirateBayProvider>());
    m_builtinProviders.push_back(std::make_shared<YtsProvider>());
    m_builtinProviders.push_back(std::make_shared<Provider1337x>());
    m_builtinProviders.push_back(std::make_shared<EztvProvider>());
    m_builtinProviders.push_back(std::make_shared<NyaaProvider>());
    m_builtinProviders.push_back(std::make_shared<MikanProvider>());
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::dmhySpec()));
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::acgnxSpec()));
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::animeGardenSpec()));
    m_builtinProviders.push_back(std::make_shared<LibGenProvider>());
    m_builtinProviders.push_back(std::make_shared<InternetArchiveProvider>());
    m_builtinProviders.push_back(std::make_shared<FitGirlProvider>());
    m_builtinProviders.push_back(std::make_shared<ByrutGameProvider>());
    m_builtinProviders.push_back(std::make_shared<DodiProvider>());
    m_builtinProviders.push_back(std::make_shared<KnabenProvider>());
    m_builtinProviders.push_back(std::make_shared<TorrentsCsvProvider>());
    m_builtinProviders.push_back(std::make_shared<SolidTorrentsProvider>());
}

void ProviderRegistry::syncWithSettings(const AppSettings& settings) {
    m_dynamicProviders.clear();
    m_dynamicProviders.reserve(static_cast<std::size_t>(settings.torznabSites.size()));

    QSet<QString> seenIds;
    for (const auto& builtin : m_builtinProviders) {
        seenIds.insert(builtin->id());
    }

    for (const SiteConfig& site : settings.torznabSites) {
        auto provider = std::make_shared<TorznabProvider>(site);
        const QString providerId = provider->id();
        if (seenIds.contains(providerId)) {
            continue;
        }
        seenIds.insert(providerId);
        m_dynamicProviders.push_back(std::move(provider));
    }
}

std::vector<std::shared_ptr<ISiteProvider>> ProviderRegistry::allProviders() const {
    std::vector<std::shared_ptr<ISiteProvider>> combined;
    combined.reserve(m_builtinProviders.size() + m_dynamicProviders.size());
    combined.insert(combined.end(), m_builtinProviders.begin(), m_builtinProviders.end());
    combined.insert(combined.end(), m_dynamicProviders.begin(), m_dynamicProviders.end());
    return combined;
}

std::shared_ptr<ISiteProvider> ProviderRegistry::findById(const QString& id) const {
    for (const auto& provider : m_builtinProviders) {
        if (provider->id() == id) {
            return provider;
        }
    }
    for (const auto& provider : m_dynamicProviders) {
        if (provider->id() == id) {
            return provider;
        }
    }
    return nullptr;
}

} // namespace btsearcher
