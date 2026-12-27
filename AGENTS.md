# AGENTS.md

Engineering guidelines and repository conventions for **BTSearcher**.

## Stack & Layout

- Language & build: C++23, [xmake](https://xmake.io) >= 2.9 (`xmake.lua`, `xmake/`, `src/xmake.lua`, `tests/xmake.lua`).
- UI & core dependencies: Qt 6.9+ Widgets (`Core`, `Gui`, `Widgets`, `CorePrivate`, `GuiPrivate`, `WidgetsPrivate`, `Network`, `Sql`, `LinguistTools`, `Test`), [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools) (patched in `xmake/patch_ela.lua`), `nlohmann_json`, `re2`, `lexbor`, `pugixml`, `rapidfuzz`, `spdlog`, `Qt6Keychain`, SQLite, and GTest.
- Targets in `src/xmake.lua`:
  - `btsearcher_shared` (`src/shared/domain`, `logging`, `net`, `security`, `storage`)
  - `btsearcher_ui` (`src/shared/ui`: `UiThemeHelpers`, `FluentUiHelpers`, `FluentDialogs`)
  - `btsearcher_metadata` (`src/features/metadata`: ID parsing, SQLite cache, release tag parsers, resolvers)
  - `btsearcher_disclaimer` (`src/features/disclaimer`)
  - `btsearcher_library` (`src/features/library`: favorites and search history)
  - `btsearcher_providers` (`src/features/providers`: 54 built-in public providers + Torznab)
  - `btsearcher_settings` (`src/features/settings`)
  - `btsearcher_search` (`src/features/search`: orchestrator, relevance scorer, models, workspace UI)
  - `btsearcher_app` & `btsearcher` (`src/app`, `src/main.cpp`, embedded resources and `.qm` translations)
- Offline tests in `tests/xmake.lua`: 7 test targets (`test_shared`, `test_metadata`, `test_providers`, `test_search_orchestrator`, `test_torrent_proxy_model`, `test_library_and_disclaimer`, `test_gui_smoke`), all executed headless with `QT_QPA_PLATFORM=offscreen`.

## Build, Test & Verification Commands

```bash
xmake f -m debug -y
xmake build
xmake test -v
```

Quality checks (run before committing):

```bash
xmake format
xmake format-check
xmake spdx-check
xmake lint
```

Translation sync (Qt 6 `lupdate` — keep both `translations/btsearcher_zh_CN.ts` and `translations/btsearcher_en_US.ts` at 0 unfinished and 0 vanished entries):

```bash
lupdate -no-obsolete -locations relative src -ts translations/btsearcher_zh_CN.ts translations/btsearcher_en_US.ts
```

## Coding & Architecture Rules

- License headers: GNU AGPL v3.0 (`LICENSE`). Every `.h`, `.cpp`, and `.lua` file under `src/`, `tests/`, `xmake/`, and root `xmake.lua` must start with `SPDX-License-Identifier: AGPL-3.0-or-later`.
- Parsing libraries: Use `nlohmann_json` (with `shared/domain/JsonUtils.h`), `pugixml`, `lexbor` (`shared/net/HtmlDocument.h`), and precompiled `static const re2::RE2` patterns. Do not introduce new `QJson*` or `QRegularExpression` usage in `src/`.
- Providers:
  - Built-in sources must be public, login-free, and zero-Cloudflare. Never automate, solve, or bypass CAPTCHAs or anti-bot challenges, and never weaken legal disclaimer checks.
  - `ISiteProvider` (`defaultBaseUrl()`, `defaultEnabled()`, `isNsfw()`, clean English `displayName()`) is the single source of truth; `SettingsService::defaultSiteConfigs()` derives defaults from `ProviderRegistry`.
  - Specialist providers must NOT include `Category::All` in `supportedCategories()`; reserve `Category::All` for genuine multi-category aggregators.
  - Keep `SiteConfig::displayName` in clean English and localize built-in site labels for UI display via `localizedSiteDisplayName()` in `src/shared/ui/UiThemeHelpers.h`.
- Translations & UI copy:
  - Call `tr()` or `QCoreApplication::translate("context", "literal")` directly at call sites so `lupdate` extracts every string (never wrap `translate()` in custom helper functions).
  - Use Qt `tr("%n ...", "", count)` with `numerus="yes"` for countable nouns rather than `(s)` suffixes.
  - Use `FluentDialogs` / `ElaMessageBar` instead of raw `QMessageBox` or `QInputDialog`, and keep `QApplication::setStyleSheet()` empty so native / Ela styles stay unwrapped.
  - Keep `CLAUDE.md` as a symlink to `AGENTS.md`.
- Pitfall log: Always read [HANDOFF.md](HANDOFF.md) before modifying an area, and append any newly discovered non-obvious trap or platform quirk once verified.
