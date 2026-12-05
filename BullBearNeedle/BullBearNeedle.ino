/*
  Bull/Bear Needle
  A tangible stock market gauge for the TTGO T-Display (ESP32) and an SG90 servo.

  What it does
    1. Connects to WiFi and asks the Finnhub API for a quote about once a minute.
    2. Reads the percent change for the day and maps it to a servo angle:
         -3% -> full bear, 0% -> straight up, +3% -> full bull.
    3. Eases the needle to that angle and shows the ticker, price and
       percent change on the built-in display.
    4. Holds the last close when the market is closed.
    5. Left button (GPIO 0) toggles a demo mode that replays sample values,
       for filming outside market hours.

  Arduino IDE setup
    Board:     ESP32 Dev Module (ESP32 boards package by Espressif)
    Libraries: TFT_eSPI (Bodmer), ESP32Servo, ArduinoJson (version 7)
    TFT_eSPI:  in libraries/TFT_eSPI/User_Setup_Select.h, comment out
               #include <User_Setup.h> and uncomment
               #include <User_Setups/Setup25_TTGO_T_Display.h>
    Secrets:   copy secrets.example.h to secrets.h and fill it in.

  Wiring (SG90)
    Brown  -> GND
    Red    -> 5V
    Orange -> SERVO_PIN (set below)
*/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <TFT_eSPI.h>
#include <ESP32Servo.h>
#include <time.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy secrets.example.h to secrets.h, then fill in your WiFi name and Finnhub key."
#endif

// ---------------------------------------------------------------------------
// Settings you may want to change
// ---------------------------------------------------------------------------
const char* SYMBOL = "SPY";            // fund that tracks the S&P 500
const float RANGE_PCT = 3.0f;          // needle hits the end of the dial at +/- this percent

const int SERVO_PIN = 32;              // change to the pin your servo signal wire uses
const bool SERVO_REVERSED = true;      // flip this if the needle swings the wrong way
const int SERVO_TRIM_DEG = 0;          // small correction if "straight up" is a little off

const int BUTTON_PIN = 0;              // left button on the T-Display
const unsigned long FETCH_INTERVAL_MS = 60000;   // one request a minute
const unsigned long DEMO_STEP_MS = 2500;         // time on each demo value
const unsigned long NEEDLE_STEP_MS = 20;         // needle moves 1 degree every 20 ms
const long STALE_QUOTE_SECONDS = 20 * 60;        // older than this means the market is closed

// Sample day for demo mode: drifts up to a strong bull, then falls to a strong bear.
const float DEMO_VALUES[] = {0.0f, 0.6f, 1.4f, 2.5f, 3.4f, 1.8f, 0.5f,
                             -0.4f, -1.3f, -2.6f, -3.5f, -1.5f};
const int DEMO_COUNT = sizeof(DEMO_VALUES) / sizeof(DEMO_VALUES[0]);

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
TFT_eSPI tft = TFT_eSPI();
Servo needle;

enum Status { STATUS_STARTING, STATUS_LIVE, STATUS_CLOSED, STATUS_DEMO, STATUS_NO_WIFI, STATUS_ERROR };

float currentAngle = 90.0f;   // where the needle is right now
float targetAngle = 90.0f;    // where it is heading
float lastPercent = 0.0f;     // last real reading, restored when demo mode ends
float lastPrice = 0.0f;
bool haveQuote = false;
Status lastStatus = STATUS_STARTING;

bool demoMode = false;
int demoIndex = 0;
unsigned long lastFetchMs = 0;
unsigned long lastDemoMs = 0;
unsigned long lastNeedleMs = 0;
unsigned long lastButtonMs = 0;
bool lastButtonDown = false;
bool fetchDue = true;

// ---------------------------------------------------------------------------
// Needle
// ---------------------------------------------------------------------------

// The heart of the project: turn a percent change into a needle angle.
// -RANGE_PCT maps to 0 degrees, 0% to 90 degrees, +RANGE_PCT to 180 degrees.
// Anything beyond the range is clamped so a wild day cannot over-drive the servo.
float angleForPercent(float percent) {
  if (percent > RANGE_PCT) percent = RANGE_PCT;
  if (percent < -RANGE_PCT) percent = -RANGE_PCT;
  return 90.0f + (percent / RANGE_PCT) * 90.0f;
}

void writeNeedle(float angle) {
  int out = (int)(angle + 0.5f);
  if (SERVO_REVERSED) out = 180 - out;
  out += SERVO_TRIM_DEG;
  if (out < 0) out = 0;
  if (out > 180) out = 180;
  needle.write(out);
}

