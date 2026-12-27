# BTSearcher

Cross-platform desktop client for searching public BitTorrent indexers, open archives, and Torznab endpoints, built with C++23, Qt 6 Widgets, and the Fluent UI library [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools).

[简体中文](README.md)

## Capabilities

- Searches 50 login-free, zero-Cloudflare public sources concurrently, plus any number of custom Torznab (Jackett / Prowlarr) endpoints.
- Resolves metadata IDs and URLs directly in the search bar (IMDb, TMDb, Bangumi, AniList, VNDB, ISBN-10/13, Steam AppID) with a 7-day SQLite cache.
- Extracts video resolution, source, HDR, audio codec, version, release group, and season/episode numbers from titles, with composite sorting, live filtering, and a release-group tree view.
- Stores favorites and search history in local SQLite, keeping API keys and proxy passwords in the system keychain via Qt6Keychain.
- Supports global and per-site proxy routing, connectivity checks, System/Light/Dark themes, runtime Chinese/English switching, and full keyboard navigation.

## Built-in Sources

All built-in sources work without login. Mirror URLs and enabled state can be configured in Settings:

- Movies & TV: YTS, EZTV, YYeTs Archive, PeerTube (Sepia Search), Torrentio (IMDb direct)
- Anime: Nyaa, Mikan, DMHY, AniBT, ANi (ani.rip), Bangumi.moe, AnimeTosho, NekoBT, Tsukihime, SeaDex, AcgnX, AcgnX Global, AnimeGarden, ACG.RIP, KissSub, SubsPlease, TokyoTosho
- Games & ROMs: FitGirl Repacks, DODI Repacks, FreeGOGPCGames, SteamRIP, ByrutGame, ByXatab, Vimm's Lair, hShop (3DS)
- Books, Comics & Papers: Internet Archive, Project Gutenberg, LibriVox, AudiobookBay, LibGen, Standard Ebooks, arXiv, GetComics
- Music & Audio: Metal-Tracker, ccMixter
- General: The Pirate Bay, RuTor, TheRARBG, TorrentDownloads, Knaben, Torrents-CSV, SolidTorrents, BT4G, LimeTorrents
- NSFW: Sukebei Nyaa (disabled by default)

## Metadata ID Examples

- IMDb: `tt0137523`, `imdb:tt0137523`, or an IMDb title URL
- TMDb: `tmdb:550`, `tmdb:movie:550`, `tmdb:tv:1399` (requires TMDb API key)
- Bangumi: `bgm:400602`, `bangumi:400602`, or a `bgm.tv` URL
- AniList: `anilist:154587`, `anilist:manga:105398`, or an `anilist.co` URL
- VNDB: `vndb:v17` or a `vndb.org/v17` URL
- ISBN: valid ISBN-10 or ISBN-13
- Steam: `steam:1245620` or a Steam Store URL

## Keyboard Shortcuts

- `Ctrl+F` / `Ctrl+L`: Focus search bar
- `Ctrl+Shift+F`: Focus filter input
- `F5`: Re-run search; `Esc`: Cancel active search
- `Ctrl+1` / `Ctrl+2` / `Ctrl+3`: Switch between Search, Favorites, and History
- `Ctrl+G`: Toggle list view and release-group view
- `Ctrl+Shift+D`: Show or hide detail panel
- `Ctrl+C`: Copy magnet link(s) for selected row(s)
- `Ctrl+O` / `Enter`: Open selected item in BitTorrent client or run primary action
- `Ctrl+D`: Toggle favorite for selected item
- `Shift+F10`: Open context menu for focused row
- `Ctrl+,`: Open Settings; `F1`: Open Keyboard Shortcuts

## Build & Run

Requires a C++23 compiler (GCC 13+ / Clang 16+ / MSVC 19.36+), [xmake](https://xmake.io) >= 2.9, and Qt 6 (`Core`, `Gui`, `Widgets`, `WidgetsPrivate`, `Network`, `Sql`, `LinguistTools`, `Test`; plus `DBus` / `libsecret-1` on Linux when building `Qt6Keychain` from source). On Linux, xmake prefers system `pkg-config` packages (`pugixml`, `spdlog`, `nlohmann_json`, `re2`, `gtest`, `Qt6Keychain`) by default; on Windows / macOS (or with `--system_deps=n`), xmake fetches and builds them automatically. [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools), `lexbor`, and `rapidfuzz-cpp` are fetched and built automatically by xmake.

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

Using a custom Qt 6 SDK path (e.g. standalone Qt 6.12 on Linux / Windows / macOS):

```bash
xmake f -m release --qt=/path/to/Qt/6.12.x/gcc_64 -y
xmake build
```

Offline tests and checks:

```bash
xmake test
xmake format-check
xmake spdx-check
xmake lint
```

## Legal Disclaimer & License

BTSearcher queries user-configured public indexers and metadata APIs. Use it only to access legally authorized content, and delete any files downloaded for evaluation, study, or research within 24 hours. The user bears sole legal responsibility for usage.

Licensed under the GNU Affero General Public License v3.0 (`AGPL-3.0-or-later`). See [LICENSE](LICENSE).
