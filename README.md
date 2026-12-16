<p align="center">
  <img src="assets/banner.png" alt="WelcomeHub — PS5 Activator, Custom Widgets & Built-in Store" width="100%" />
</p>

<p align="center">
  <a href="https://github.com/HSgod/WelcomeHub/releases/latest">
    <img src="https://img.shields.io/github/v/release/HSgod/WelcomeHub?color=0070D1&label=Release" alt="Latest Release" />
  </a>
  <a href="https://github.com/HSgod/WelcomeHub/actions/workflows/build.yml">
    <img src="https://github.com/HSgod/WelcomeHub/actions/workflows/build.yml/badge.svg" alt="Build Status" />
  </a>
  <img src="https://img.shields.io/badge/PS5_Firmware-10.00_--_13.60-0070D1?style=flat" alt="PS5 Firmware 10.00 - 13.60" />
  <img src="https://img.shields.io/badge/Payload-WelcomeHub.elf-111827?style=flat" alt="WelcomeHub.elf" />
  <a href="LICENSE">
    <img src="https://img.shields.io/badge/License-GPL--3.0-22C55E?style=flat" alt="GPL-3.0 License" />
  </a>
  <a href="https://discord.gg/Gv3dtgbc8">
    <img src="https://img.shields.io/badge/Discord-Join_Server-5865F2?style=flat&logo=discord&logoColor=white" alt="Discord" />
  </a>
</p>

<p align="center">
  <strong>One all-in-one PS5 payload (<code>WelcomeHub.elf</code>)</strong> built on top of <a href="https://github.com/geodox/ps5-wh-widgets">geodox's <code>ps5-wh-widgets</code></a> (MIT), <a href="https://github.com/ghost1372/WelcomeHubActivator">ghost1372's activation method</a>, and <a href="https://github.com/notmaj0r/ProsperoMgr">notmaj0r's ProsperoMgr</a> (GPL-3.0) — automatically unlocking the Welcome Hub and bundling custom widgets + a redesigned Web Store in a single payload.
</p>

---

## Features

- **Automatic Unlock & Permanent Lock** — enables the Welcome Hub in `app.db` with SQLite triggers so it never disappears after reboots (no browser popups, no manual sign-out).
- **Custom Widgets & On-Console Auto-Patching** — injects custom widgets directly into the PS5 Welcome Hub without modifying system binaries on disk.
- **Built-in Widget Store (`:8098`)** — install, update, upload `.zip` packages, or remove widgets from your phone or PC browser.
- **Safe 1-Click Offline Account Setup** — optional fake activation & fake sign-in built into the Store (creates a registry backup first and never overwrites an existing Account ID / saves).

---

## Quick Start

> **Requirements:** Jailbroken PS5 on firmware **10.00 – 13.60** *(firmwares below 10.00 do not include the Welcome Hub)*.

