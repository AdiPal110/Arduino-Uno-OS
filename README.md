<div align="center">

# 🕹️ UNO OS

### A smartwatch-style operating system for the Arduino Uno R3

*Two screens · Nine games · Live sensor tools · Zero external libraries*

![Board](https://img.shields.io/badge/Board-Arduino%20Uno%20R3-00979D?style=for-the-badge&logo=arduino&logoColor=white)
![Language](https://img.shields.io/badge/Language-C%2B%2B-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)
![Flash](https://img.shields.io/badge/Flash-~99%25%20used-E05D44?style=for-the-badge)
![Libraries](https://img.shields.io/badge/External%20libs-none-2EA44F?style=for-the-badge)
![License](https://img.shields.io/badge/License-MIT-F1C40F?style=for-the-badge)

[**Features**](#-features) · [**Wiring**](#-wiring) · [**Controls**](#-controls) · [**Games**](#-game-library) · [**Setup**](#-getting-started) · [**Simulator**](#-simulator)

</div>

---

## ✨ Features

UNO OS turns an 8-bit board with **32 KB of flash and 2 KB of RAM** into a tiny handheld console and gadget hub.

| | |
|---|---|
| 🖥️ **Dual display** | SSD1306 OLED for graphics, 16×2 LCD for time, temperature, humidity and hints |
| 🔲 **Tile home screen** | 2×2 menu: Settings, Modules, Games, Random |
| 👆 **Touch gestures** | Tap, double-tap (back) and hold (home) |
| 🎮 **Nine games** | 3 on the LCD, 6 on the OLED |
| 📡 **Sensor tools** | Ultrasonic radar, light meter, temperature and humidity |
| 🌈 **Creative tools** | RGB LED mixer and sound mixer |
| 🏆 **Hi-scores** | Saved in EEPROM, so they survive power-off (`UNO_OS_System.ino`) |
| 💤 **Screen savers** | Shapes, Pipes, Automata, Bounce |
| 📊 **System monitor** | CPU, flash, SRAM and EEPROM readout (`UNO_OS_System.ino`) |
| 🔧 **Own drivers** | I²C, LCD, OLED, DHT11 and buzzer code written into the sketch |

---

## 🗺️ Menu Map

```mermaid
flowchart LR
    H((🏠 Home)) --> S[⚙️ Settings]
    H --> M[🧩 Modules]
    H --> G[🎮 Games]
    H --> R[🎲 Random]

    S --> S1[Time]
    S --> S2[Temp Format]
    S --> S3[Click Sound]
    S --> S4[Display Power]
    S --> S5[Screen Saver]
    S --> S6[System]

    M --> M1[RGB Lighting]
    M --> M2[Radar]
    M --> M3[Light Meter]
    M --> M4[Sound Mixer]

    G --> L[LCD Games]
    G --> O[OLED Games]
    G --> HS[Hi-Scores]
```

---

## 🔌 Wiring

<div align="center">

![Arduino Uno OS wiring diagram](https://github.com/AdiPal110/Arduino-Uno-OS/blob/23dc35b21f7f406339c639c4186fbf2d7a35aabb/Arduino%20Uno%20OS%20wiring%20diagram%20conv%201.jpeg?raw=true)

</div>

| Component | Uno pin | Notes |
|---|---|---|
| Joystick switch | `D2` | Internal pull-up |
| Button A | `D3` | Internal pull-up, button to GND |
| Button B | `D4` | Internal pull-up, button to GND |
| HC-SR04 TRIG / ECHO | `D5` / `D6` | Distance sensor |
| DHT11 data | `D7` | Temperature and humidity |
| Touch pad | `D8` | HIGH when touched |
| RGB LED R / G / B | `D9` / `D10` / `D11` | **Common anode** |
| Passive buzzer | `D12` | |
| Joystick X / Y | `A0` / `A1` | |
| Potentiometer | `A2` | |
| LDR | `A3` | Light sensor |
| LCD + OLED SDA / SCL | `A4` / `A5` | I²C: LCD `0x27`, OLED `0x3C` |

> [!TIP]
> Blank LCD? Some I²C backpacks use `0x3F`. Change `LCD_ADDR` in the sketch.

---

## 🎛️ Controls

| Action | Input |
|---|---|
| Move / change value | Joystick |
| Select / open | **A**, joystick press, or **tap** |
| Back | **B** or **double-tap** |
| Jump home from anywhere | **Hold touch pad for 2 s** |
| Leave a game | Double-tap, hold **A + B** for 1 s, or hold joystick press for 1 s |

---

## 🎮 Game Library

### 📟 LCD Games

| Game | Goal | How to play |
|---|---|---|
| 🚀 **Space Run** | Dodge asteroids, grab the burning ones for bonus points | Joystick up/down, or A/B |
| 🦖 **Jumper** | Jump over the obstacles | A or joystick up |
| ⭐ **Catcher** | Catch falling stars before you lose 3 lives | Joystick left/right |

### 🖼️ OLED Games

| Game | Goal | How to play |
|---|---|---|
| 🧱 **Maze Runner** | Collect every star to open the gate, within your step limit | Joystick moves, A adds 10 steps, press joystick for a new maze |
| 👾 **Survivor** | Survive waves and bosses, pick upgrades | Joystick flies, fire is automatic, A confirms |
| 🥊 **Street Uno** | One-on-one fighter: Knight vs Robot | A light, B heavy, joystick down blocks |
| ✈️ **X-Wing Fighter** | Hit the Death Star core | Joystick flies, A shoots (auto-shoot optional) |
| 🏓 **Pong Solo** | First to 10 against the CPU | Joystick up/down |
| 🧟 **Zombie Escape** | Clear the waves across 3 levels | Joystick walks, A shoots, B reloads |

**🎲 Random** on the home screen rolls a dice (**A**) or flips a coin (**B**).

---

## 🚀 Getting Started

### Which sketch should I upload?

| File | What it is |
|---|---|
| `UNO_OS_2.0.ino` | Self-contained, the quickest way to get running |
| `UNO_OS_System.ino` | Adds Hi-Scores and the System monitor. Run the EEPROM writer first |
| `UNO_OS_EEPROM_writer.ino` | One-time tool that stores the font, icons and sprites in EEPROM |
| `project_Os_without_any_games_and_used_100_Per.ino` | Older build without games, uses Adafruit and LCD libraries |

### Get the code

```bash
git clone https://github.com/AdiPal110/Arduino-Uno-OS.git
```

In the Arduino IDE, select **Tools → Board → Arduino Uno** and your port. No libraries to install.

### Option A: Quick start

Upload `UNO_OS_2.0.ino`. That's it.

### Option B: Full version, with Hi-Scores and System monitor

1. Upload `UNO_OS_EEPROM_writer.ino`.
2. Open **Serial Monitor** at **9600 baud** and wait for `DONE`.
3. Upload `UNO_OS_System.ino`.

You only need to do steps 1 and 2 once per board. The data stays in EEPROM through power-off and normal uploads. Running the writer again only rewrites bytes that differ, and keeps your hi-scores.

> [!IMPORTANT]
> If the LCD shows `SETUP`, the graphics data is missing. Run the writer, then upload `UNO_OS_System.ino` again.

> [!NOTE]
> The firmware almost fills the Uno. It was tuned for **Arduino AVR core 1.8.x**. If you see *Sketch too big*, clear a game's bit in `GAMES_ENABLED` and it disappears from the menu.

---

## 🧪 Simulator

<div align="center">

[![Open in Wokwi](https://img.shields.io/badge/▶%20Open%20in-Wokwi-6E40C9?style=for-the-badge)](https://wokwi.com/projects/484146607518853121)

</div>

> [!WARNING]
> **Simulator testing is not complete.**
> - **Wokwi** does not have all the components and modules used in this build.
> - **CircuitsNerd** reports a problem with the code.
>
> `UNO_OS_System.ino` on its own will not start in a simulator with blank EEPROM.
>
> Treat the simulator as a partial preview, not as proof that every feature works.

---

## ⚠️ Good to Know

- There is no real-time clock module, so **set the time again after each power-up**.
- Settings reset on restart. In `UNO_OS_System.ino`, hi-scores are kept.
- The radar looks **straight ahead** (no servo), up to about 1 m. The sweep line is visual style.

---

## 🤝 Contributing

Ideas, bug reports and pull requests are welcome. Since flash is nearly full, please check the sketch size before submitting a change.

## 📄 License

Released under the [MIT License](LICENSE).

---

<div align="center">

**Made with ❤️ and very few spare bytes by [AdiPal110](https://github.com/AdiPal110)**

⭐ *Star the repo if you like it!* ⭐

</div>
