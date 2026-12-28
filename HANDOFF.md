# HANDOFF.md

Verified engineering pitfalls, platform quirks, and fixes for **BTSearcher**. Read the relevant section before changing an area, and add any new non-obvious lesson learned here after confirming the fix.

## Build, Tooling & Linting

- **xmake Qt 5 vs Qt 6 selection & `.ts` mutation**: On hosts with both Qt 5 and Qt 6, xmake's default `find_qt` can pick Qt 5; passing `.ts` files directly to `add_files()` also invokes `qt.ts` (`lupdate -no-obsolete`) on every build and dirties git. Keep `xmake/find_qt6.lua` + `btsearcher.qt6` ordered before `qt.env`, and pass `.ts` files via `set_values("btsearcher.ts_files", ...)` to `btsearcher.app_assets`.
- **xmake option defaults on first configure**: `has_config("system_deps")` evaluates `false` on the initial configure pass before option defaults are saved. Use `get_config(...) == nil` fallbacks in `xmake.lua` and `xmake/packages.lua`.
- **`Qt6Keychain` ABI isolation**: Reusing system `libqt6keychain.so` against a standalone Qt 6 SDK (e.g. `install-qt-action` in CI) causes ABI mismatches. `xmake/packages.lua` restricts system `qt6keychain` reuse to `/usr` and `/usr/local` Qt prefixes and builds `qtkeychain 0.18.0` statically against the active Qt SDK otherwise.
- **`clang-tidy` LLVM 18 vs 20+ & GCC 16 flags**: GCC 16 with Qt 6 injects `-mno-direct-extern-access` into `compile_commands.json`, which Clang rejects; LLVM 18 `clang-tidy` (e.g. Ubuntu 24.04 default) also lacks `--removed-arg`, and Python `argparse` in `run-clang-tidy` rejects values starting with `-` unless joined with `=`. `xmake/tasks.lua` prefers `clang-tidy-21/20/19` before `clang-tidy` (overridable via `CLANG_TIDY` / `RUN_CLANG_TIDY`) and only passes `-removed-arg=-mno-direct-extern-access` / `--removed-arg=-mno-direct-extern-access` when `--help` advertises support.
- **`xmake/patch_ela.lua` strict assertions**: `_replace_plain()` raises immediately if a target snippet is neither found nor already replaced, preventing silent no-op patches. When bumping `ElaWidgetTools` or editing patches, keep target snippets exact and idempotent; `_patch_hash` in `xmake/packages.lua` automatically invalidates the cached static build when `patch_ela.lua` changes.
- **`Q_INIT_RESOURCE` linkage**: `Q_INIT_RESOURCE(name)` expands to `extern int qInitResources_<name>();`. Placing it inside an anonymous namespace breaks linking. Keep `initBtSearcherEmbeddedResources()` in the global namespace with `// NOLINT(misc-use-anonymous-namespace)`.

## Networking, SQLite & Parsing

- **Qt `emit`/`slots` macro collision with `<ada.h>`**: Qt defines `emit` and `slots` as preprocessor macros, colliding with `ada/url_pattern_list-inl.h` member names. Guard `#include <ada.h>` with `#pragma push_macro("emit")` / `#pragma push_macro("slots")` + `#undef` + `#pragma pop_macro` so `clang-format` header sorting stays safe.
- **System proxy detection & timeout propagation**: Enable `QNetworkProxyFactory::setUseSystemConfiguration(true)` and use `QNetworkProxy::DefaultProxy` by default, reserving `QNetworkProxy::NoProxy` for explicit per-site Direct overrides. Keep `RequestOptions::timeoutMs` defaulted to `0` so requests inherit `HttpClient::defaultTimeoutMs()` configured by `SettingsService::applyProxy()`.
- **lexbor `Document.textContent` returns `NULL`**: Per the W3C DOM spec, `lxb_dom_node_text_content()` returns `NULL` on `LXB_DOM_NODE_TYPE_DOCUMENT`. `HtmlNode::innerText()` must dereference `m_doc->dom_document.element` for document nodes.
- **RE2 Unicode & emoji literals**: UTF-8 byte escapes (`\xF0\x9F...`) inside raw strings are interpreted by RE2 as Latin-1 codepoints. Use RE2 codepoint escapes (`\x{1F464}`, `\x{1F4BE}`, `\x{2699}`) for non-ASCII literals, and precompile hot-path patterns as `static const re2::RE2`.
- **Cross-site BTIH deduplication**: Some feeds (e.g. DMHY RSS) emit 32-char Base32 infoHashes while others emit 40-char hex. Normalize all hashes to 40-char lowercase hex via `normalizeInfoHash()` before inserting into `TorrentTableModel` or `SubtitleGroupTreeModel`.

