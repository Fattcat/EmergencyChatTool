<div align="center">

# 📡 LoRa Chat

**Off-grid chat, "find my friend" location ping and SOS for hikers.**
No phone signal. No internet. No pairing headaches.

![Build](https://github.com/YOUR_USER/lora-chat/actions/workflows/build.yml/badge.svg)
![License](https://img.shields.io/badge/license-MIT-green)
![Platform](https://img.shields.io/badge/platform-ESP32-blue)
![Radio](https://img.shields.io/badge/radio-LoRa%20868%2F915%20MHz-orange)
![Status](https://img.shields.io/badge/status-early%20release-yellow)

</div>

> ⚠️ **Early release.** The firmware was written carefully but has **not been compiled or tested on real hardware yet**. Expect small build errors on the first try. Bug reports and pull requests are very welcome!

---

## ✨ Why LoRa Chat?

You and five friends hike in the mountains. Someone takes the wrong trail. There is no mobile signal.

**With LoRa Chat**, a friend taps **PING** and sees the lost person on an **offline map** within seconds: distance, direction, altitude. If the lost person is in trouble, one long press on **SOS** sends their position to everybody in the group.

| | |
|---|---|
| 💬 **Chat** | Text messages with WhatsApp-style ticks |
| 📍 **Find a friend** | One tap: position, distance, bearing, altitude, accuracy |
| 🆘 **SOS** | Hold 1.5 s: your position goes to the whole group, every few minutes |
| 🗺️ **Offline map** | Tiles from an SD card, your dot and your friend's dot |
| 🔒 **Encrypted** | AES-128-GCM, keys derived from a group code |
| 🤝 **Zero setup** | Type a name, enter or create a group code. Friends appear automatically |
| 🔁 **Relay nodes** | Put a cheap node on a ridge to extend the range |
| 🔋 **Low power** | Screen dims by itself, no WiFi, no Bluetooth |

---

## 🖼️ How it looks

```
┌─────────────────────────────────┐        ┌─────────────────────────────────┐
│ <  Peter            -97dBm  📍 │        │ <  Peter               GPS 9sat │
├─────────────────────────────────┤        ├─────────────────────────────────┤
│ ┌───────────────────┐           │        │      ░░░░ offline map ░░░░      │
│ │ Where are you?    │           │        │          ● Peter (red)          │
│ └───────────────────┘           │        │        ╱                        │
│              ┌─────────────────┐│        │      ● you (blue)               │
│              │ At the lake     ││        │ 1.24 km  NE 52                  │
│              │            ✓✓   ││        │ alt 612m (dv +35m) ~+-4m 9sat   │
│              └─────────────────┘│        ├─────────────────────────────────┤
├─────────────────────────────────┤        │ [PING] [Friend] [ - ] [ + ]     │
│ Type a message...       [Send]  │        └─────────────────────────────────┘
└─────────────────────────────────┘
```

### Delivery ticks

| Icon | Meaning |
|:---:|---|
| 🕐 | Sent, nobody confirmed yet |
| ✓ | A **relay node** heard it and passed it on |
| ✓✓ grey | The **friend's device** received it (not yet seen) |
| ✓✓ **green** | It was **shown on the friend's screen** |
| 🔴 ! | Gave up after several tries. **Tap the bubble to retry** |

---

## 🚀 Quick start

### 1. Parts

| Part | Notes |
|---|---|
| ESP32 DevKit (WROOM) | Not WROVER: GPIO16/17 are used |
| LoRa module **RFM95W / SX1276** (868 or 915 MHz) | ⚠️ *Ra-02 is 433 MHz only.* SX1262 also works (see `config.h`) |
| ILI9341 2.8" SPI display with touch (XPT2046) and SD slot | The common red "2.8 TFT" board |
| GPS **NEO-6M** | Any NMEA GPS works |
| 868/915 MHz antenna | **Never power the LoRa module without an antenna** |
| Piezo buzzer (passive), optional | Message beep and SOS alarm |
| LiPo or 18650 + charger board | Add a 100 µF capacitor near the LoRa module |

### 2. Wire it up

| Module | Signal | ESP32 pin |
|---|---|:---:|
| **Display** | CS / DC / RST | 5 / 27 / 33 |
| Display + Touch | SCK / MOSI | 18 / 23 |
| Touch | T_DO (MISO) / T_CS | 19 / 26 |
| Display | LED (backlight) | 21 (or 3V3) |
| Display | **SDO: leave unconnected** | n/c |
| **LoRa** | SCK / MISO / MOSI | 14 / 16 / 17 |
| LoRa | NSS / RST / DIO0 / DIO1 | 25 / 32 / 34 / 35 |
| **SD card** *(pins of the display's SD slot)* | SCK / MISO / MOSI | **14 / 16 / 17** (shared with LoRa) |
| SD card | CS | 4 |
| **GPS** | TX → ESP RX | 36 |
| GPS | RX ← ESP TX *(optional)* | 13 |
| Buzzer | + | 22 |

> 💡 The SD card sits on the same bus as the LoRa module (both release the line when not selected). Leave the display's own SDO pin unconnected, otherwise it can disturb the SD card.

### 3. Flash

Install [PlatformIO](https://platformio.org/install), then:

```bash
git clone https://github.com/YOUR_USER/lora-chat.git
cd lora-chat
pio run -e chat -t upload
```

### 4. First start (about 1 minute)

1. **Touch calibration**: tap the four corner markers.
2. Choose **Create a new group** (first person) or **Join with a group code** (everyone else).
3. The first person sees a code like `K7QM-X3PD-84TF`. Tell it to your friends. They type it in.
4. Enter your **name**. Choose whether to **save messages**.
5. Done. Friends who use the same code **show up in the list by themselves**.

That is all the setup a normal user ever needs. Everything else lives in **Settings**.

---

## 🧭 Using it

| I want to… | Do this |
|---|---|
| Chat | Tap a friend, tap the text field, type, **Send** |
| Find a friend | Open the chat, tap the **📍** icon, tap **PING** |
| See where a location message is | Tap the bubble |
| Send SOS | On the friend list **hold SOS for 1.5 s**. Tap **STOP** to cancel |
| Zoom / move the map | **+ / −**, drag with a finger |
| Wake a dark screen | Touch it (the first touch only wakes it) |

**When a friend pings you**, your screen wakes, beeps, and your device automatically answers with its position. Nothing to press. (You can turn this off in Settings.)

**When an SOS arrives**, the map opens on the sender and an alarm sounds for 15 s.

---

## ⚙️ Settings

Tap the **⚙** icon on the friend list.

| Setting | What it does |
|---|---|
| **Your name** | Shown to friends |
| **Group code** | Show the code to tell it to a new friend |
| **Save messages** | Off (default): messages disappear on restart. On: chats are kept in the device's flash memory |
| **Sound** | Beeps on or off (the SOS alarm always sounds) |
| **Brightness** | Low / Medium / High |
| **Share location when pinged** | Auto-answer location pings from your friends |

<details>
<summary><b>🔧 Advanced settings</b> (most people never need these)</summary>

<br>

| Setting | What it does |
|---|---|
| **Region** | `EU 868` (869.525 MHz, 10 % duty cycle) or `US 915` (915 MHz) |
| **Range** | `Fast` (SF7) · `Balanced` (SF9, default) · `Long` (SF11) · `Maximum` (SF12). Longer range = slower messages |
| **TX power** | 10 / 14 / 17 / 20 dBm. 14 dBm (25 mW) is a safe default in the EU |
| **Relay for friends** | Re-broadcast other people's messages to extend the range (on by default) |
| **SOS interval** | How often SOS repeats your position: 1 / 3 / 5 / 10 min |
| **History storage** | Internal flash (default) or SD card (only if a card is present) |
| **Change group code** | Move the device to another group |
| **Announce myself now** | Send a "hello" so friends in range discover you |
| **Calibrate touch** | Run the corner calibration again |
| **Clear history** | Delete saved messages and positions |
| **Factory reset** | Delete everything and get a new device ID |
| **Device ID / Packets** | Read-only diagnostics |

> ⚠️ **Region and Range must be identical on all devices of a group**, otherwise they cannot hear each other.

</details>

### 💾 What is stored, and where?

| Data | Stored? | Where |
|---|---|---|
| Name, group key, settings | Always | Internal flash (NVS) |
| Friends list (name + ID) | Always | Internal flash |
| Security counters (anti-replay) | Always | Internal flash |
| **Messages, who they are from/to, positions** | **Only if you turn on "Save messages"** | Internal flash *or* SD card |

The ESP32 has no separate EEPROM chip, so the internal SPI flash is used (wear-levelled, writes are batched every few seconds). Turning "Save messages" off **deletes** the stored history.

---

## 🗺️ Offline maps

Maps are ordinary `z/x/y` tiles on the SD card. Step by step guide: **[docs/MAPS.md](docs/MAPS.md)**.

```bash
pip install pillow
python tools/tiles_to_sd.py my_tiles/ tiles/      # then copy `tiles/` to the SD card root
```

No SD card or no tiles? Everything else still works. The map just shows your two dots, the distance and a scale bar on a plain background.

---

## 🔁 Relay nodes (range extender)

A relay node is an ESP32 + LoRa module without a display. It re-broadcasts what it hears and **cannot read anything** (it has no keys).

```bash
pio run -e repeater -t upload       # EU 868
pio run -e repeater_us -t upload    # US 915
```

Put one high up (ridge, hut, car roof) with a good antenna. Every normal device also relays by default.

---

## 🧠 How it works

```mermaid
flowchart LR
    A[📱 You] -- LoRa --> R[📡 Relay node]
    R -- LoRa --> B[📱 Friend]
    A -. direct, if in range .-> B
    B -- delivered ✓✓ --> A
    B -- seen on screen ✓✓ green --> A
```

* **Flood routing** with TTL 4 and duplicate suppression: no routing tables to configure.
* **Friend discovery**: devices announce their name with an encrypted `HELLO` that only your group can read.
* **Reliable delivery**: automatic retries, acknowledgements, anti-replay windows.
* **Duty-cycle limiter** keeps you legal in the EU.

Details: **[docs/PROTOCOL.md](docs/PROTOCOL.md)**.

---

## 🎯 Accuracy, honestly

* **GPS NEO-6M** is specified at about **2.5 m (50 % of the time) under open sky**. Realistically **3-6 m**, and **10-30 m** in forests or valleys. "Within 3 m" is a best case, not a promise, so the screen shows **HDOP**, satellites and a rough error estimate.
* **Altitude from GPS** is much worse than position: roughly **±10-25 m**. A barometer would help (not included yet).
* **Cold start** can take 30 s to a few minutes. Without a fix, the last known position is sent and marked `OLD`.
* **LoRa range** depends heavily on terrain and antennas. Several kilometres with line of sight is realistic, much less in dense forest or between hills. No numbers promised.

---

## 🔐 Security model

* The **group code** is turned into keys with PBKDF2-HMAC-SHA256 (10 000 rounds). Messages use **AES-128-GCM** with authentication.
* A generated code has **60 bits** of randomness. A short custom code is weaker: use a long one.
* ✅ Relay nodes and strangers **cannot read or forge** anything.
* ⚠️ **Everyone who knows the code can read all group traffic and impersonate any member.** This is a *friends-group* design, not a hostile-members design.
* ⚠️ A lost or stolen device exposes the group code. Change the code if a device is lost.
* ⚠️ Anyone who is in your group can ask for your position. Message headers (device IDs, timing) are visible to everybody who listens.
* Per-pair keys and PIN lock are on the roadmap.

---

## 🛟 Safety & legal

* **This is not a certified emergency device.** It does not replace a **PLB / satellite messenger**, a mobile phone with emergency calling (112) or proper mountain preparation.
* Radio rules differ by country. The defaults (EU 869.525 MHz, 14 dBm, 10 % duty cycle) were written from memory: **check your local regulations** before changing power or region.
* GPS positions of people are personal data. Only share a group code with people you trust.

---

## 🩺 Troubleshooting

| Problem | Try this |
|---|---|
| "LoRa module not found" | Check LoRa wiring (pins 14/16/17/25/32/34/35) and 3.3 V supply |
| Colours look wrong | Uncomment `-DTFT_RGB_ORDER=TFT_BGR` in `platformio.ini` |
| Touch is off | Hold the screen during the boot splash to recalibrate |
| Friends do not appear | Same **group code**, same **Region** and **Range**? Try *Announce myself now* |
| `GPS searching` forever | Go outside. Serial monitor: send `g` to see if NMEA arrives |
| Map says "SD card not found" | FAT32 card, wiring on 14/16/17 + CS 4, display SDO unconnected |
| Map says "no tiles" | Folder must be `/tiles/{z}/{x}/{y}.jpg`. See [docs/MAPS.md](docs/MAPS.md) |
| Two devices show the same ID | Factory reset one of them (new ID) |
| Messages stay at 🕐 | Out of range of friend and of any relay node. Wait for the retry or move |

Serial monitor (115200 baud): `s` = stats, `g` = GPS check, `w` = reset anti-replay windows.

---

## 🗂️ Project layout

```
lora-chat/
├── src/
│   ├── main.cpp        device firmware entry point
│   ├── repeater.cpp    headless relay node
│   ├── config.h        pins and constants (end users never edit this)
│   ├── protocol.h      frame format, AES-GCM, key derivation
│   ├── mesh.h          LoRa driver, relay, duty cycle
│   ├── settings.h      on-device settings, group code
│   ├── storage.h       internal flash / SD card
│   ├── chat.h          friends, messages, ticks, ping, SOS, history
│   ├── gps.h           NEO-6M
│   ├── map.h           offline map tiles
│   └── ui*.h           screens, keyboard, menus, wizard
├── tools/tiles_to_sd.py
└── docs/               PROTOCOL.md, MAPS.md
```

---

## 🛣️ Roadmap

- [ ] First hardware test and bug fixing (help wanted!)
- [ ] Group chat channel (one message to everybody)
- [ ] Per-pair keys via QR pairing
- [ ] Barometer (BMP280) for better relative altitude
- [ ] Compass arrow to the friend (QMC5883L)
- [ ] Diacritics / UTF-8 and more languages
- [ ] PIN lock
- [ ] Battery gauge and low-battery warning to friends
- [ ] CAD / listen-before-talk
- [ ] Case designs (3D print)

## 🤝 Contributing

Issues and pull requests are welcome. If you build one, please report what worked and what did not. A photo of your build would make everybody happy.

## 📄 License

[MIT](LICENSE)
