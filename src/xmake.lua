-- SPDX-License-Identifier: AGPL-3.0-or-later

target("btsearcher_shared")
    add_rules("btsearcher.qt6", "qt.static", "btsearcher.warnings")
    add_frameworks("QtCore", "QtNetwork", {public = true})
    add_includedirs("$(projectdir)/src", {public = true})
    add_packages("qt6keychain", "lexbor", "re2", "spdlog", "nlohmann_json", "cppcodec", "ada", "sqlitecpp", {public = true})
    add_files(
        "shared/domain/Category.cpp",
        "shared/domain/TorrentResult.cpp",
        "shared/logging/Logger.cpp",
        "shared/net/HttpClient.cpp",
        "shared/net/HttpClient.h",
        "shared/net/HtmlDocument.cpp",
        "shared/security/CredentialStore.cpp",
        "shared/security/CredentialStore.h",
        "shared/storage/AppDatabase.cpp"
    )
    add_headerfiles(
        "shared/domain/*.h",
        "shared/logging/*.h",
        "shared/net/*.h",
        "shared/security/*.h",
        "shared/storage/*.h"
    )
target_end()

target("btsearcher_ui")
    add_rules("btsearcher.qt6", "qt.static", "btsearcher.warnings")
    add_frameworks("QtCore", "QtGui", "QtWidgets", {public = true})
    add_includedirs("$(projectdir)/src", {public = true})
    add_packages("elawidgettools", {public = true})
    add_files(
        "shared/ui/FluentDialogs.cpp",
        "shared/ui/FluentDialogs.h",
        "shared/ui/FluentUiHelpers.cpp",
        "shared/ui/FluentUiHelpers.h",
        "shared/ui/UiThemeHelpers.cpp",
        "shared/ui/UiThemeHelpers.h"
    )
target_end()

target("btsearcher_metadata")
    add_rules("btsearcher.qt6", "qt.static", "btsearcher.warnings")
    add_deps("btsearcher_shared")
    add_frameworks("QtCore", "QtNetwork", {public = true})
    add_includedirs("$(projectdir)/src", {public = true})
    add_files(
        "features/metadata/MetadataIdParser.cpp",
        "features/metadata/MetadataCache.cpp",
        "features/metadata/internal/MediaMetadataParsers.cpp",
        "features/metadata/internal/AnimeVnMetadataParsers.cpp",
        "features/metadata/internal/GameBookMusicMetadataParsers.cpp",
        "features/metadata/ReleaseMetadataParser.cpp",
        "features/metadata/internal/SizeParser.cpp",
        "features/metadata/internal/QualityParser.cpp",
        "features/metadata/internal/VersionParser.cpp",
        "features/metadata/internal/EpisodeGroupParser.cpp",
        "features/metadata/MetadataResolver.cpp",
        "features/metadata/MetadataResolver.h"
    )
    add_headerfiles(
        "features/metadata/*.h",
        "features/metadata/internal/*.h"
    )
target_end()

target("btsearcher_disclaimer")
    add_rules("btsearcher.qt6", "qt.static", "btsearcher.warnings")
    add_deps("btsearcher_shared")
    add_frameworks("QtCore", "QtGui", "QtWidgets", {public = true})
    add_packages("elawidgettools", {public = true})
    add_files(
        "features/disclaimer/DisclaimerService.cpp",
        "features/disclaimer/DisclaimerService.h",
        "features/disclaimer/DisclaimerDialog.cpp",
        "features/disclaimer/DisclaimerDialog.h",
        "features/disclaimer/DisclaimerBanner.cpp",
        "features/disclaimer/DisclaimerBanner.h"
    )
target_end()

target("btsearcher_library")
    add_rules("btsearcher.qt6", "qt.static", "btsearcher.warnings")
    add_deps("btsearcher_shared", "btsearcher_ui")
    add_frameworks("QtCore", "QtGui", "QtWidgets", {public = true})
    add_packages("elawidgettools", {public = true})
    add_files(
        "features/library/LibraryRepository.cpp",
        "features/library/LibraryRepository.h",
        "features/library/FavoritesWidget.cpp",
        "features/library/FavoritesWidget.h",
        "features/library/HistoryWidget.cpp",
        "features/library/HistoryWidget.h"
    )
target_end()

