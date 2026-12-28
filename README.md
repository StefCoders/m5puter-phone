# m5puter

A small phone-style system for the **M5Stack Cardputer ADV**: music, internet radio, calendar, notes, Discord and a few tools.

The home screen is a carousel — flip through a clock, now-playing, your next events and an app launcher with the left/right arrows.

![Screens](docs/screens.png)

It started as a fork of [Broken Signal](https://github.com/MarcoRR/BrokenSignal) by MarcoRR and has since been rewritten as separate modules.

## Install

Get the files from [Releases](../../releases), or from the latest run under [Actions](../../actions).

| File | Use it with |
|---|---|
| `m5puter-launcher.bin` | [M5Launcher](https://github.com/bmorcelli/Launcher): copy it to the microSD card and install |
| `m5puter-full.bin` | A browser or esptool: write it at address `0x0` |

To flash over USB, open [Espressif's web flasher](https://espressif.github.io/esptool-js/) in Chrome or Edge, connect, and write `m5puter-full.bin` at `0x0`. If the device does not show up, switch it off, hold the **G0** button, plug in USB, then let go.

This replaces what is on the device. You can restore the M5Stack firmware with M5Burner.

## Apps

| App | What it does |
|---|---|
| **Music** | MP3, M4A, AAC, HE-AAC v1 and v2, FLAC and WAV from `/Music`. Tags, seeking, shuffle, repeat, recent tracks, volume bar. |
| **Radio** | MP3 and AAC / HE-AAC streams. Press **Add station** (top of the list) to paste a URL. M3U and PLS links, song titles, auto-reconnect, and a full-screen now-playing view (**Tab**). |
| **Calendar** | Up to three ICS links plus `.ics` files on the card. Agenda and month views, repeating events, time zones. Works offline once updated. |
| **Notes** | Plain `.txt` files in `/Notes`, saved as you type. |
| **Discord** | Read and send messages in server channels through your own bot. |
| **Messaging** | Send to Discord/Slack/generic webhooks, and two-way chat over Telegram bots and ntfy.sh topics. |
| **Tools** | IR universal remote, Wi-Fi analyzer, Bluetooth scanner, stopwatch, timer, alarms, USB drive. |
| **Apps** | A store for small Lua apps. Install from a GitHub catalog over Wi-Fi, or drop `.lua` files in `/apps`. |
| **Settings** | Wi-Fi, eight themes, five clock faces, brightness, sleep times, time zone, a 3-band equaliser. |

## Tools

Three small utilities share one slot on the home screen.

**IR remote.** The ADV has an infrared LED (transmit only, on GPIO 44), so it works as a universal remote. Pick a brand (Samsung, LG, Sony, Philips) for a button pad, or run *Turn TVs off* to sweep power codes across many brands at once. There is no IR receiver, so it cannot learn codes from your own remote; the codes come from a built-in library. If a brand uses a code the library does not have, the sweep is the catch-all. The pin can be changed with `ir_pin=` in `settings.txt` if a future board revision moves it.

**Wi-Fi analyzer.** Lists the networks on the air with signal, channel and security, plus a 2.4 GHz channel-usage chart so you can see which channels are busy. It only reads; it joins nothing.

**Bluetooth.** Lists nearby Bluetooth LE devices that are advertising, with name, address and signal. Also read-only. Bluetooth is powered on only while a scan runs.

**USB drive.** Shares the microSD card with a computer over USB-C, so you can edit files on the card without taking it out. Press Enter and the device reboots into a dedicated drive mode; plug it into a computer and the card appears as a USB stick. Hold the side button to reboot back to normal. (The firmware hands the card entirely to USB while this is active, which is why it uses its own mode.)

These are for seeing and using your own gear and surroundings. I did not include the attacking side of tools like Bruce (Wi-Fi deauth, beacon or pairing spam, evil-portal captive pages): those exist to disrupt other people's devices or trick them into giving up passwords, and this firmware does not do that.

**Stopwatch, timer, alarms.** The stopwatch keeps laps; the timer counts down and the alarms repeat daily, and both ring full-screen with a beep from whatever screen you are on. Press **S** to snooze five minutes or **Enter** to dismiss.

**Keeping time without a battery.** The board has no battery-backed clock, so the time is set over the internet (NTP) when Wi-Fi connects, and saved to the card every few minutes. After a power-off the clock starts from the last saved time until Wi-Fi corrects it; across sleep it keeps time on its own.

**Clock faces.** The home clock page has five styles, picked in Settings → Clock face: **Minimal**, **Big** (seven-segment), **Rings** (a sweeping seconds ring), **Analog**, and **Image** - a 240x135 JPG or PNG from the card (`/clock.jpg` by default, or set `clock_image=` in `settings.txt`).

## Messaging

The **Messaging** app sends and (for some transports) receives messages over simple, officially-supported channels. No account passwords or user tokens are involved — only the kinds of credential each service hands out for exactly this purpose:

| Transport | Direction | What you need |
|---|---|---|
| **Discord webhook** | send | A channel webhook URL (Server Settings → Integrations → Webhooks). |
| **Slack webhook** | send | An incoming-webhook URL. |
| **Generic webhook** | send | Any URL that accepts a `{"text":…}` JSON POST (ntfy, IFTTT, Home Assistant, your own server). |
| **Telegram** | send + receive | A bot token from `@BotFather`, and your chat ID. Two-way: messages you send to the bot show up on the device. |
| **ntfy.sh** | send + receive | A server URL (`https://ntfy.sh`) and a topic name. Pub/sub, no account needed. |

Press **A** in the app to add one, or edit `/phone/messaging.txt` on the card — one per line, `type | name | url-or-token | target`:

```
discord  | Alerts | https://discord.com/api/webhooks/123/abc
telegram | Me     | 123456:ABC-DEF             | 987654321
ntfy     | Phone  | https://ntfy.sh            | my-m5-topic
```

**On Discord user tokens:** logging a device in with your personal account token ("self-botting") is against Discord's terms and gets accounts permanently banned, so this firmware does not do it. Webhooks (for a channel) and bots (for DMs/servers) are the supported paths, and they are what the Discord and Messaging apps use.

## Apps

The **Apps** app is a little store for community-made apps written in **Lua**. Press **Tab** to browse the online catalog and install over Wi-Fi, or drop `.lua` files into an `/apps` folder on the card. Apps are sandboxed — they get drawing and device helpers but no file, network or OS access — so they are safe to run.

Making one is a single file; the full API and a few examples (a clock, dice, Snake) live in [`apps/`](apps/). Point the store at your own fork with `apps_repo=` in `settings.txt`.

## Keys

The orange arrows on `;` `,` `.` `/` move around. On the home screen, left/right flip between pages. While typing, hold **Fn** for arrows.

| Key | Action |
|---|---|
| Enter / Del | Open / back |
| Esc (top left) | Home |
| H | Keys for the current app |
| `-` `=` | Volume — down / up (hold Fn while typing). A bar shows the level in Music and Radio. |
| Side button (G0) | Screen on / off |

## Setup

Use a **FAT32** microSD card (exFAT is not supported — cards over 32 GB often ship as exFAT, so reformat if needed). Put your audio in a folder named `Music`. Everything except Music also works without a card.

If music doesn't appear, open **Settings → About**: it shows whether the card mounted and how many songs it found.

Wi-Fi is set up on the device the first time something needs it. Long links are easier to add on a computer, in `phone/settings.txt` on the card:

```
ics1=https://calendar.google.com/calendar/ical/.../basic.ics
ics2=webcal://...
discord_token=...
timezone=Europe/London
```

**Google Calendar:** Settings → your calendar → *Integrate calendar* → *Secret address in iCal format*.

**Discord:**
1. Create an application at <https://discord.com/developers/applications> and open its **Bot** page.
2. Turn on **Message Content Intent**, then reset and copy the token.
3. Under OAuth2, make an invite link with the `bot` scope and the *View Channels*, *Send Messages* and *Read Message History* permissions, and add the bot to your server.

Messages you send appear under the bot's name. Bots cannot open your personal DMs.

> The card holds your Wi-Fi password, calendar links and bot token as plain text. Treat it like a key.

## Good to know

- The ADV has one speaker and a mono codec, so stereo is mixed down, including HE-AAC v2.
- HE-AAC over **https** may play at reduced quality, because encryption uses the memory the decoder needs. Use the station's `http` link if it has one.
- HLS (`.m3u8`) and Ogg streams are not supported.
- The clock is set over Wi-Fi and is lost when the battery switch is off.
- The IR remote transmits only; the Wi-Fi and Bluetooth tools only listen.
- The equaliser (Settings → Equalizer) has bass, mid and treble bands and applies to everything, music and radio alike.

## Battery

Wi-Fi is only on while in use. The screen dims and then turns off, the amplifier powers down after three silent seconds, and the processor slows down when idle. With the screen off and nothing playing the chip sleeps until a key is pressed, and after an hour it switches off completely (any key starts it again). Sleep is disabled while connected to a computer.

## Build

```
pip install https://github.com/pioarduino/platformio-core/archive/refs/tags/v6.1.19.zip
pio run              # compile
pio run -t upload    # compile and flash
```

GitHub Actions builds every push. Pushes to `main` update the *Latest build* release, and a tag such as `v2.0.0` creates a numbered one.

### Layout

| Folder | Contents |
|---|---|
| `src/apps` | One file per app |
| `src/core` | Shell (navigation, dialogs, power), settings, storage, time zones |
| `src/ui` | Drawing, themes, widgets, generated fonts and icons |
| `src/audio` | File parsing, decoder, player |
| `src/net` | Wi-Fi, HTTP, background jobs |
| `src/services` | Calendar, Discord, stations, music queue, IR codes, Bluetooth scan |
| `src/hal` | Cardputer ADV hardware |
| `sim` | The same UI on a PC: `sim/demo.sh` runs the tests and saves screenshots |

To add an app, subclass `App` from `src/core/shell.h` and list it in `src/core/boot.cpp`.

## Credits

- [Broken Signal](https://github.com/MarcoRR/BrokenSignal) by MarcoRR, the original player
- [M5GFX and M5Unified](https://github.com/m5stack) (MIT), [ArduinoJson](https://arduinojson.org) (MIT)
- [esp_audio_codec](https://github.com/espressif/esp-adf-libs) by Espressif, for use on Espressif chips only
- [Inter](https://rsms.me/inter/) (OFL) and [Lucide](https://lucide.dev) icons (ISC)
