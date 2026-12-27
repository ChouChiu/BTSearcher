# BTSearcher

Cross-platform desktop client for searching public BitTorrent indexers, open archives, and Torznab endpoints, built with C++23, Qt 6 Widgets, and the Fluent UI library [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools).

[简体中文](README.md)

## Capabilities

- Searches 54 login-free, zero-Cloudflare public sources concurrently (45 enabled by default, 9 opt-in in Settings), plus any number of custom Torznab (Jackett / Prowlarr) endpoints.
- Resolves metadata IDs and URLs directly in the search bar (IMDb, TMDb, Douban, TVMaze, Bangumi, AniList, VNDB, ISBN-10/13, Steam, Deezer, Apple Music / iTunes, and `music:` queries) with a 7-day SQLite cache.
- Extracts resolution, source, HDR, audio codec, version, release group, and season/episode tags from titles, with composite sorting, live filtering, cross-site InfoHash deduplication, and a release-group tree view.
- Stores favorites and search history in local SQLite, keeping API keys and proxy passwords in the system keychain via Qt6Keychain.
- Supports global and per-site proxy routing, connectivity checks, System/Light/Dark themes (with high-contrast awareness), live Chinese/English switching, and full keyboard navigation.

## Built-in Sources

All built-in sources work without login. Mirror URLs and enabled states can be configured in Settings:

- Movies & TV: YTS, EZTV, showRSS, YYeTs Archive, PeerTube (Sepia Search), Torrentio (IMDb)
- Anime: Nyaa, Mikan, DMHY, Bangumi.moe, AnimeTosho, NekoBT, SeaDex, SubsPlease, TokyoTosho; opt-in in Settings: AniBT, ANi (ani.rip), Tsukihime, AcgnX, AcgnX Global, AnimeGarden, ACG.RIP, KissSub
- Games & ROMs: FitGirl Repacks, FreeGOGPCGames, SteamRIP, ByrutGame, ByXatab, Vimm's Lair (ROMs), hShop (3DS)
- Books, Comics & Papers: Internet Archive, Project Gutenberg, LibriVox, AudiobookBay, LibGen, Standard Ebooks, arXiv, GetComics
- Music & Audio: NNM-Club, ccMixter (plus Internet Archive `audio` and `etree` live concerts)
- Linux & Academic: LinuxTracker, Academic Torrents, DistroWatch Torrents
- General: The Pirate Bay, RuTor, MegaPeer, TheRARBG, TorrentDownloads, Knaben, Torrents-CSV, BitSearch (SolidTorrents), BT4G, LimeTorrents
- NSFW: Sukebei Nyaa (disabled by default)

## Metadata ID Examples

All sources below work without API keys. Optional TMDb and OMDb API keys can be added in Settings for richer movie and TV posters and ratings:

- IMDb: `tt0137523`, `imdb:tt0137523`, or an IMDb title URL
- TMDb: `tmdb:550`, `tmdb:movie:550`, `tmdb:tv:1399`, or a `themoviedb.org` URL (falls back to Wikidata when no TMDb key is set)
- Douban: `douban:1292052`, `douban:movie:1292052`, `douban:book:1007305`, or a `douban.com/subject/...` URL
- TVMaze: `tvmaze:82` or a `tvmaze.com/shows/82` URL
- Bangumi: `bgm:400602`, `bangumi:400602`, or a `bgm.tv` / `bangumi.tv` / `chii.in` URL
- AniList: `anilist:154587`, `anilist:manga:105398`, or an `anilist.co` URL
- VNDB: `vndb:v17` or a `vndb.org/v17` URL
- ISBN: valid ISBN-10 / ISBN-13 or `isbn:...`
- Steam: `steam:1245620`, `steamappid:1245620`, or a Steam Store URL
- Music (Deezer / Apple Music / iTunes): `deezer:album:<id>`, `deezer:track:<id>`, `deezer.com` URL, `itunes:<id>`, `music.apple.com` URL, or `music:<query>`

## Keyboard Shortcuts

- `Ctrl+F` / `Ctrl+L`: Focus search bar
- `Ctrl+Shift+F`: Focus filter input
- `F5`: Re-run search; `Esc`: Cancel active search or close overlay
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

Requires a C++23 compiler (GCC 13+ / Clang 16+ / MSVC 19.36+), [xmake](https://xmake.io) >= 2.9, and Qt 6.9+ (`Core`, `Gui`, `Widgets`, `CorePrivate`, `GuiPrivate`, `WidgetsPrivate`, `Network`, `Sql`, `LinguistTools`, `Test`; plus `QtDBus` and `libsecret-1` on Linux when building `Qt6Keychain` from source).

On Linux, `--system_deps=y` is enabled by default and resolves `pugixml`, `spdlog`, `nlohmann_json`, `re2`, and `gtest` via `pkg-config`. System `Qt6Keychain` is reused via header/library detection only when the active Qt 6 SDK lives under `/usr` or `/usr/local`; against a standalone Qt 6 SDK (or on Windows / macOS / `--system_deps=n`), xmake compiles `qt6keychain 0.18.0` statically against the active Qt SDK to prevent ABI mismatches. [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools), `lexbor`, and `rapidfuzz-cpp` are fetched and built automatically by xmake.

Debug build and run:

```bash
xmake f -m debug -y
xmake build
xmake run
```

Release build:

```bash
xmake f -m release -y
xmake build
xmake run
```

Using a custom Qt 6 SDK path (Linux / Windows / macOS):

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

BTSearcher queries user-configured public indexers and metadata APIs. Use it only to access legally authorized content, and delete any files downloaded for evaluation, study, or research within 24 hours. The user bears sole legal responsibility for usage.

Licensed under the GNU Affero General Public License v3.0 (`AGPL-3.0-or-later`). See [LICENSE](LICENSE).
