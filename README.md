<div align="center">

<img src="docs/themora_mark.png" width="96" alt="Themora icon">

<img src="docs/banner_3ds.gif" width="400" alt="Themora banner: a purple 3DS opens and hearts, stars and notes pop out">

# Themora — theme downloader

**Browse thousands of 3DS themes, splashes and badges right on your 3DS, and install them with one press.**

Themes come from **[Themezer](https://themezer.net/3ds)** and **[Theme Plaza](https://themeplaza.art)**, in one app for the Nintendo 3DS / 2DS family.
Everything you download shows up straight away in **Anemone3DS**.

[**Download the latest release**](../../releases/latest) · [How to install](#-installing) · [How to use](#-how-to-use) · [FAQ](#-faq)

<a href="https://www.patreon.com/ronokopl"><img src="https://img.shields.io/badge/Support%20me%20on-Patreon-FF424D?style=for-the-badge&logo=patreon&logoColor=white" alt="Support me on Patreon"></a>

</div>

---

## ✨ What it can do

| | |
|---|---|
| 🌍 **Two theme sites in one** | Themezer (the default, with the most features) and Theme Plaza. Switch with the **TZ / Plaza** button next to the tabs. |
| 🎨 **Find exactly what you want** | Themes, splash screens and badge sets with the same filters as Themezer's website: sort, tags, colours, BGM, custom cursor, sounds, layout types and more. Tap a filter to see all its choices at once, pick several tags together and search every tag (adult tags too when your account shows adult content). |
| 🪄 **Install in the app** | Tap **Install** and a theme goes straight onto your HOME Menu (with music, without music, or only its music), or a splash becomes your Luma3DS boot splash. No Anemone3DS needed. |
| 🔀 **Theme shuffle** | Pick 2–10 downloaded themes and install them as a HOME Menu shuffle, or save them as a named **shuffle set** to install again in one tap. |
| 🏷️ **Tags & ratings** | Tag your downloads (32 ready-made tags, or make your own like folders) and give them 1–5 stars, then filter and sort by them. |
| 🎰 **Extras** | Theme of the day, seasonal picks, recently viewed, followed creators, a theme roulette, a duplicate finder, a storage view, achievements and a random boot splash each time you open the app. |
| 📱 **Share** | Show a QR code for any theme so a friend can open it on their phone. |
| 📂 **Your downloads** | Everything in `/Themes`, `/Splashes` and `/Badges` on your SD card (also what you got with Anemone3DS), in separate tabs, sorted and filtered (by colour too) how you like, favorites on top, with each theme's icon and smooth touch scrolling. Each one opens a full details page with its previews, music and sounds. |
| ⬇️ **Download queue** | Pick as many items as you like. They download one after another with a progress bar. |
| 🎵 **Hear before you install** | Play a theme's **background music** and try its **sound effects** (cursor, opening apps, folders…) before downloading. |
| 🖼️ **Full-screen preview** | See any theme exactly as it looks on both screens. |
| ❤️ **Favorites & history** | Save themes for later, and see (or delete) everything you've downloaded. |
| 🏅 **Badges on your HOME Menu** | *(Experimental)* Put downloaded badge sets directly on your HOME Menu, with an automatic backup. |
| 🌈 **Make it yours** | 10 colour themes for the app itself (including black & white), each with a light mode, and 3 styles of UI sounds. |
| 🔄 **Updates itself** | Get new versions straight from GitHub inside the app. |

## 📸 Screenshots

<table>
<tr>
<td align="center"><img src="docs/screenshots/browse_sel.png" width="200"><br><sub>Browse with a big preview</sub></td>
<td align="center"><img src="docs/screenshots/detail.png" width="200"><br><sub>Theme details, BGM playing</sub></td>
<td align="center"><img src="docs/screenshots/sfx.png" width="200"><br><sub>Try the theme's sounds</sub></td>
<td align="center"><img src="docs/screenshots/full.png" width="200"><br><sub>Full-screen preview</sub></td>
</tr>
<tr>
<td align="center"><img src="docs/screenshots/plaza_top.png" width="200"><br><sub>Theme Plaza, most downloaded</sub></td>
<td align="center"><img src="docs/screenshots/splashes_popular.png" width="200"><br><sub>Most-downloaded splash screens</sub></td>
<td align="center"><img src="docs/screenshots/queue_mid.png" width="200"><br><sub>Download queue</sub></td>
<td align="center"><img src="docs/screenshots/menu.png" width="200"><br><sub>Menu & settings</sub></td>
</tr>
</table>

## 📥 Installing

You need a 3DS with custom firmware (Luma3DS). Themora installs themes itself; for splashes you also need **[Anemone3DS](https://github.com/astronautlevel2/Anemone3DS)**.

**Option A: scan the QR code with FBI (easiest)**

<img src="docs/fbi_qr.png" width="200" align="right" alt="QR code: latest Themora.cia">

1. On your 3DS, open **FBI** → **Remote Install** → **Scan QR Code**.
2. Point the 3DS camera at this QR code and confirm.
3. FBI downloads and installs the latest **`Themora.cia`**. It always points to the newest release.

<br clear="right">

**Option B: CIA from the release page**
1. Download **`Themora.cia`** from the [latest release](../../releases/latest).
2. Copy it to your SD card (for example into a `cias` folder).
3. On your 3DS, open **FBI** → **SD** → find the file → **Install CIA**.

**Option C: Homebrew Launcher**
Copy **`Themora.3dsx`** into the `/3ds/` folder on your SD card and open it from the Homebrew Launcher.

**Option D: Universal Updater**
In Universal Updater go to **Settings → Select UniStore → Add new → Add with keyboard** and enter:
```
https://raw.githubusercontent.com/ronokopl/Themora-3DS/main/themora.unistore
```
Then find *Themora* in that store and install it.

### Coming from "Themezer + Plaza (experimental)"?

Themora is the new name of that app. Update it from inside the app (**START → Updates**) and it becomes Themora. Your settings, favorites, download list and badge backup come along. The regular *Themezer Browser* app isn't affected.

### Updating

The app updates itself: in the menu (**START**) tap the **Updates** button in the top right (or press **Y**), then **Download & install** and **Restart the app now**.
It checks GitHub when it starts and tells you when a new version is out. No FTP or FBI needed.

## 🕹️ How to use

1. **Browse.** Use the tabs at the top for Themes, Splashes and Badge Sets. Move with the D-pad or tap a card.
2. **Look closer.** Press **A** (or tap the selected card) to open its details. Listen to the BGM with **Y**, try the sounds with **L**, or see it full screen with **R**.
3. **Download.** Press **A** on the details page. The item joins the queue, and you can keep browsing.
4. **Install it.** Tap **Install** on the details page (or in **Menu → Downloaded**) and choose with or without music. When it says *Theme installed*, tap **Apply now**: Themora closes and the power menu opens, press **HOME** there (the .3dsx version restarts the console instead). HOME is blocked until then, because HOME Menu only picks up a new theme after it restarts.
   A splash installs to `/luma/` and shows the next time you turn on your 3DS. Everything you download also shows up in **Anemone3DS**.

### Downloaded list

**Menu → Downloaded** has a tab each for themes, splashes and badges (D-pad left/right). **L** changes the sort and filters (colour, your tags, your rating), **Y** installs, **R** adds a theme to the shuffle (then tap **Shuffle**, or press **ZR** to save the picked themes as a shuffle set), **X** deletes. Drag with the stylus to scroll.

### Controls

| Button | Browsing | Details page |
|:---:|---|---|
| **D-pad / Circle Pad / touch** | Move around | Move between the buttons (**A** presses the one in the ring) |
| **A** | Open details | Download |
| **B** | Filters (Theme Plaza: sort) | Back |
| **X** | Favorite | Favorite |
| **Y** | Search | Play / stop BGM |
| **L / R** | Previous / next page | Theme sounds / full preview |
| **ZL / ZR** | Switch tab | |
| **START** | Menu & settings | Menu & settings |
| **SELECT** | Download queue | |

### Where things are saved

| What | Where on the SD card |
|---|---|
| Themes | `/Themes/<name> (Themezer-ID).zip` or `(ThemePlaza-ID).zip` |
| Splash screens | `/Splashes/<name> (…-ID).zip` |
| Badge sets | `/Badges/<set name>/` (one folder per set) |
| App settings, favorites | `/3ds/Themora/` |

### Theme Plaza

- Tap **Top / Liked / New** (the Filter button) to sort Theme Plaza by **Most downloaded** (the default), **Most liked** or **Newest**. Theme Plaza's app API can only list newest first, so the two top lists are a saved snapshot of the website's top 500 ([`plaza_top.json`](plaza_top.json)), refreshed now and then. Searching always shows live results.
- Theme Plaza sound effects can't be previewed, and the site limits how fast apps can load things. If you browse very quickly, the app pauses for a moment and tells you.

### Seeing NSFW items on Themezer (optional)

Themezer hides adult content unless you're logged in, and its login has a captcha a 3DS can't solve. So you log in once on your phone or PC and send the login to your 3DS:

1. Open **Menu → Account / NSFW login** on your 3DS. It shows a **QR code** and an address like `http://192.168.x.x:8080`.
   That's your own 3DS's address on your home Wi-Fi, so it's different for everyone.
2. Scan the QR code (or type the address, with `http://`) on a phone or PC **on the same Wi-Fi**. The page that opens walks you through it:
   log in on themezer.net, copy the `connect.sid` cookie (PC: press F12 → *Application* / *Storage* → *Cookies*), and paste it in.
3. Done. Your 3DS stays logged in. You can log out from the same screen at any time.

> **Phones:** iPhone browsers can't show cookies, so use a PC for this one-time step. On Android, Kiwi Browser (has F12 tools) or Firefox with the *Cookie-Editor* add-on work.
> You can also type the `connect.sid` value straight into the 3DS keyboard.

### Putting badges on your HOME Menu (experimental)

Anemone3DS can already install badges from `/Badges/`. If you prefer, Themora can do it too:
**Menu → Install badges to HOME Menu → press Install twice.** Your current badges are backed up first
(to `/3ds/Themora/badge_backup/`), and **Restore original badges** on the same screen puts them back.
Restart your 3DS to see the badges.

## ❓ FAQ

**My downloads don't show up in Anemone3DS.**
Make sure you're on a recent Anemone3DS, and that the files are in `/Themes/`, `/Splashes/` or `/Badges/` on the SD card. You can check the exact path in **Menu → Downloaded / installed**.

**It says "Couldn't load" or nothing appears.**
Check that your 3DS is connected to the internet. Press **A** to try again.

**Can I log in with Google, or on the 3DS itself?**
Not directly. Themezer's login needs a captcha that the 3DS browser can't handle, so the app uses the one-time pairing described above.

**The pairing page won't open on my phone.**
Make sure the phone is on the same Wi-Fi as the 3DS (not mobile data or a guest network), type `http://` in front of the address, and keep the Account screen open on the 3DS.

**Install says "No theme data yet".**
Open the HOME Menu theme settings, pick any built-in theme once, then try again.

**I don't like the installed theme / something looks wrong.**
Pick another theme in HOME Menu theme settings (or install a different one). The first install also saves your HOME Menu settings file to `/3ds/Themora/theme_backup/SaveData.dat`.

**The badge install went wrong!**
Open **Menu → Install badges to HOME Menu → Restore original badges**, then restart.

## ❤️ Support

If you enjoy Themora, you can support its development on **[Patreon](https://www.patreon.com/ronokopl)**. It's also in the app under **Menu → Support me on Patreon** (with a QR code for your phone).

<a href="https://www.patreon.com/ronokopl"><img src="https://img.shields.io/badge/Support%20me%20on-Patreon-FF424D?style=for-the-badge&logo=patreon&logoColor=white" alt="Support me on Patreon"></a>

## 🛠️ Building it yourself

<details>
<summary>For developers</summary>

Needs devkitPro (devkitARM, libctru, citro2d/citro3d) and these portlibs:
`3ds-curl 3ds-mbedtls 3ds-jansson 3ds-libjpeg-turbo 3ds-libpng 3ds-zlib 3ds-minizip 3ds-libvorbisidec 3ds-libogg`,
plus `makerom` and `bannertool` (paths at the top of `build.sh`).

```sh
./build.sh          # Themora.3dsx + Themora.cia
./build.sh 3dsx     # only the .3dsx
```

- Icon, flat banner and the 3D banner's logo: `python assets/themora_art.py`. Banner jingles: `python assets/make_art.py <song>`.
- Animated 3D banner (Blender + [pycgfx](https://github.com/skyfloogle/pycgfx)): `python tools/gen_banner_3ds.py`.

</details>

---

<div align="center">
<sub>Unofficial fan-made homebrew, not affiliated with Themezer, Theme Plaza or Nintendo.
All themes, splashes and badges belong to their creators.</sub>
</div>