target("btsearcher_providers")
    add_rules("btsearcher.qt6", "qt.static", "btsearcher.warnings")
    add_deps("btsearcher_shared", "btsearcher_metadata")
    add_includedirs("$(projectdir)/src", {public = true})
    add_packages("pugixml", {public = true})
    add_files(
        "features/providers/ProviderRegistry.cpp",
        "features/providers/common/ProviderUtils.cpp",
        "features/providers/common/WordPressPostProvider.cpp",
        "features/providers/yts/YtsProvider.cpp",
        "features/providers/tv/EztvProvider.cpp",
        "features/providers/tv/ShowRssProvider.cpp",
        "features/providers/tv/YyetsProvider.cpp",
        "features/providers/tv/SepiaSearchProvider.cpp",
        "features/providers/tv/TorrentioProvider.cpp",
        "features/providers/tv/PublicDomainTorrentsProvider.cpp",
        "features/providers/nyaa/NyaaProvider.cpp",
        "features/providers/anime/MikanProvider.cpp",
        "features/providers/anime/DmhyProvider.cpp",
        "features/providers/anime/AniBtProvider.cpp",
        "features/providers/anime/AniRipProvider.cpp",
        "features/providers/anime/BangumiMoeProvider.cpp",
        "features/providers/anime/AnimeToshoProvider.cpp",
        "features/providers/anime/NekoBtProvider.cpp",
        "features/providers/anime/TsukihimeProvider.cpp",
        "features/providers/anime/SeaDexProvider.cpp",
        "features/providers/anime/AnimeRssProvider.cpp",
        "features/providers/anime/SubsPleaseProvider.cpp",
        "features/providers/games/ByrutGameProvider.cpp",
        "features/providers/games/ByXatabProvider.cpp",
        "features/providers/games/VimmsLairProvider.cpp",
        "features/providers/games/HShopProvider.cpp",
        "features/providers/books/InternetArchiveProvider.cpp",
        "features/providers/books/GutenbergProvider.cpp",
        "features/providers/books/LibriVoxProvider.cpp",
        "features/providers/books/AudiobookBayProvider.cpp",
        "features/providers/books/LibGenProvider.cpp",
        "features/providers/books/StandardEbooksProvider.cpp",
        "features/providers/books/ArxivProvider.cpp",
        "features/providers/books/OpenLibraryProvider.cpp",
        "features/providers/books/WikisourceProvider.cpp",
        "features/providers/books/MangaDexProvider.cpp",
        "features/providers/music/NnmClubProvider.cpp",
        "features/providers/music/CcMixterProvider.cpp",
        "features/providers/music/FreeMusicArchiveProvider.cpp",
        "features/providers/music/OpenGameArtProvider.cpp",
        "features/providers/software/LinuxTrackerProvider.cpp",
        "features/providers/software/AcademicTorrentsProvider.cpp",
        "features/providers/software/DistroWatchProvider.cpp",
        "features/providers/software/FDroidProvider.cpp",
        "features/providers/software/FlathubProvider.cpp",
        "features/providers/software/ZenodoProvider.cpp",
        "features/providers/software/HuggingFaceDatasetsProvider.cpp",
        "features/providers/piratebay/PirateBayProvider.cpp",
        "features/providers/aggregator/RuTorProvider.cpp",
        "features/providers/aggregator/MegaPeerProvider.cpp",
        "features/providers/aggregator/TheRarbgProvider.cpp",
        "features/providers/aggregator/TorrentDownloadsProvider.cpp",
        "features/providers/aggregator/KnabenProvider.cpp",
        "features/providers/aggregator/TorrentsCsvProvider.cpp",
        "features/providers/aggregator/SolidTorrentsProvider.cpp",
        "features/providers/aggregator/Bt4gProvider.cpp",
        "features/providers/aggregator/LimeTorrentsProvider.cpp",
        "features/providers/torznab/TorznabProvider.cpp"
    )
    add_headerfiles("features/providers/**.h")
target_end()

target("btsearcher_settings")
    add_rules("btsearcher.qt6", "qt.static", "btsearcher.warnings")
    add_deps("btsearcher_shared", "btsearcher_ui", "btsearcher_providers")
    add_frameworks("QtCore", "QtGui", "QtWidgets", "QtNetwork", {public = true})
    add_includedirs("$(projectdir)/src", {public = true})
    add_packages("elawidgettools", {public = true})
    add_files(
        "features/settings/SettingsService.cpp",
        "features/settings/SettingsService.h",
        "features/settings/SitesTableDelegate.cpp",
        "features/settings/SitesTableDelegate.h",
        "features/settings/TorznabEditDialog.cpp",
        "features/settings/TorznabEditDialog.h",
        "features/settings/SitesSettingsTab.cpp",
        "features/settings/SitesSettingsTab.h",
        "features/settings/MetadataSettingsTab.cpp",
        "features/settings/MetadataSettingsTab.h",
        "features/settings/NetworkSettingsTab.cpp",
        "features/settings/NetworkSettingsTab.h",
        "features/settings/GeneralSettingsTab.cpp",
        "features/settings/GeneralSettingsTab.h",
        "features/settings/SettingsDialog.cpp",
        "features/settings/SettingsDialog.h"
    )
