# BTSearcher

Cross-platform desktop client for searching public BitTorrent indexers, open archives, and Torznab endpoints, built with C++23, Qt 6 Widgets, and [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools).

[简体中文](README.md)

## Capabilities

- Searches 66 login-free public sources concurrently (56 enabled by default, 10 opt-in in Settings), plus any number of custom Torznab (Jackett / Prowlarr) endpoints.
- Routes queries across 12 dedicated categories: All, Movies, TV, Anime, Games, Books, Comics, Audiobooks, Music, Software, Datasets, and Other.
- Resolves metadata IDs and URLs directly in the search bar (IMDb, TMDb, Douban, TVMaze, Bangumi, AniList, VNDB, Open Library, MangaDex, ISBN-10/13, Steam, Deezer, Apple Music / iTunes, and `music:` queries) with a 7-day SQLite cache.
- Extracts resolution, source, HDR, audio codec, version, release group, and season/episode tags from titles, providing composite sorting, live filtering, cross-site InfoHash deduplication, and a release-group tree view.
- Persists favorites, search history, and metadata cache in local SQLite via SQLiteCpp, and stores API keys and proxy passwords in the system keychain via Qt6Keychain.
- Provides global and per-site proxy routing, connectivity checks, System/Light/Dark themes with high-contrast adaptation, live Chinese/English switching, screen-reader announcements, and full keyboard navigation.

## Built-in Sources

Mirror URLs and enabled states for every built-in source can be configured in Settings:

- Movies & TV: YTS, EZTV, showRSS, YYeTs Archive, PeerTube (Sepia Search), Torrentio (IMDb), Public Domain Torrents
- Anime: Nyaa, Mikan, DMHY, Bangumi.moe, AnimeTosho, NekoBT, SeaDex, SubsPlease, Comicat; opt-in in Settings: AniBT, ANi (ani.rip), Tsukihime, AcgnX, AcgnX Global, AnimeGarden, ACG.RIP, KissSub, MioBT
- Games & ROMs: FitGirl Repacks, DODI Repacks, FreeGOGPCGames, SteamRIP, ByrutGame, ByXatab, Vimm's Lair (ROMs), hShop (3DS)
- Books, Comics & Audiobooks: Internet Archive, Project Gutenberg, Open Library, Wikisource (ZH), Standard Ebooks, LibGen, arXiv, MangaDex, GetComics, LibriVox, AudiobookBay
- Music & Audio: NNM-Club, ccMixter, Free Music Archive, OpenGameArt
- Software & Datasets: LinuxTracker, DistroWatch Torrents, F-Droid, Flathub, Academic Torrents, Zenodo, Hugging Face Datasets
- General: The Pirate Bay, RuTor, MegaPeer, TheRARBG, TorrentDownloads, Knaben, Torrents-CSV, BitSearch (SolidTorrents), BT4G, LimeTorrents
- NSFW: Sukebei Nyaa (opt-in in Settings)

## Metadata ID Examples

All sources below resolve out of the box. Optional TMDb and OMDb API keys can be added in Settings for richer movie and TV posters and ratings:

- IMDb: `tt0137523`, `imdb:tt0137523`, or an IMDb title URL
- TMDb: `tmdb:550`, `tmdb:movie:550`, `tmdb:tv:1399`, or a `themoviedb.org` URL
- Douban: `douban:1292052`, `douban:movie:1292052`, `douban:book:1007305`, or a `douban.com/subject/...` URL
- TVMaze: `tvmaze:82` or a `tvmaze.com/shows/82` URL
- Bangumi: `bgm:400602`, `bangumi:400602`, or a `bgm.tv` / `bangumi.tv` / `chii.in` URL
- AniList: `anilist:154587`, `anilist:manga:105398`, or an `anilist.co` URL
- VNDB: `vndb:v17` or a `vndb.org/v17` URL
- Open Library: `openlibrary:OL45883W` or an `openlibrary.org/works/...` URL
- MangaDex: `mangadex:<uuid>` or a `mangadex.org/title/...` URL
- ISBN: valid ISBN-10 / ISBN-13 or `isbn:...`
- Steam: `steam:1245620`, `steamappid:1245620`, or a Steam Store URL
- Music (Deezer / Apple Music / iTunes): `deezer:album:<id>`, `deezer:track:<id>`, `deezer.com` URL, `itunes:<id>`, `music.apple.com` URL, or `music:<query>`

## Keyboard Shortcuts

- `Ctrl+F` / `Ctrl+L`: Focus search bar (or filter input on Favorites and History pages)
- `Ctrl+Shift+F`: Focus results filter input
- `F5`: Re-run search; `Esc`: Cancel active search or close overlay
- `F6` / `Shift+F6`: Cycle focus across search bar, filter bar, results view, and detail panel
- `Ctrl+1` / `Ctrl+2` / `Ctrl+3`: Switch between Search, Favorites, and History
- `Ctrl+G`: Toggle list view and release-group view
- `Ctrl+Shift+D`: Show or hide detail panel
- `Ctrl+C`: Copy magnet links for selected rows
- `Ctrl+O` / `Enter`: Open selected item in BitTorrent client or run primary action
- `Ctrl+D`: Toggle favorite for selected item
- `Delete`: Remove selected item in Favorites or History
- `Shift+F10`: Open context menu for focused row
- `Tab` / `Shift+Tab`: Move focus across controls
- `Ctrl+,`: Open Settings; `F1`: Keyboard Shortcuts; `Shift+F1`: About; `Ctrl+Q`: Quit

## Build & Run

Requires a C++23 compiler (GCC 13+ / Clang 16+ / MSVC 19.36+), [xmake](https://xmake.io) >= 2.9, and Qt 6.9+ (`Core`, `Gui`, `Widgets`, `CorePrivate`, `GuiPrivate`, `WidgetsPrivate`, `Network`, `LinguistTools`, `Test`; plus `QtDBus` and `libsecret-1` on Linux when building `Qt6Keychain` from source).

On Linux, `--system_deps=y` is enabled by default and resolves `pugixml`, `spdlog`, `nlohmann_json`, `re2`, `sqlite3`, and `gtest` via `pkg-config`. `ElaWidgetTools`, `lexbor`, `rapidfuzz`, `cppcodec`, `ada`, `sqlitecpp`, and `qt6keychain` are fetched and built automatically by xmake.

```bash
xmake f -m debug -y
xmake build
xmake run
```

Release build with a custom Qt 6 SDK path:

```bash
xmake f -m release --qt=/path/to/Qt/6.12.x/gcc_64 -y
xmake build
```

Offline tests, formatting, SPDX headers, and static analysis:

```bash
xmake test -v
xmake format-check
xmake spdx-check
xmake lint
```

## Legal Disclaimer & License

BTSearcher queries user-configured public indexers and metadata APIs. Use it to access legally authorized content, and delete any files downloaded for evaluation, study, or research within 24 hours. The user bears sole legal responsibility for usage.

Licensed under the GNU Affero General Public License v3.0 (`AGPL-3.0-or-later`). See [LICENSE](LICENSE).
