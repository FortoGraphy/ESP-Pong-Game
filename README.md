# ESP Pong

A classic Pong game for **ESP8266 (NodeMCU)** with a 1.3" OLED display and a rotary encoder. Play against an AI bot with three difficulty levels (Easy, Medium, Hard).

## Hardware

| Component | Notes |
|-----------|--------|
| **ESP8266** | NodeMCU v1/v2 (or compatible) |
| **OLED display** | 1.3" 128×64, **SH1106** driver, I2C |
| **Rotary encoder** | HW-040 (or similar) with CLK, DT, SW, VCC, GND |

## Wiring

| Display | NodeMCU pin |
|---------|-------------|
| VCC | 3.3V |
| GND | GND |
| SCL | D1 |
| SDA | D2 |

| Encoder | NodeMCU pin |
|---------|-------------|
| CLK | D5 |
| DT | D6 |
| SW (button) | D4 |
| + (VCC) | 3.3V |
| GND | GND |

## Build & Upload

1. Install [PlatformIO](https://platformio.org/) (VS Code extension or CLI).
2. Clone this repo and open the project folder in PlatformIO.
3. Build: **PlatformIO: Build** (or `pio run`).
4. Upload: **PlatformIO: Upload** (or `pio run --target upload`).

**Tip:** Disconnect all wires from the ESP before uploading to avoid boot/flash issues.

## How to Play

- **Menu:** Turn the encoder to select difficulty (Easy / Medium / Hard). Press the encoder button to start.
- **Game:** Rotate the encoder to move your paddle (left side). First to 11 points wins.
- **Short press:** Start game, or play again after game over.
- **Long press (~0.8 s):** Return to main menu (from game or game over).

## Dependencies

- [U8g2](https://github.com/olikraus/U8g2) (via PlatformIO: `olikraus/U8g2`)

## Display Driver

The code is set up for **SH1106** (common for 1.3" OLEDs). If your display uses **SSD1306**, change the display constructor in `src/main.cpp` from `U8G2_SH1106_128X64_NONAME_F_HW_I2C` to `U8G2_SSD1306_128X64_NONAME_F_HW_I2C`.

## License

MIT