target_end()

target("btsearcher_search")
    add_rules("btsearcher.qt6", "qt.static", "btsearcher.warnings")
    add_deps(
        "btsearcher_shared",
        "btsearcher_ui",
        "btsearcher_metadata",
        "btsearcher_disclaimer",
        "btsearcher_providers"
    )
    add_frameworks("QtCore", "QtGui", "QtWidgets", "QtNetwork", {public = true})
    add_includedirs("$(projectdir)/src", {public = true})
    add_packages("elawidgettools", "rapidfuzz", {public = true})
    add_files(
        "features/search/RelevanceScorer.cpp",
        "features/search/TorrentSortComparator.cpp",
        "features/search/SearchOrchestrator.cpp",
        "features/search/SearchOrchestrator.h",
        "features/search/TorrentTableModel.cpp",
        "features/search/TorrentTableModel.h",
        "features/search/TorrentResultDelegate.cpp",
        "features/search/TorrentResultDelegate.h",
        "features/search/TorrentProxyModel.cpp",
        "features/search/TorrentProxyModel.h",
        "features/search/SubtitleGroupBuilder.cpp",
        "features/search/SubtitleGroupTreeModel.cpp",
        "features/search/SubtitleGroupTreeModel.h",
        "features/search/SearchBarWidget.cpp",
        "features/search/SearchBarWidget.h",
        "features/search/FilterSortBarWidget.cpp",
        "features/search/FilterSortBarWidget.h",
        "features/search/PosterImageLoader.cpp",
        "features/search/PosterImageLoader.h",
        "features/search/SearchResultsMenuBuilder.cpp",
        "features/search/SearchResultsMenuBuilder.h",
        "features/search/DetailPanelWidget.cpp",
        "features/search/DetailPanelWidget.h",
        "features/search/SearchWorkspaceWidget.cpp",
        "features/search/SearchWorkspaceWidget.h"
    )
    add_headerfiles("features/search/*.h")
target_end()

target("btsearcher_app")
    add_rules("btsearcher.qt6", "qt.static", "btsearcher.app_assets", "btsearcher.warnings")
    add_deps(
        "btsearcher_shared",
        "btsearcher_ui",
        "btsearcher_metadata",
        "btsearcher_disclaimer",
        "btsearcher_library",
        "btsearcher_providers",
        "btsearcher_settings",
        "btsearcher_search"
    )
    add_frameworks("QtCore", "QtGui", "QtWidgets", "QtNetwork", {public = true})
    add_includedirs("$(projectdir)/src", {public = true})
    add_packages("elawidgettools", {public = true})
    set_values("btsearcher.ts_files",
        "$(projectdir)/translations/btsearcher_zh_CN.ts",
        "$(projectdir)/translations/btsearcher_en_US.ts"
    )
    add_files(
        "app/AccessibilityHelper.cpp",
        "app/AccessibilityHelper.h",
        "app/ThemeManager.cpp",
        "app/ThemeManager.h",
        "app/AboutDialog.cpp",
        "app/AboutDialog.h",
        "app/AppContext.cpp",
        "app/AppContext.h",
        "app/UiStateStore.cpp",
        "app/UiStateStore.h",
        "app/SiteStatusDialog.cpp",
        "app/SiteStatusDialog.h",
        "app/ShortcutsDialog.cpp",
        "app/ShortcutsDialog.h",
        "app/TorrentActionController.cpp",
        "app/TorrentActionController.h",
        "app/MainWindow.cpp",
        "app/MainWindow.h",
        "$(projectdir)/resources/resources.qrc"
    )
target_end()

target("btsearcher")
    add_rules("btsearcher.qt6", "qt.widgetapp", "btsearcher.warnings")
    add_deps("btsearcher_app")
    add_frameworks("QtCore", "QtGui", "QtWidgets", "QtNetwork")
    add_files("main.cpp")
target_end()
