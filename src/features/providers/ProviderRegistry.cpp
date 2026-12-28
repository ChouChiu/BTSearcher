// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/ProviderRegistry.h"

#include "features/providers/aggregator/Bt4gProvider.h"
#include "features/providers/aggregator/KnabenProvider.h"
#include "features/providers/aggregator/LimeTorrentsProvider.h"
#include "features/providers/aggregator/MegaPeerProvider.h"
#include "features/providers/aggregator/RuTorProvider.h"
#include "features/providers/aggregator/SolidTorrentsProvider.h"
#include "features/providers/aggregator/TheRarbgProvider.h"
#include "features/providers/aggregator/TorrentDownloadsProvider.h"
#include "features/providers/aggregator/TorrentsCsvProvider.h"
#include "features/providers/anime/AniBtProvider.h"
#include "features/providers/anime/AniRipProvider.h"
#include "features/providers/anime/AnimeRssProvider.h"
#include "features/providers/anime/AnimeToshoProvider.h"
#include "features/providers/anime/BangumiMoeProvider.h"
#include "features/providers/anime/DmhyProvider.h"
#include "features/providers/anime/MikanProvider.h"
#include "features/providers/anime/NekoBtProvider.h"
#include "features/providers/anime/SeaDexProvider.h"
#include "features/providers/anime/SubsPleaseProvider.h"
#include "features/providers/anime/TsukihimeProvider.h"
#include "features/providers/books/ArxivProvider.h"
#include "features/providers/books/AudiobookBayProvider.h"
#include "features/providers/books/GutenbergProvider.h"
#include "features/providers/books/InternetArchiveProvider.h"
#include "features/providers/books/LibGenProvider.h"
#include "features/providers/books/LibriVoxProvider.h"
#include "features/providers/books/MangaDexProvider.h"
#include "features/providers/books/OpenLibraryProvider.h"
#include "features/providers/books/StandardEbooksProvider.h"
#include "features/providers/books/WikisourceProvider.h"
#include "features/providers/common/WordPressPostProvider.h"
#include "features/providers/games/ByXatabProvider.h"
#include "features/providers/games/ByrutGameProvider.h"
#include "features/providers/games/HShopProvider.h"
#include "features/providers/games/VimmsLairProvider.h"
#include "features/providers/music/CcMixterProvider.h"
#include "features/providers/music/FreeMusicArchiveProvider.h"
#include "features/providers/music/NnmClubProvider.h"
#include "features/providers/music/OpenGameArtProvider.h"
#include "features/providers/nyaa/NyaaProvider.h"
#include "features/providers/piratebay/PirateBayProvider.h"
#include "features/providers/software/AcademicTorrentsProvider.h"
#include "features/providers/software/DistroWatchProvider.h"
#include "features/providers/software/FDroidProvider.h"
#include "features/providers/software/FlathubProvider.h"
#include "features/providers/software/HuggingFaceDatasetsProvider.h"
#include "features/providers/software/LinuxTrackerProvider.h"
#include "features/providers/software/ZenodoProvider.h"
#include "features/providers/torznab/TorznabProvider.h"
#include "features/providers/tv/EztvProvider.h"
#include "features/providers/tv/PublicDomainTorrentsProvider.h"
#include "features/providers/tv/SepiaSearchProvider.h"
#include "features/providers/tv/ShowRssProvider.h"
#include "features/providers/tv/TorrentioProvider.h"
#include "features/providers/tv/YyetsProvider.h"
#include "features/providers/yts/YtsProvider.h"

#include <QSet>

