// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/ProviderRegistry.h"

#include "features/providers/aggregator/Bt4gProvider.h"
#include "features/providers/aggregator/KnabenProvider.h"
#include "features/providers/aggregator/LimeTorrentsProvider.h"
#include "features/providers/aggregator/SolidTorrentsProvider.h"
#include "features/providers/aggregator/TorrentsCsvProvider.h"
#include "features/providers/anime/AnimeRssProvider.h"
#include "features/providers/anime/MikanProvider.h"
#include "features/providers/anime/SubsPleaseProvider.h"
#include "features/providers/books/AudiobookBayProvider.h"
#include "features/providers/books/GutenbergProvider.h"
#include "features/providers/books/InternetArchiveProvider.h"
#include "features/providers/books/LibriVoxProvider.h"
#include "features/providers/games/ByXatabProvider.h"
#include "features/providers/games/ByrutGameProvider.h"
#include "features/providers/games/DodiProvider.h"
#include "features/providers/games/FitGirlProvider.h"
#include "features/providers/nyaa/NyaaProvider.h"
#include "features/providers/piratebay/PirateBayProvider.h"
#include "features/providers/torznab/TorznabProvider.h"
#include "features/providers/tv/EztvProvider.h"
#include "features/providers/yts/YtsProvider.h"

#include <QSet>

namespace btsearcher {

ProviderRegistry::ProviderRegistry() {
    m_builtinProviders.reserve(27);
    // Movies & TV
    m_builtinProviders.push_back(std::make_shared<YtsProvider>());
    m_builtinProviders.push_back(std::make_shared<EztvProvider>());
    // Anime
    m_builtinProviders.push_back(std::make_shared<NyaaProvider>(NyaaProvider::standardSpec()));
    m_builtinProviders.push_back(std::make_shared<MikanProvider>());
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::dmhySpec()));
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::acgnxSpec()));
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::animeGardenSpec()));
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::acgRipSpec()));
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::kissSubSpec()));
    m_builtinProviders.push_back(std::make_shared<SubsPleaseProvider>());
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::tokyoToshoSpec()));
    // Games
    m_builtinProviders.push_back(std::make_shared<FitGirlProvider>());
    m_builtinProviders.push_back(std::make_shared<DodiProvider>());
    m_builtinProviders.push_back(std::make_shared<ByrutGameProvider>());
    m_builtinProviders.push_back(std::make_shared<ByXatabProvider>());
    // Books & Audiobooks
    m_builtinProviders.push_back(std::make_shared<InternetArchiveProvider>());
    m_builtinProviders.push_back(std::make_shared<GutenbergProvider>());
    m_builtinProviders.push_back(std::make_shared<LibriVoxProvider>());
    m_builtinProviders.push_back(std::make_shared<AudiobookBayProvider>());
    // General & Aggregators
    m_builtinProviders.push_back(std::make_shared<PirateBayProvider>());
    m_builtinProviders.push_back(std::make_shared<KnabenProvider>());
    m_builtinProviders.push_back(std::make_shared<TorrentsCsvProvider>());
    m_builtinProviders.push_back(std::make_shared<SolidTorrentsProvider>(SolidTorrentsProvider::solidTorrentsSpec()));
    m_builtinProviders.push_back(std::make_shared<SolidTorrentsProvider>(SolidTorrentsProvider::bitSearchSpec()));
    m_builtinProviders.push_back(std::make_shared<Bt4gProvider>());
    m_builtinProviders.push_back(std::make_shared<LimeTorrentsProvider>());
    // NSFW (disabled by default in SettingsService)
    m_builtinProviders.push_back(std::make_shared<NyaaProvider>(NyaaProvider::sukebeiSpec()));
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
