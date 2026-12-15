# WelcomeHub (All-in-One)

One single PS5 payload (**`WelcomeHub.elf`**) that:
* **Unlocks the PS5 Welcome Hub** automatically (no browser popups, no manual clicking),
* **Stops it from disappearing** after restarts,
* **Adds custom widgets** (like Console Stats, Playtime Tracker, Weather, and more).

---

## Before You Start

You need a jailbroken PS5 on firmware **10.00 – 13.60** *(older firmwares below 10.00 do not have the Welcome Hub)*.

If your profile is not fake-activated / fake-signed-in yet, you can do it in one click inside the built-in **Account Setup** tab at `http://<YOUR-PS5-IP>:8098` after launching `WelcomeHub.elf`.

---

## How to Use

1. **Download `WelcomeHub.elf`** from the latest build in the **Actions** tab (click the latest green run → download **`WelcomeHub`**).
2. **Add `WelcomeHub.elf` to your jailbreak autostart** (or send it with your Payload Sender).
3. **Wait a few seconds:**
   * If your Welcome Hub was turned off, the PS5 menu will refresh once automatically and the Welcome Hub will appear — **no need to sign out or click anything**.
   * On every next restart, the Welcome Hub stays enabled and your custom widgets load automatically.

---

## How to Add Custom Widgets

While `WelcomeHub.elf` is running on your PS5, open this address on your phone or PC (connected to the same Wi-Fi/network):

```text
http://<YOUR-PS5-IP>:8098
```

From there you can install widgets with one click, or upload any `.zip` file from the `widgets/` folder included in the download:
* **Playtime Tracker** — tracks full PS5/PS4 playtime history from `sl2_log.db` + live active session time
* **Now Playing** — active/last game spotlight with cover art, session & total playtime, and 1-click launch
* **Game Picker** — picks a random game from your installed PS5/PS4 library and launches it directly
* **Recent Captures** — live photo frame showing your latest local PS5 screenshots
* **Upcoming PS Releases** — hottest upcoming PS5/PS4 game releases with live countdowns (no API key needed)
* **MINI Status Strip** & **Mini Calendar** — compact status pill & offline monthly calendar
* Plus upstream widgets: **Console Stats**, **Network Info**, **Payload Monitor**, **Payload Launcher**, **Weather**, **Home Assistant**

---

## Troubleshooting

* **Welcome Hub says "Can't load - Something went wrong":**
  Make sure you completed fake account activation & fake sign-in. If it still fails, your PS5 may need a **System Feature Update** *(turn off automatic System Software Updates first so your firmware does not update!)*.
* **First time opening Welcome Hub with widgets:**
  The very first time you open the Welcome Hub, you may see a short notification saying it is patching your hub build on the console. This only happens once and is saved for future restarts.
* **Custom widgets in the PS button menu (Control Center):**
  Disabled (`Off`) by default so the PS button menu stays stock (including after Rest Mode). If you want your custom widgets accessible there via `L2` / `R2`, enable it in **Welcome Hub → Settings → Control Center**.
* **Want to undo everything?**
  A clean backup of your original system database is automatically saved on your PS5 at `/system_data/priv/mms/app.bckdb`.

---

## Credits

* **[Mahdi Hosseini (@ghost1372)](https://github.com/ghost1372/WelcomeHubActivator)** — original Welcome Hub activation method.
* **[geodox](https://github.com/geodox/ps5-wh-widgets)** — custom Welcome Hub widgets framework & Widget Store.
* **[notmaj0r](https://github.com/notmaj0r/ProsperoMgr)** — offline account activation & PS5 fake sign-in implementation (GPL-3.0).
* **[ps5-payload-dev](https://github.com/ps5-payload-dev/sdk)** — PS5 Payload SDK.
