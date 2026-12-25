# English interfaces for desktop, Android and the web (2026-12-25)

The desktop client, both Android editions and the bundled web shell now expose
complete **English** interfaces next to **简体中文**. Each front end chooses a
default from its host environment or browser and can be switched by the user
where the platform allows it.

## Desktop client

* `nj_client_settings` has a `language` field: `0` = auto, `1` = Chinese,
  `2` = English. It is stored as `language=<0|1|2>` in `client.conf`.
* `nj_client_language_effective()` applies the choice. Auto checks `LC_ALL`,
  then `LC_MESSAGES`, then `LANG`; `C`/`POSIX` and non-`zh` locales select
  English, and an unset locale falls back to Chinese. A `zh` prefix selects
  Chinese.
* **Settings → Language** cycles the choice and updates the UI immediately.
  `nj_client_bind_label()` keeps its Chinese configuration labels; the UI
  translates them at draw time.
* The visible strings in `src/client/nj_client_ui.c` were routed through one
  `ui_tr()` lookup. Help text, footer hints, settings labels/values, game
  library states and modal messages use the same table. `ui_tr()` returns the
  original text for Chinese and an English translation when English is active;
  strings outside the table fall through unchanged.
* Dynamic messages keep their format placeholders; the translation table is
  byte-sorted and is compiled into the client without a runtime dependency.

## Android

Both the standard (`src/port/android/java`) and legacy
(`src/port/android/legacy/java`) editions contain a package-private `Loc` class.
`Loc.english()` reads `Locale.getDefault().getLanguage()`: a `zh` prefix keeps
Chinese and every other language selects English. `Loc.t()` looks up the
English string and falls back to the original on a missing entry.

The two message maps contain 471 modern and 82 legacy entries. Every
player-visible Chinese literal in the Java sources is wrapped in `Loc.t(...)` at
the literal's original position, so concatenated sentences keep their order and
existing format `/ date` patterns are unchanged. Translations keep leading and
trailing whitespace, newlines and `printf`-style placeholders.

Two comparisons used labels as their identity and therefore wrap both operands:
`PadEditActivity` (`Loc.t("居中").equals(label)`) and `GameActivity`
(`Loc.t("空").equals(when)`). `LocTest` covers the default locale switch,
labels, sentence fragments, date patterns, spacing and unknown-string fallback.

## Web shell

`web/js/i18n.js` already had two complete message tables; the missing English
pieces were page metadata and first-paint language. The shell now:

* reads `localStorage["nj2me.lang"]` first and otherwise uses
  `navigator.language` (`zh*` → Chinese, everything else → English);
* uses an inline bootstrap in `web/index.html` to set
  `document.documentElement.lang` and the document title before the
  stylesheet loads, then lets `i18n.js`/`main.js` set the toggle label and
  library text;
* uses a language-neutral `index.html` title and `manifest.json` name (the
  manifest description stays English, since manifest metadata is not localized
  by the browser);
* bumps the service-worker cache to `nj2me-shell-2026-12-25a` so installed
  shells pick up the new metadata (the later web device-profile work bumps it
  again to `nj2me-shell-2026-12-25b`);

`tools/web_test/web_browser_test.mjs` now switches to English and verifies
`html[lang]`, the title, the button label, the search placeholder and the saved
preference, then switches back to Chinese. All 45 browser checks passed at the
time (46 after the later device-profile check).

## Verification

* `tools/check_android_java.sh` — all Java tests pass, including 10 `LocTest`
  checks.
* Modern Android sources compile against `android-34/android.jar`; legacy
  sources compile with a dummy `R` class.
* `ctest -R 'test_client_(config|ui)'` — both desktop client tests pass.
* `tools/web_test/web_browser_test.mjs` — 45/45 browser checks passed at the
  time (46/46 after the later device-profile check).
* `ctest --test-dir build -j4` — 235/235 registered tests pass.
