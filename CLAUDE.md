# Working rules for Claude (terminal and chat)

This file is read by Claude Code in the terminal. The chat with Claude uses the same rules.

1. **GitHub `main` is the only source of truth.** Start every session with `git pull`. Never work from an old zip.
2. **Before you finish: `git commit` and `git push`**, and tell the user what changed. If you cannot push, say so.
3. **Version every change.** Each source file starts with `File version: N`. Raise it by 1 for every file you change
   (`python3 tools/versions.py changed`), bump `box/version.h` (box firmware) and/or `pi/version.py` (Pi) when behaviour changes,
   and add an entry to the top of `CHANGELOG.md`.
4. **Never commit secrets or personal settings:** `config.h`, `cb_config.py`, databases, logs. Examples only (`*.example.*`).
5. **Do not overwrite the user's own edits.** If a file on the user's machine differs from GitHub (for example `audio.h`), ask which is newer.
6. **Docs in plain English** a 12-year-old can follow; English file names. Brief answers, ask when unsure.
7. Run `python3 tools/versions.py check` before committing.

Layout: `box/` ESP32 firmware (Arduino IDE), `pi/` Raspberry Pi software (Flask + SQLite), `docs/` guides, `tools/` helper scripts.