// Called every pass of loop(). Moves one small step toward the target so the
// needle glides instead of snapping.
void updateNeedle() {
  unsigned long now = millis();
  if (now - lastNeedleMs < NEEDLE_STEP_MS) return;
  lastNeedleMs = now;

  float diff = targetAngle - currentAngle;
  if (diff > -0.5f && diff < 0.5f) return;
  currentAngle += (diff > 0) ? 1.0f : -1.0f;
  writeNeedle(currentAngle);
}

// ---------------------------------------------------------------------------
// Display (240 x 135, landscape)
// ---------------------------------------------------------------------------
void drawMessage(const char* line1, const char* line2) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(line1, 120, 50, 4);
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.drawString(line2, 120, 90, 2);
}

void drawStatusBadge(Status status) {
  const char* label = "";
  uint16_t color = TFT_WHITE;
  switch (status) {
    case STATUS_LIVE:    label = "LIVE";    color = TFT_GREEN;     break;
    case STATUS_CLOSED:  label = "CLOSED";  color = TFT_LIGHTGREY; break;
    case STATUS_DEMO:    label = "DEMO";    color = TFT_YELLOW;    break;
    case STATUS_NO_WIFI: label = "NO WIFI"; color = TFT_RED;       break;
    case STATUS_ERROR:   label = "NO DATA"; color = TFT_ORANGE;    break;
    default:             label = "";                               break;
  }
  tft.setTextDatum(TR_DATUM);
  tft.setTextSize(1);
  tft.setTextColor(color, TFT_BLACK);
  tft.drawString(label, 234, 8, 2);
}

// A small bear-to-bull bar along the bottom that mirrors the needle.
void drawMiniGauge(float percent) {
  const int left = 12, right = 228, y = 120, mid = 120;
  tft.fillRect(left, y, mid - left, 5, TFT_RED);
  tft.fillRect(mid, y, right - mid, 5, TFT_GREEN);
  float clamped = percent;
  if (clamped > RANGE_PCT) clamped = RANGE_PCT;
  if (clamped < -RANGE_PCT) clamped = -RANGE_PCT;
  int x = mid + (int)((clamped / RANGE_PCT) * (right - mid));
  tft.fillTriangle(x - 6, y - 9, x + 6, y - 9, x, y - 1, TFT_WHITE);
}

void drawQuote(float percent, float price, Status status) {
  char buf[24];
  tft.fillScreen(TFT_BLACK);

  // Ticker, top left
  tft.setTextDatum(TL_DATUM);
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(SYMBOL, 8, 6, 4);

  drawStatusBadge(status);

  // Percent change, big, green for up and red for down
  uint16_t color = (percent >= 0) ? TFT_GREEN : TFT_RED;
  snprintf(buf, sizeof(buf), "%+.2f%%", percent);
  tft.setTextDatum(MC_DATUM);
  tft.setTextSize(2);
  tft.setTextColor(color, TFT_BLACK);
  tft.drawString(buf, 120, 62, 4);
  tft.setTextSize(1);

  // Price, or a note that the numbers are samples
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  if (status == STATUS_DEMO) {
    tft.drawString("sample data", 8, 92, 2);
  } else {
    snprintf(buf, sizeof(buf), "$%.2f", price);
    tft.drawString(buf, 8, 92, 2);
  }

  drawMiniGauge(percent);
}

// Point the needle at a reading and show it.
void showReading(float percent, float price, Status status) {
  targetAngle = angleForPercent(percent);
  drawQuote(percent, price, status);
  lastStatus = status;
}

