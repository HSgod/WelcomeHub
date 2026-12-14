# WelcomeHubActivator (Headless + All-in-One WHBridge)

A PS5 ELF payload suite for firmware **10.00–13.60** that activates the native **Welcome Hub** (`NPXS40063`), locks its visibility permanently in `app.db` using SQLite triggers, and bundles **[ps5-wh-widgets](https://github.com/geodox/ps5-wh-widgets)** (`wh_bridge.elf`) + custom widgets into a single clean repository.

---

## Payloads Included

| File | What it does | Autostart needed? |
| --- | --- | --- |
| **`wh_bridge.elf`** *(All-in-One)* | Activates Welcome Hub + installs SQLite auto-lock triggers + automatically reloads `SceShellUI` if `visible` was `0` + loads custom Welcome Hub widgets & asset server. | **Yes** (replaces both `WelcomeHubActivator` and `WelcomeHubBridge`) |
| **`WelcomeHubActivator-v2.0.0.elf`** | Lightweight, headless activator (no browser UI, no HTTP server). Ensures `tbl_contentinfo`, sets `visible = 1`, installs SQLite auto-lock triggers, and exits silently if already active. | **No** (run once; optional as a safeguard) |
| **`wh_kill.elf`** | Utility payload to cleanly respawn `SceShellUI` while keeping the jailbreak active. | No |

---

## Repository Structure

```text
├── activator/            # Rewritten headless activator & shared wh_db.c core
├── bridge/
│   ├── framework/        # WHBridge C runtime, loader.js, Widget Store & build.sh
│   ├── tools/            # Loader minifier & fidmaps
│   └── widgets/          # Built-in & custom widgets (incl. playtime-tracker, quick-connect)
├── third_party/sqlite/   # Shared SQLite amalgamation
└── sdk/                  # ps5-payload-dev/sdk submodule
```

---

## How It Works

1. **Database Backup:** Automatically backs up `/system_data/priv/mms/app.db` to `/system_data/priv/mms/app.bckdb` once (never overwrites an existing backup).
2. **Activation & Normalization:** Ensures the `NPXS40063` entry exists in `tbl_contentinfo` and sets `visible = 1` across all `tbl_iconinfo_*` tables.
3. **SQLite Auto-Lock Triggers:** Installs `AFTER UPDATE` and `AFTER INSERT` SQLite triggers (`trg_wh_keep_visible_upd_*` and `trg_wh_keep_visible_ins_*`) directly inside `app.db`. Whenever the PS5 OS attempts to hide the Welcome Hub (e.g. after DNS / NanoDNS checks — even before jailbreak loads), SQLite immediately restores `visible = 1`.
4. **Automatic `SceShellUI` Reload (`wh_bridge.elf`):** If `visible` was `0` when `wh_bridge.elf` started, it automatically respawns `SceShellUI`, waits for the new PID, and attaches the widget hook immediately. On subsequent boots (`visible` already `1`), `SceShellUI` is left untouched.
5. **On-Console Widget Patching:** `wh_bridge.elf` uses `hubauto.c` to patch your console's Welcome Hub build on first open and caches the delta in `/data/wh-widgets/hubs/`.

---

## Requirements

* PS5 running firmware **10.00–13.60** (Welcome Hub does not exist below 10.00).
* Fake account activation & fake sign-in completed beforehand (e.g. via [ProsperoManager](https://github.com/notmaj0r/ProsperoMgr/releases/)).
* If the Welcome Hub fails to load, your console may need a **System Feature Update** (not a regular System Software Update).

---

## Building

Pre-built ELFs and packaged widget `.zip` files are automatically compiled on every push via **GitHub Actions** (`.github/workflows/build.yml`) and uploaded as the **`WelcomeHub-ELFs`** artifact.

To build locally on Linux / WSL2 with [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk):

```sh
# Standalone headless activator
make -C activator

# All-in-one WHBridge + Activator + widget zips
npm --prefix bridge/tools ci
node bridge/tools/build_loader.js
bash bridge/framework/build.sh
```

---

## Credits

* **[Mahdi Hosseini (@ghost1372)](https://github.com/ghost1372/WelcomeHubActivator)** — original `WelcomeHubActivator` payload and `app.db` / `tbl_contentinfo` fix.
* **[geodox](https://github.com/geodox/ps5-wh-widgets)** — `ps5-wh-widgets` (`wh_bridge.elf`, on-console `hubauto` patcher, widget loader, and `wh_kill.elf`).
* **[ps5-payload-dev](https://github.com/ps5-payload-dev/sdk)** — PS5 Payload SDK (`prospero-clang` toolchain).