## Providers & Search Dispatch

- **`Category::All` specialist dispatch trap**: `SearchOrchestrator::isProviderCompatibleWithCategory()` returns `true` for any provider whose `supportedCategories()` contains `Category::All` (even during a narrow category search like Books or Music). Never include `Category::All` in a specialist provider's `supportedCategories()`; `Category::All` searches already match every enabled provider unconditionally.
- **Query syntax & non-ASCII quirks**:
  - `apibay.org` strips non-ASCII characters and falls back to Top-100 on empty queries; `PirateBayProvider` requires an IMDb ID or >= 2 ASCII alphanumerics (falling back to Latin metadata aliases). `TorrentDownloads` and `RuTor` similarly skip pure-CJK queries without Latin aliases.
  - `torrents-csv.com` forwards queries to PostgreSQL `tsquery` and `archive.org` forwards them to Lucene/Solr; sanitize metacharacters before building URLs and skip requests that sanitize to empty.
  - `TorrentDownloads` and `LimeTorrents` append trailing HTML/script after `</rss>` — truncate at `</rss>` before passing to `pugixml`.
  - `DistroWatch` and Wikimedia (`zh.wikisource.org`) require a descriptive application `User-Agent` (`BTSearcher/1.0 (...)`) and reject spoofed browser User-Agents with HTTP 403/429.
  - `TheRARBG` detail pages return HTTP 404 without a trailing slug segment (`/post-detail/<pk>/<slug>/`).
  - `Tsukihime` serves API requests on `api.tsukihime.org/v1/search/torrents` while web pages live at `tsukihime.org/view/{id}`; filter `is_adult != 0` and ignore SeaDex `<redacted>` private-tracker hashes.
  - Avoid adding `btdig.com` (aggressive TLS resets) or Cloudflare/login-gated trackers.

## Qt 6 UI, ElaWidgetTools, Wayland & Accessibility

- **Global QSS breaks native/Ela controls**: Keep `QApplication::setStyleSheet(QString())` empty. Non-empty global stylesheets wrap the active style in `QStyleSheetStyle`, breaking rounded menus and native primitives. Style only leaf widgets when needed and rely on `UiThemeHelpers` palette helpers (`QPalette::PlaceholderText`, `mutedTableTextColor`, etc.) rather than inline `palette(...)` QSS.
- **ElaWidgetTools + Qt 6.12 + Wayland**:
  - `ElaWidgetTools` requires `QtCorePrivate`, `QtGuiPrivate`, and `QtWidgetsPrivate`, plus patches in `xmake/patch_ela.lua` for Qt 6.12 `QChar` conversions, 3x HiDPI icons, opaque Wayland combo popups with zero outer margins, `ElaTableViewStyle` `qobject_cast<const QTableView*>` + `Qt::ForegroundRole`, `ElaAppBar` button hit-testing, and restoring the native system font after `eApp->init()`.
  - Upstream `ElaColorAnimation::ColorKey` stored a mutable `QPersistentModelIndex` as a `QHash` key, crashing `QHash::rehash()` (`ASSERT: "it.isUnused()"`) on model reset/sort. `patch_ela.lua` replaces the key with immutable value fields and stores `QPersistentModelIndex` in `ColorState` only.
  - Wayland discrete wheel scrolling attaches non-null `pixelDelta()`, bypassing `ElaScrollAnimation`, and upstream `ElaScrollAnimation` ran at fixed 60 Hz with `stop(); start();` per tick. `patch_ela.lua` patches `ElaScrollBar`, `ElaScrollAnimation`, `ElaTableView`, `ElaTreeView`, and `ElaColorAnimation` for refresh-synced retargeting and `O(1)` animation lookup.
- **Hidden-tab state persistence**: `QWidget::isVisible()` is `false` whenever an ancestor page (e.g. Search tab while viewing Favorites) is hidden, and `QSplitter::saveState()` records width `0` for hidden panes. Persist explicit preference flags (`!isHidden()`) and cache `m_lastValidSplitterState` only while the detail panel width >= `minimumWidth()`.
- **Qt 6.9 `QAccessibleAnnouncementEvent`**: Emit live screen-reader announcements with `QAccessibleAnnouncementEvent` (via `AccessibilityHelper::announce()` or `announceAccessibility()`), never by overwriting `MainWindow::setAccessibleDescription()`.
- **Qt `lupdate` extraction**: Wrapping `QCoreApplication::translate()` in custom helper functions (like `metadataTr(text)`) hides all strings from `lupdate`. Call `tr()` or `QCoreApplication::translate("context", "literal")` directly at every call site.
