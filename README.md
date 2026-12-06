# Ambient Stock Market Gauge 

Inspired by ticker tape, this is how to build a desk gauge that shows how the market is doing today. Using an ESP32, and fetching from a S&P 500 API, the gauge shows a percentage change for the day, updated live. The servo swings a candlestick-shaped needle between Bear and Bull on a dial, to show you the current market sentiment. 

## Design goals

- See how the market is doing without checking your phone or computer. 
- Turns the price of the market, which on is own is just an arbitrary number, into the overall market sentiment of the day. 

## Parts

- LilyGO TTGO T-Display ESP32
- SG90 micro servo
- 3 male-to-female jumper wires
- USB-C cable 
- 3D printed stand, dial plate and servo horn


## Files and what they do 

| Path | What it is |
|---|---|
| `BullBearNeedle/BullBearNeedle.ino` | Arduino sketch |
| `BullBearNeedle/secrets.example.h` | Template for parts that are customized, such as your WiFi name, password and API key |
| `cad/print_plate.stl` | Dial plate and horn, compressed into one file so only one print job|
| `cad/horn.stl`, `cad/dial_plate.stl` | The two parts on their own |
| `cad/horn.step`, `cad/dial_plate.step` | Editable versions for Onshape or Fusion 360 |
| `cad/build_cad.py` | The script that generates all of the CAD files |

The stand is the class file https://drive.google.com/drive/recent?dmr=1&ec=wgc-drive-hero-goto 



## Steps to build 

### 1. Print

- Print the class stand with the class STL file 
- Print the CAD files with a 3D printer, using an infill of 67. 

### 2. Set up in Arduino 

- Install three libraries: **ArduinoJson**, **ESP32Servo** and **TFT_eSPI**.
- Change upload speed to 115200
- Change the Wifi and API key to your own, free API key from [Finnhub](https://finnhub.io).
- Copy `secrets.example.h` to `secrets.h` in the same folder and fill in your WiFi name, password and key. `secrets.h` is in `.gitignore`, so it stays off GitHub.
- If you are using a personal hotspot, change the Wifi setting to "Maximize compatibility" 


### 4. Wire the servo

Unplug the USB cable first. The servo's plug stays as it is; push one jumper wire into each of its holes.

| Servo wire | Board pin |
|---|---|
| Brown | `G` |
| Red | `5V` |
| Orange | `32` |

Swapping red and brown shorts the power. To use a different signal pin, change `SERVO_PIN` in the sketch.

### 5. Assemble

1. Slide the servo into the stand's column. 
2. Clip the dial plate onto the front of the column. 
3. Set the board in the top holder.
4. Upload the sketch. With no WiFi the servo sits at its center position.
5. Press the horn onto the shaft with the long wick pointing straight up. 

### 6. Test

Press the board's left button for demo mode. The needle sweeps through sample values so you can check it without waiting for the market.


## How it works

1. Once a minute the ESP32 requests a quote for SPY, a fund that tracks the S&P 500, from the Finnhub API.
2. It reads the percent change for the day and clamps it to a range of -3% to +3%.
3. That value maps to a servo angle: -3% is full bear, 0% is straight up and +3% is full bull.
4. The servo eases the needle to the new angle and the display updates.
5. When the market is closed, the needle holds the last reading and the display says so.


## Credits

Built for Module 4, Tangible Notification System. The stand is the class design. The code and CAD were developed with help Claude Fable 5.2
