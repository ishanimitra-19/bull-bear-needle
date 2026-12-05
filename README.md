# Bull/Bear Needle

A desk gauge that shows how the stock market is doing today, with no screen to read. An ESP32 fetches the S&P 500's percent change for the day and a servo swings a candlestick-shaped needle between BEAR and BULL on a 3D printed dial. The built-in display shows the ticker, price and exact percent change.

![The needle sweeping between BEAR and BULL in demo mode](media/demo.gif)

*Demo mode, shown at 2x speed.*

![The dial plate and candlestick horn on the class stand](cad/assembly_preview.png)

## Design goals

- Make the market's direction readable at a glance from across the room.
- Turn a number you would normally check on a phone into a calm physical object.
- Let the servo horn carry the meaning itself: it is one candle from a stock chart, and it leans toward the bull or the bear.

## Parts

- LilyGO TTGO T-Display (ESP32 with a 240 x 135 screen)
- SG90 micro servo
- 3 male-to-female jumper wires
- USB-C cable that carries data
- 3D printed stand, dial plate and servo horn (see below)

## What is in this repo

| Path | What it is |
|---|---|
| `BullBearNeedle/BullBearNeedle.ino` | The Arduino sketch |
| `BullBearNeedle/secrets.example.h` | Template for your WiFi name, password and API key |
| `cad/print_plate.stl` | Dial plate and horn laid out together for one print job |
| `cad/horn.stl`, `cad/dial_plate.stl` | The two parts on their own |
| `cad/horn.step`, `cad/dial_plate.step` | Editable versions for Onshape or Fusion 360 |
| `cad/build_cad.py` | The script that generates all of the CAD files |

The stand is the class file for Module 4 and is not included here.

## Build it

### 1. Print

- Print the class stand with the class settings.
- Print `cad/print_plate.stl` as it is: both parts are already face down, so no supports are needed. Use 100% infill so the horn is strong.

### 2. Set up Arduino IDE

- Install the **esp32** boards package (tested on 2.0.17) and pick **ESP32 Dev Module**.
- Install three libraries: **ArduinoJson**, **ESP32Servo** and **TFT_eSPI**.
- In `TFT_eSPI/User_Setup_Select.h`, comment out `#include <User_Setup.h>` and uncomment `#include <User_Setups/Setup25_TTGO_T_Display.h>`.
- If uploads fail partway, set **Tools > Upload Speed** to 115200.

### 3. Add your WiFi and API key

- Get a free API key from [Finnhub](https://finnhub.io).
- Copy `secrets.example.h` to `secrets.h` in the same folder and fill in your WiFi name, password and key. `secrets.h` is in `.gitignore`, so it stays off GitHub.
- The ESP32 only joins 2.4 GHz networks without a login page. A phone hotspot works.

### 4. Wire the servo

Unplug the USB cable first. The servo's plug stays as it is; push one jumper wire into each of its holes.

| Servo wire | Board pin |
|---|---|
| Brown | `G` |
| Red | `5V` |
| Orange | `32` |

Check each wire against the labels printed on the board before you plug in. Swapping red and brown shorts the power. To use a different signal pin, change `SERVO_PIN` in the sketch.

### 5. Assemble

1. Slide the servo into the stand's column with the shaft facing the front.
2. Clip the dial plate onto the front of the column, BEAR on the left, so the shaft pokes through the opening.
3. Set the board in the top holder.
4. Upload the sketch. With no WiFi the servo sits at its center position.
5. Press the horn onto the shaft with the long wick pointing straight up, then add the servo's small screw if it is loose.

### 6. Test

Press the board's left button for demo mode. The needle sweeps through sample values so you can check it without waiting for the market.

- Needle swings the wrong way: flip `SERVO_REVERSED`.
- Needle is not straight up at 0%: adjust `SERVO_TRIM_DEG`.

## How it works

1. Once a minute the ESP32 requests a quote for SPY, a fund that tracks the S&P 500, from the Finnhub API.
2. It reads the percent change for the day and clamps it to a range of -3% to +3%.
3. That value maps to a servo angle: -3% is full bear, 0% is straight up and +3% is full bull.
4. The servo eases the needle to the new angle and the display updates.
5. When the market is closed, the needle holds the last reading and the display says so.

## Changing the CAD

Every dimension is a named value at the top of `cad/build_cad.py`. Change a value, then run:

```
pip install cadquery
python3 cad/build_cad.py
```

## Credits

Built for Module 4, Tangible Notification System. The stand is the class design. The code and CAD were developed with help from Claude (Anthropic).
