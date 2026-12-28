# AGENTS.md

Engineering guidelines and repository conventions for **BTSearcher**.

## Stack & Layout

- Language & build: C++23, [xmake](https://xmake.io) >= 2.9 (`xmake.lua`, `xmake/`, `src/xmake.lua`, `tests/xmake.lua`).
- UI & core dependencies: Qt 6.9+ Widgets (`Core`, `Gui`, `Widgets`, `CorePrivate`, `GuiPrivate`, `WidgetsPrivate`, `Network`, `LinguistTools`, `Test`), [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools) (patched in `xmake/patch_ela.lua`), `nlohmann_json`, `re2`, `lexbor`, `pugixml`, `rapidfuzz`, `spdlog`, `cppcodec`, `ada`, `sqlitecpp` (`sqlite3`), `Qt6Keychain`, and GTest.
- Targets in `src/xmake.lua`:
  - `btsearcher_shared` (`src/shared/domain`, `logging`, `net`, `security`, `storage`)
  - `btsearcher_ui` (`src/shared/ui`: `UiThemeHelpers`, `FluentUiHelpers`, `FluentDialogs`)
  - `btsearcher_metadata` (`src/features/metadata`: ID parsing, SQLite cache, release tag parsers, resolvers)
  - `btsearcher_disclaimer` (`src/features/disclaimer`)
  - `btsearcher_library` (`src/features/library`: favorites and search history)
  - `btsearcher_providers` (`src/features/providers`: 49 built-in public BitTorrent providers + Torznab)
  - `btsearcher_settings` (`src/features/settings`)
  - `btsearcher_search` (`src/features/search`: orchestrator, relevance scorer, models, workspace UI, `PosterImageLoader`, `SearchResultsMenuBuilder`)
  - `btsearcher_app` & `btsearcher` (`src/app`, `src/main.cpp`, embedded resources and `.qm` translations)
- Offline tests in `tests/xmake.lua`: 7 test targets (`test_shared`, `test_metadata`, `test_providers`, `test_search_orchestrator`, `test_torrent_proxy_model`, `test_library_and_disclaimer`, `test_gui_smoke`), executed headless with `QT_QPA_PLATFORM=offscreen`.

## Build, Test & Verification Commands

```bash
xmake f -m debug -y
xmake build
xmake test -v
```

Quality checks:

```bash
xmake format
xmake format-check
xmake spdx-check
xmake lint
```

Translation sync (keep both `translations/btsearcher_zh_CN.ts` and `translations/btsearcher_en_US.ts` at 0 unfinished and 0 vanished entries):

```bash
lupdate -no-obsolete -locations relative src -ts translations/btsearcher_zh_CN.ts translations/btsearcher_en_US.ts
```

## Coding & Architecture Rules

- License headers: GNU AGPL v3.0 (`LICENSE`). Every `.h`, `.cpp`, and `.lua` file under `src/`, `tests/`, `xmake/`, and root `xmake.lua` starts with `SPDX-License-Identifier: AGPL-3.0-or-later`.
- Comments: Keep code self-explanatory; only write comments with a concrete code/tooling role (`SPDX-License-Identifier`, `// NOLINT(...)`, `// clang-format`) or to warn about serious traps/consequences.
- Core libraries: Use `nlohmann_json` (`shared/domain/JsonUtils.h`), `pugixml`, `lexbor` (`shared/net/HtmlDocument.h`), `cppcodec`, `ada`, `SQLiteCpp`, and precompiled `static const re2::RE2` patterns.
- Providers & categories:
  - 12 categories: `All`, `Movies`, `TV`, `Anime`, `Games`, `Books`, `Comics`, `Audiobooks`, `Music`, `Software`, `Datasets`, `Other`.
  - Built-in sources are public and login-free.
  - `ISiteProvider` (`defaultBaseUrl()`, `defaultEnabled()`, `isNsfw()`, clean English `displayName()`) is the single source of truth; `SettingsService::defaultSiteConfigs()` derives defaults from `ProviderRegistry`.
  - Reserve `Category::All` in `supportedCategories()` for genuine multi-category aggregators; specialist providers list only their target categories.
  - Keep `SiteConfig::displayName` in clean English and localize built-in site labels for UI display via `localizedSiteDisplayName()` in `src/shared/ui/UiThemeHelpers.h`.
- Translations & UI:
  - Call `tr()` or `QCoreApplication::translate("context", "literal")` directly at call sites so `lupdate` extracts every string.
  - Use Qt `tr("%n ...", "", count)` with `numerus="yes"` for countable nouns.
  - Use `FluentDialogs` / `ElaMessageBar` for dialogs and notifications, and keep `QApplication::setStyleSheet()` empty so native / Ela styles stay unwrapped.
  - Keep `CLAUDE.md` as a symlink to `AGENTS.md`.
- Pitfall log: Read [HANDOFF.md](HANDOFF.md) before modifying an area, and append verified traps or platform quirks.
