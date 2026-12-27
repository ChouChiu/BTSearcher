# AGENTS.md

Agent guidelines and engineering rules for **BTSearcher**.

## Project Overview

- **Stack**: C++23 (`CMAKE_CXX_STANDARD 23`, `CMAKE_CXX_EXTENSIONS OFF`) + Qt 6 Widgets (`Core`, `Gui`, `Widgets`, `Network`, `Sql`, `LinguistTools`, `Test`), `Qt6Keychain`, `pugixml`, `gumbo-parser`, `spdlog`, `nlohmann_json`, `re2`, and `GTest`.
- **Architecture**: Feature-Driven layout:
  - `src/shared/` — Domain models, structured logging (`spdlog`), networking (`HttpClient`, `SiteCookieJar`, `HtmlDocument`), `CredentialStore`, and SQLite `AppDatabase`.
  - `src/features/` — Self-contained vertical features (`disclaimer`, `library`, `metadata`, `providers`, `search`, `settings`).
  - `src/app/` & `src/main.cpp` — Application shell (`MainWindow`, `AppContext`, `TorrentActionController`, `UiStateStore`, `SiteStatusDialog`, `ShortcutsDialog`, `ThemeManager`, `AboutDialog`).
  - `tests/` — Offline GoogleTest suites (`test_shared`, `test_metadata`, `test_providers`, `test_torrent_proxy_model`, `test_library_and_disclaimer`, `test_gui_smoke`).
- **License & Headers**: GNU AGPL v3.0 (`LICENSE`). Every `.h`, `.cpp`, `CMakeLists.txt`, `.cmake`, and `.qss` file MUST begin with `SPDX-License-Identifier: AGPL-3.0-or-later`.
- **Build & Tooling (`CMakePresets.json` + `vcpkg.json`)**:
  ```bash
  cmake --preset system-debug && cmake --build --preset system-debug -j$(nproc)
  ```
- **Test**:
  ```bash
  ctest --preset system-debug
  ```
- **Format & Lint**:
  ```bash
  cmake --build build --target format-check && cmake --build build --target lint
  ```
- **Binary**: `./build/btsearcher` (or `./build-release/btsearcher` for `system-release`)
- **Compliance Policy**: Never automate, solve, or bypass CAPTCHAs, Cloudflare challenges, or anti-bot gates. Built-in sources must be public, login-free, and zero-Cloudflare; legal compliance disclaimers must remain intact.

## The Eight Honors and Eight Shames

1. **Shame in guessing interfaces blindly; honor in reading and verifying them carefully.**
2. **Shame in vague execution; honor in seeking explicit confirmation.**
3. **Shame in inventing business logic blindly; honor in confirming with humans.**
4. **Shame in reinventing interfaces; honor in reusing existing ones.**
5. **Shame in skipping verification; honor in testing proactively.**
6. **Shame in breaking architecture; honor in following established conventions.**
7. **Shame in pretending to understand; honor in being honest about what you don't know.**
8. **Shame in blind modifications; honor in careful, deliberate refactoring.**

## Core Engineering Rules

1. **First-Principles Thinking**: Confirm the real goal, constraints, and success criteria before acting; do not blindly follow conventions.
2. **Proportional Communication**: Reply directly to simple questions; use `answer-me-with-html` for complex explanations.
3. **Pitfall Handoff (`HANDOFF.md`)**: Document every pitfall and lesson learned in `HANDOFF.md`, and always read `HANDOFF.md` before starting any new task to avoid repeating past mistakes.
4. **Production Performance Criteria**: For any task involving release, deployment, or production environments, explicitly include performance overhead in both design and acceptance criteria.
5. **UI Minimalism**: Avoid unnecessary secondary labels and descriptions. Let the layout do the explaining.