1. **Download `WelcomeHub.elf`** from **[Releases](https://github.com/HSgod/WelcomeHub/releases/latest)** *(or grab the latest dev build from [Actions](https://github.com/HSgod/WelcomeHub/actions))*.
2. **Send `WelcomeHub.elf` to your PS5** (or add it to your jailbreak autostart).
   - If the Welcome Hub was hidden, the PS5 menu refreshes once automatically and it appears right away.
3. **Open the Widget Store** from any phone or PC on the same Wi-Fi/LAN:
   ```text
   http://<YOUR-PS5-IP>:8098
   ```
   - *(Optional)* If your offline profile isn't fake-activated / fake-signed-in yet, open the **Account Setup** tab in the Store and click **Fake Activate & Sign-In**.

---

## Widgets

Install any widget with one click from the built-in Widget Store (`http://<YOUR-PS5-IP>:8098`), or drag-and-drop any custom widget `.zip` file.

### Community Widgets (`HSgod`)

| Widget | Size | Description |
|---|---|---|
| **Playtime Tracker** | `LARGE` | Full PS5/PS4 playtime history from `sl2_log.db` + live active session timer with cover art |
| **Now Playing** | `DEFAULT` | Active / last played game spotlight with cover, session & total time, and 1-click launch (`X`) |
| **Game Picker** | `DEFAULT` | Picks a random game from your installed PS5/PS4 library (with filters) and launches it (`X`) |
| **Recent Captures** | `LARGE` | Live photo frame rotating through your latest local PS5 screenshots with game titles |
| **Upcoming PS Releases** | `LARGE` | Hottest upcoming PS5 & PS4 releases with live countdowns (no API key, works with Sony DNS blocked) |
| **MINI Status Strip** | `MINI` | Compact top-bar pill showing console clock, APU temperature, optional fan speed, and free space |
| **Mini Calendar** | `LARGE` | Clean offline monthly calendar with today highlighted and `L1` / `R1` month browsing |

Also includes the official upstream catalog from **geodox**: *Console Stats*, *Network Info*, *Payload Monitor*, *Payload Launcher*, *Weather*, and *Home Assistant*.

---

## FAQ & Troubleshooting

<details>
<summary><strong>Welcome Hub says "Can't load — Something went wrong"</strong></summary>

Make sure your profile has completed fake activation & fake sign-in (available in **Account Setup** inside the Widget Store, then sign out and back in once). If it still fails, your PS5 may need a **System Feature Update** *(disable automatic System Software Updates first so your firmware does not update!)*.

</details>

<details>
<summary><strong>First time opening Welcome Hub shows a patching notification</strong></summary>

On the very first launch with custom widgets, `WelcomeHub.elf` patches your console's exact Welcome Hub bytecode automatically in memory and caches the delta to `/data/wh-widgets/hubs/`. Every future restart loads immediately.

</details>

<details>
<summary><strong>Can I show custom widgets in the PS button menu (Control Center)?</strong></summary>

This feature is **`Off` by default** so the PS button menu stays stock (including after Rest Mode). If you want access to your widgets there via `L2` / `R2`, enable it in **Welcome Hub → Settings → Control Center**.

</details>

<details>
<summary><strong>How do I undo everything / restore my original database?</strong></summary>

A clean one-time backup of your original system database is automatically saved at `/system_data/priv/mms/app.bckdb`, and any account registry backups are stored in `/data/wh-widgets/account_backups/`.

</details>

---

## Code Attribution & Credits

This repository is an **all-in-one distribution** combining upstream projects with additional activator code, custom widgets, backend endpoints, and stability fixes:

| Path / Component | Upstream / Author | License | What it covers |
|---|---|---|---|
| `bridge/framework/` *(core)* & `bridge/tools/` | **[geodox (`ps5-wh-widgets`)](https://github.com/geodox/ps5-wh-widgets)** | MIT ([`bridge/LICENSE`](bridge/LICENSE)) | Hermes/RNPS injection engine (`hookpoint.c`, `install.c`, `remote.c`, `hubpatch.c`, `hubauto.c`, `prelude.c`, `wh_detour.h`), `loader.js` SDK, base `server.c`, and base `game.c`. |
| `bridge/widgets/` *(8 base widgets)* | **[geodox (`ps5-wh-widgets`)](https://github.com/geodox/ps5-wh-widgets)** | MIT ([`bridge/LICENSE`](bridge/LICENSE)) | Official upstream widgets: `console-stats`, `hello-mini`, `hello-wh`, `home-assistant`, `network-info`, `payload-launcher`, `payload-monitor`, `weather`. |
| `activator/wh_db.{c,h}` | **HSgod** *(based on **[ghost1372](https://github.com/ghost1372/WelcomeHubActivator)**)* | GPL-3.0 | Standalone lock-free (`?immutable=1` pre-check) `app.db` Welcome Hub enabler & SQLite persistence triggers. |
| `activator/wh_signin.{c,h}` & `third_party/npdat/` | **[notmaj0r (`ProsperoMgr`)](https://github.com/notmaj0r/ProsperoMgr)** *(adapted by HSgod)* | GPL-3.0 | Optional safe 1-click offline account activation & fake sign-in with registry backup. |
| `activator/wh_playtime.*`, `wh_games.*`, `wh_captures.*` + 7 custom widgets + `bridge/` modifications | **HSgod** | GPL-3.0 | Native C endpoints (`/__playtime`, `/__games`, `/__appicon/`, `/__captures`, `/__capture/`), resident playtime session timer in `game.c`, 7 custom widgets (`playtime-tracker`, `now-playing`, `game-picker`, `recent-captures`, `upcoming-releases`, `mini-status`, `mini-calendar`), redesigned `store.html`, persistent `.bg.json` backgrounds, multi-threaded `/__bg/` + `HEAD` streaming, RNPS `<Image>` crash fixes, and Control Center defaulting to `Off`. |
| `sdk/` | **[ps5-payload-dev](https://github.com/ps5-payload-dev/sdk)** | GPL-3.0 | PS5 Payload SDK submodule. |

The combined all-in-one binary and repository additions are licensed under **[GPL-3.0](LICENSE)**; upstream `ps5-wh-widgets` code remains under its original **[MIT License](bridge/LICENSE)** (`Copyright (c) 2026 geodox`).