namespace btsearcher {

ProviderRegistry::ProviderRegistry() {
    m_builtinProviders.reserve(66);
    m_builtinProviders.push_back(std::make_shared<YtsProvider>());
    m_builtinProviders.push_back(std::make_shared<EztvProvider>());
    m_builtinProviders.push_back(std::make_shared<ShowRssProvider>());
    m_builtinProviders.push_back(std::make_shared<YyetsProvider>());
    m_builtinProviders.push_back(std::make_shared<SepiaSearchProvider>());
    m_builtinProviders.push_back(std::make_shared<TorrentioProvider>());
    m_builtinProviders.push_back(std::make_shared<PublicDomainTorrentsProvider>());

    m_builtinProviders.push_back(std::make_shared<NyaaProvider>(NyaaProvider::standardSpec()));
    m_builtinProviders.push_back(std::make_shared<MikanProvider>());
    m_builtinProviders.push_back(std::make_shared<DmhyProvider>());
    m_builtinProviders.push_back(std::make_shared<AniBtProvider>());
    m_builtinProviders.push_back(std::make_shared<AniRipProvider>());
    m_builtinProviders.push_back(std::make_shared<BangumiMoeProvider>());
    m_builtinProviders.push_back(std::make_shared<AnimeToshoProvider>());
    m_builtinProviders.push_back(std::make_shared<NekoBtProvider>());
    m_builtinProviders.push_back(std::make_shared<TsukihimeProvider>());
    m_builtinProviders.push_back(std::make_shared<SeaDexProvider>());
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::acgnxSpec()));
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::acgnxGlobalSpec()));
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::animeGardenSpec()));
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::acgRipSpec()));
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::kissSubSpec()));
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::comicatSpec()));
    m_builtinProviders.push_back(std::make_shared<AnimeRssProvider>(AnimeRssProvider::mioBtSpec()));
    m_builtinProviders.push_back(std::make_shared<SubsPleaseProvider>());

    m_builtinProviders.push_back(std::make_shared<WordPressPostProvider>(WordPressPostProvider::fitGirlSpec()));
    m_builtinProviders.push_back(std::make_shared<WordPressPostProvider>(WordPressPostProvider::dodiSpec()));
    m_builtinProviders.push_back(std::make_shared<WordPressPostProvider>(WordPressPostProvider::freeGogSpec()));
    m_builtinProviders.push_back(std::make_shared<WordPressPostProvider>(WordPressPostProvider::steamRipSpec()));
    m_builtinProviders.push_back(std::make_shared<ByrutGameProvider>());
    m_builtinProviders.push_back(std::make_shared<ByXatabProvider>());
    m_builtinProviders.push_back(std::make_shared<VimmsLairProvider>());
    m_builtinProviders.push_back(std::make_shared<HShopProvider>());

    m_builtinProviders.push_back(std::make_shared<InternetArchiveProvider>());
    m_builtinProviders.push_back(std::make_shared<GutenbergProvider>());
    m_builtinProviders.push_back(std::make_shared<OpenLibraryProvider>());
    m_builtinProviders.push_back(std::make_shared<WikisourceProvider>());
    m_builtinProviders.push_back(std::make_shared<LibriVoxProvider>());
    m_builtinProviders.push_back(std::make_shared<AudiobookBayProvider>());
    m_builtinProviders.push_back(std::make_shared<LibGenProvider>());
    m_builtinProviders.push_back(std::make_shared<StandardEbooksProvider>());
    m_builtinProviders.push_back(std::make_shared<ArxivProvider>());
    m_builtinProviders.push_back(std::make_shared<MangaDexProvider>());
    m_builtinProviders.push_back(std::make_shared<WordPressPostProvider>(WordPressPostProvider::getComicsSpec()));

    m_builtinProviders.push_back(std::make_shared<NnmClubProvider>());
    m_builtinProviders.push_back(std::make_shared<CcMixterProvider>());
    m_builtinProviders.push_back(std::make_shared<FreeMusicArchiveProvider>());
    m_builtinProviders.push_back(std::make_shared<OpenGameArtProvider>());

    m_builtinProviders.push_back(std::make_shared<LinuxTrackerProvider>());
    m_builtinProviders.push_back(std::make_shared<AcademicTorrentsProvider>());
    m_builtinProviders.push_back(std::make_shared<DistroWatchProvider>());
    m_builtinProviders.push_back(std::make_shared<FDroidProvider>());
    m_builtinProviders.push_back(std::make_shared<FlathubProvider>());
    m_builtinProviders.push_back(std::make_shared<ZenodoProvider>());
    m_builtinProviders.push_back(std::make_shared<HuggingFaceDatasetsProvider>());

    m_builtinProviders.push_back(std::make_shared<PirateBayProvider>());
    m_builtinProviders.push_back(std::make_shared<RuTorProvider>());
    m_builtinProviders.push_back(std::make_shared<MegaPeerProvider>());
    m_builtinProviders.push_back(std::make_shared<TheRarbgProvider>());
    m_builtinProviders.push_back(std::make_shared<TorrentDownloadsProvider>());
    m_builtinProviders.push_back(std::make_shared<KnabenProvider>());
    m_builtinProviders.push_back(std::make_shared<TorrentsCsvProvider>());
    m_builtinProviders.push_back(std::make_shared<SolidTorrentsProvider>());
    m_builtinProviders.push_back(std::make_shared<Bt4gProvider>());
    m_builtinProviders.push_back(std::make_shared<LimeTorrentsProvider>());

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