// ---------------------------------------------------------------------------
// WiFi and the quote request
// ---------------------------------------------------------------------------
bool connectWiFi(unsigned long timeoutMs) {
  if (WiFi.status() == WL_CONNECTED) return true;

  drawMessage("Connecting", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  if (strlen(WIFI_PASSWORD) == 0) {
    WiFi.begin(WIFI_SSID);               // open network, no password
  } else {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi connection failed");
    return false;
  }
  Serial.print("WiFi connected, IP ");
  Serial.println(WiFi.localIP());

  // Ask an internet time server for the time, used to tell if a quote is stale.
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");
  return true;
}

// Fetch one quote. Returns true and fills the outputs on success.
// Finnhub answers with JSON like:
//   {"c":600.12,"d":7.35,"dp":1.24,"h":601.0,"l":594.2,"o":595.0,"pc":592.77,"t":1764536400}
// c = current price, dp = percent change for the day, t = time of the last trade.
bool fetchQuote(float &percent, float &price, long &quoteTime, int &httpCode) {
  char url[160];
  snprintf(url, sizeof(url), "https://finnhub.io/api/v1/quote?symbol=%s&token=%s",
           SYMBOL, FINNHUB_API_KEY);

  WiFiClientSecure client;
  client.setInsecure();   // skip certificate checks: fine for public price data
  HTTPClient http;
  http.setTimeout(8000);

  if (!http.begin(client, url)) {
    httpCode = -1;
    return false;
  }
  httpCode = http.GET();
  if (httpCode != HTTP_CODE_OK) {
    Serial.print("HTTP error ");
    Serial.println(httpCode);
    http.end();
    return false;
  }

  String payload = http.getString();
  http.end();
  Serial.println(payload);

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    Serial.print("JSON error: ");
    Serial.println(err.c_str());
    return false;
  }

  // An unknown symbol comes back with a price of 0 and a null percent change.
  price = doc["c"] | 0.0f;
  if (price <= 0.0f || doc["dp"].isNull()) {
    Serial.println("Quote was empty: check the symbol");
    return false;
  }
  percent = doc["dp"] | 0.0f;
  quoteTime = doc["t"] | 0L;
  return true;
}

// A quote is stale when its last trade is well in the past, which is how
// we know the market is closed. If the clock has not synced yet, assume live.
bool quoteIsStale(long quoteTime) {
  time_t now = time(nullptr);
  if (now < 1600000000L || quoteTime <= 0) return false;
  return (long)now - quoteTime > STALE_QUOTE_SECONDS;
}

void fetchAndShow() {
  lastFetchMs = millis();
  fetchDue = false;

  if (!connectWiFi(15000)) {
    if (haveQuote) {
      showReading(lastPercent, lastPrice, STATUS_NO_WIFI);   // keep the last reading
    } else {
      drawMessage("No WiFi", "Will retry. Press left button for demo.");
      lastStatus = STATUS_NO_WIFI;
    }
    return;
  }

  float percent = 0, price = 0;
  long quoteTime = 0;
  int httpCode = 0;
  if (fetchQuote(percent, price, quoteTime, httpCode)) {
    lastPercent = percent;
    lastPrice = price;
    haveQuote = true;
    showReading(percent, price, quoteIsStale(quoteTime) ? STATUS_CLOSED : STATUS_LIVE);
  } else if (haveQuote) {
    showReading(lastPercent, lastPrice, STATUS_ERROR);       // needle stays where it was
  } else {
    char detail[40];
    snprintf(detail, sizeof(detail), "HTTP %d. Check your API key.", httpCode);
    drawMessage("No data", detail);
    lastStatus = STATUS_ERROR;
  }
}

// ---------------------------------------------------------------------------
// Demo mode
// ---------------------------------------------------------------------------
void stepDemo() {
  unsigned long now = millis();
  if (now - lastDemoMs < DEMO_STEP_MS) return;
  lastDemoMs = now;
  showReading(DEMO_VALUES[demoIndex], 0.0f, STATUS_DEMO);
  demoIndex = (demoIndex + 1) % DEMO_COUNT;
}

void handleButton() {
  bool down = (digitalRead(BUTTON_PIN) == LOW);
  unsigned long now = millis();
  if (down && !lastButtonDown && now - lastButtonMs > 250) {
    lastButtonMs = now;
    demoMode = !demoMode;
    if (demoMode) {
      demoIndex = 0;
      lastDemoMs = now - DEMO_STEP_MS;   // show the first value right away
    } else {
      fetchDue = true;                   // go straight back to live data
    }
  }
  lastButtonDown = down;
}

// ---------------------------------------------------------------------------
// Setup and loop
// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  tft.init();
  tft.setRotation(1);   // landscape
  drawMessage("Bull/Bear Needle", "starting up");

  // Start with the needle straight up (0%). This is also the moment to press
  // the horn onto the servo so that it points straight up.
  needle.setPeriodHertz(50);
  needle.attach(SERVO_PIN, 500, 2400);
  writeNeedle(currentAngle);
  delay(1500);

  connectWiFi(20000);
}

void loop() {
  handleButton();
  updateNeedle();

  if (demoMode) {
    stepDemo();
  } else if (fetchDue || millis() - lastFetchMs >= FETCH_INTERVAL_MS) {
    fetchAndShow();
  }
}
