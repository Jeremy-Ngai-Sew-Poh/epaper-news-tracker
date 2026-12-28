#include <Seeed_GFX.h>
#include "board/boards/XIAO_ePaper_Boards.h"
#include "panel/configs/Seeed_Panel_Configs.h"
#include "driver/epaper/Driver_T133A01.h"
#include "panel/Panel_EPaper.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <WiFiManager.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include <time.h>
#include "secrets.h"

#include "bitmap.h"
#include "Poppins_Bold26pt7b.h"
#include "Poppins_Medium14pt7b.h"
#include "Poppins_Medium15pt7b.h"
#include "Poppins_Medium16pt7b.h"
#include "Poppins_Medium29pt7b.h"
#include "Poppins_Medium30pt7b.h"
#include "Poppins_Medium31pt7b.h"
#include "Poppins_Medium34pt7b.h"
#include "Poppins_Regular10pt7b.h"
#include "Poppins_Regular12pt7b.h"
#include "Poppins_Regular13pt7b.h"
#include "Poppins_Regular14pt7b.h"
#include "Poppins_Regular15pt7b.h"
#include "Poppins_Regular16pt7b.h"
#include "Poppins_SemiBold22pt7b.h"

#define VOLT_PIN A0
#define ADC_ENABLE_PIN A5
#define LED_PIN LED_BUILTIN

Seeed_GFX display;
Preferences prefs;

bool test = true;

const long GMT_OFFSET_SEC = 8 * 3600;
const int DAYLIGHT_OFFSET_SEC = 0;
const char *NTP_SERVER_1 = "pool.ntp.org";
const char *NTP_SERVER_2 = "time.google.com";
const char *NTP_SERVER_3 = "time.cloudflare.com";

const uint32_t ARMED_WINDOW_MS = 4000;
const uint32_t PORTAL_TIMEOUT_MS = 180000;
const uint64_t RETRY_SLEEP_SEC = 5 * 60;
const int MAX_FAIL_RETRIES = 3;

const float BAT_RECOVER_V = 3.65f;    // >= 3.65V clears lock after charging
const float BAT_LOW_WARN_V = 3.73f;   // <= 3.73V (~20%): red pill warning, normal updates
const float BAT_CRITICAL_V = 3.40f;   // 3.30V-3.40V: draw recharge screen once, lock & halt
const float BAT_HARD_STOP_V = 3.30f;  // < 3.30V: zero Wi-Fi/SPI, halt immediately

enum BatteryState {
  BAT_OK,
  BAT_LOW_WARN,
  BAT_CRITICAL_DRAW,
  BAT_HARD_SLEEP
};

RTC_DATA_ATTR int failCount = 0;
RTC_DATA_ATTR uint32_t prevAwakeMs = 0;
RTC_DATA_ATTR int64_t expectedWakeEpoch = 0;

float lastBatteryVoltage = 0.0f;
float lastRawAdc = 0.0f;
BatteryState batState = BAT_OK;
uint32_t lifeBoots = 0;
uint32_t cycleBoots = 0;
float dieTempC = NAN;
int32_t wakeDriftSec = 0;
bool hasWakeDrift = false;
String lastSavedDate = "";
String lastSavedTime = "";

BatteryState checkBattery(); 
bool checkDoubleReset(esp_reset_reason_t reason);
bool runWiFiSetupPortal(WiFiManager &wm, uint32_t timeoutMs = PORTAL_TIMEOUT_MS);
bool syncTimeNTP(uint32_t timeoutMs = 10000);
bool connectWiFi(uint32_t timeoutMs = 15000);
String fetchJson(const char *url);
uint64_t secondsUntilNextUpdate();
void goToDeepSleep(uint64_t seconds);
void goToIndefiniteDeepSleep();
int batVoltageToPct(float v);

void drawHeader();
void drawFooter();
void drawDivider();
void drawWorldNews();
void drawMarketWatch();
void drawAirQuality();
void drawLowBatteryScreen();
void drawTextInBox(Seeed_GFX &display, int16_t x, int16_t y, int16_t w, int16_t h, const String &text, const GFXfont *font);
void drawLineGraph(int16_t x, int16_t y, int16_t width, int16_t height, float history1, float history2, float history3, float history4, float history5);

String headerTitle = "Global Pulse";
String dateDay = "Wednesday, 24 Jan 2027";
String weatherCondition = "04n";
int temperature = 26;

String title1 = "OECD reveals AI adoption in workplaces remains shallow";
String desc1 = "A new OECD report indicates that artificial intelligence adoption across modern workplaces remains shallow due to widespread trust-related issues. Data privacy risks, algorithmic bias concerns, and fear of manipulation are the primary barriers limiting deeper integration within advanced global economies today.";
String title2 = "Trump congratulates new Israeli leader as Netanyahu vows fight";
String desc2 = "Following the ousting of Benjamin Netanyahu, US President Donald Trump has officially congratulated Israel's newly appointed Prime Minister Gadi Eisenkot. The former military chief takes office with promises to restore international standing, while Netanyahu rallies political support to continue his fight.";

String source1 = "THE STAR";
String source2 = "THE STAR";

String stock1 = "USD / MYR";
String stock2 = "SGD / MYR";
String stock3 = "FBM KLCI";
String stock4 = "S&P 500";
String stock5 = "Gold (USD)";

String price1 = "4.167";
String price2 = "3.213";
String price3 = "1,531";
String price4 = "7,046";
String price5 = "3,694";

String slope1 = "up";
String slope2 = "down";
String slope3 = "up";
String slope4 = "down";
String slope5 = "up";

String change1 = "+0.42%";
String change2 = "-0.78%";
String change3 = "+0.28%";
String change4 = "-0.56%";
String change5 = "+0.12%";

float history1 = 4.185;
float history2 = 4.176;
float history3 = 4.17;
float history4 = 4.171;
float history5 = 4.144;

int aqi = 52;

String creditText = "Designed & Engineered by Jeremy Ngai Sew Poh (Axcel Student Innovation Project)";
String updateTime = "Updated 10:49AM";
String battery = "67%";

bool showLowBatteryPill = false;
bool showLowBatteryBanner = false;

String formatNumberWithCommas(double value, int decimals) {
  char buf[32];
  dtostrf(value, 0, decimals, buf);

  String s(buf);
  s.trim();

  int dot = s.indexOf('.');
  String whole = (dot >= 0) ? s.substring(0, dot) : s;
  String frac = (dot >= 0) ? s.substring(dot) : "";

  bool neg = false;
  if (whole.startsWith("-")) {
    neg = true;
    whole.remove(0, 1);
  }

  if (whole.length() > 3) {
    String grouped = "";
    int n = whole.length();
    for (int i = 0; i < n; i++) {
      grouped += whole[i];
      int rem = n - 1 - i;
      if (rem > 0 && (rem % 3) == 0) {
        grouped += ',';
      }
    }
    whole = grouped;
  }

  return (neg ? "-" : "") + whole + frac;
}

auto formatPrice = [](JsonVariantConst val, int decimals, const String &fallback) -> String {
  if (val.isNull() || !(val.is<double>() || val.is<long>() || val.is<int>())) {
    Serial.println("JSON fallback triggered");
    return fallback;
  }
  return formatNumberWithCommas(val.as<double>(), decimals);
};

String formatPercent(double value, int decimals = 2) {
  if (isnan(value) || isinf(value)) {
    return "--";
  }

  double factor = pow(10.0, decimals);
  double rounded = round(value * factor) / factor;

  if (rounded == 0.0) {
    return String(0.0, decimals) + "%";
  }

  return ((rounded > 0.0) ? "+" : "") + String(rounded, decimals) + "%";
}

auto formatPct = [](JsonVariantConst val, int decimals, const String &fallback) -> String {
  if (val.isNull() || !(val.is<double>() || val.is<long>() || val.is<int>())) {
    Serial.println("JSON fallback triggered");
    return fallback;
  }
  return formatPercent(val.as<double>(), decimals);
};

void setup() {
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);

  Serial.begin(115200);
  esp_reset_reason_t reason = esp_reset_reason();

  dieTempC = temperatureRead();

  if (test) {
    unsigned long startWait = millis();
    while (!Serial && (millis() - startWait < 2500)) {
      delay(10);
    }
  }

  batState = checkBattery();
  Serial.printf("Reason: %d | failCount: %d | batState: %d\n", (int)reason, failCount, (int)batState);

  if (batState == BAT_HARD_SLEEP) {
    goToIndefiniteDeepSleep();
  }

  if (batState == BAT_CRITICAL_DRAW) {
    drawLowBatteryScreen();
    goToIndefiniteDeepSleep();
  }

  bool forceSetup = checkDoubleReset(reason);
  Serial.printf("forceSetup: %d\n", forceSetup);

  WiFiManager wm;
  wm.setDebugOutput(test);
  WiFi.mode(WIFI_STA);
  bool hasSaved = wm.getWiFiIsSaved();
  bool wifiOk = false;

  if (forceSetup || !hasSaved) {
    Serial.println(forceSetup ? "Entering Setup Mode (double-reset)" : "Entering Setup Mode (no saved Wi-Fi)");
    wifiOk = runWiFiSetupPortal(wm);
    if (!wifiOk) {
      WiFi.disconnect(true, false);
      WiFi.mode(WIFI_OFF);
      if (!hasSaved) {
        Serial.println("No Wi-Fi saved and Setup Mode timed out. Sleeping until manual Reset.");
        Serial.flush();
        if (test) delay(500);
        esp_deep_sleep_start();
      }
      goToDeepSleep(secondsUntilNextUpdate());
    }
  } else {
    wifiOk = connectWiFi();
  }

  bool dataOk = false;
  bool ntpOk = false;

  if (wifiOk) {
    ntpOk = syncTimeNTP(); 
    if (ntpOk && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER && expectedWakeEpoch > 0) {
      int64_t actualWakeEpoch = (int64_t)time(nullptr) - (int64_t)(millis() / 1000);
      wakeDriftSec = (int32_t)(actualWakeEpoch - expectedWakeEpoch);
      hasWakeDrift = true;
      Serial.printf("Wake drift: %+ld s\n", (long)wakeDriftSec);
    }
    String json = fetchJson(WORKER_URL);

    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);

    if (json.length() > 0) {
      JsonDocument doc;
      DeserializationError err = deserializeJson(doc, json);
      if (!err && doc["news"].is<JsonArray>() && doc["markets"].is<JsonObject>()) {
        Serial.println("Formatting variables.");

        temperature = doc["weather"]["temp"] | temperature;
        weatherCondition = doc["weather"]["icon"] | weatherCondition;

        aqi = doc["air_quality"]["aqi"] | aqi;

        title1 = doc["news"][0]["title"] | title1;
        desc1 = doc["news"][0]["summary"] | desc1;

        title2 = doc["news"][1]["title"] | title2;
        desc2 = doc["news"][1]["summary"] | desc2;

        source1 = doc["news"][0]["source"] | source1;
        source2 = doc["news"][1]["source"] | source2;

        price1 = formatPrice(doc["markets"]["usd_myr"]["price"], 3, price1);
        price2 = formatPrice(doc["markets"]["sgd_myr"]["price"], 3, price2);
        price3 = formatPrice(doc["markets"]["fbm_klci"]["price"], 0, price3);
        price4 = formatPrice(doc["markets"]["sp_500"]["price"], 0, price4);
        price5 = formatPrice(doc["markets"]["gold"]["price"], 0, price5);

        slope1 = doc["markets"]["usd_myr"]["direction"] | slope1;
        slope2 = doc["markets"]["sgd_myr"]["direction"] | slope2;
        slope3 = doc["markets"]["fbm_klci"]["direction"] | slope3;
        slope4 = doc["markets"]["sp_500"]["direction"] | slope4;
        slope5 = doc["markets"]["gold"]["direction"] | slope5;

        change1 = formatPct(doc["markets"]["usd_myr"]["change_pct"], 2, change1);
        change2 = formatPct(doc["markets"]["sgd_myr"]["change_pct"], 2, change2);
        change3 = formatPct(doc["markets"]["fbm_klci"]["change_pct"], 2, change3);
        change4 = formatPct(doc["markets"]["sp_500"]["change_pct"], 2, change4);
        change5 = formatPct(doc["markets"]["gold"]["change_pct"], 2, change5);

        history1 = doc["markets"]["usd_myr"]["history"][0]["rate"] | history1;
        history2 = doc["markets"]["usd_myr"]["history"][1]["rate"] | history2;
        history3 = doc["markets"]["usd_myr"]["history"][2]["rate"] | history3;
        history4 = doc["markets"]["usd_myr"]["history"][3]["rate"] | history4;
        history5 = doc["markets"]["usd_myr"]["history"][4]["rate"] | history5;

        dataOk = true;
        Serial.println("Formatted variables.");
      } else {
        Serial.printf("JSON parse/validation failed: %s\n", err ? err.c_str() : "missing news/markets");
      }
    }
  } else {
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
  }

  if (dataOk) {
    failCount = 0;

    if (!display.begin<Board_XIAO_ePaper_EE02, Config_Seeed_ePaper_13inch3_Colorful_T133A01>()) {
      Serial.println(display.lastResult().message);
      goToDeepSleep(RETRY_SLEEP_SEC);
    }

    display.setRotation(1);
    display.fillScreen(TFT_WHITE);
    display.setTextColor(TFT_BLACK);
    display.setFreeFont(&Poppins_Bold26pt7b);

    //display.pushImage4BPP(0, 0, 1600, 1200, grid, true);

    drawHeader();
    drawFooter();
    drawDivider();
    drawWorldNews();
    drawMarketWatch();
    drawAirQuality();

    display.refresh();
    Serial.println("Displayed.");

    lifeBoots++;
    cycleBoots++;
    prefs.begin("pulse", false);
    if (ntpOk) {
      prefs.putString("lastDate", dateDay);
      prefs.putString("lastTime", updateTime);
    }
    prefs.putUInt("lifeBoots", lifeBoots);
    prefs.putUInt("cycleBoots", cycleBoots);
    prefs.end();

    goToDeepSleep(secondsUntilNextUpdate());
  } else {
    failCount++;
    Serial.println("Fetch failed; keeping previous display image.");
    if (failCount <= MAX_FAIL_RETRIES) {
      Serial.printf("Scheduling retry %d/%d...\n", failCount, MAX_FAIL_RETRIES);
      goToDeepSleep(RETRY_SLEEP_SEC);
    } else {
      Serial.println("Max retries reached; waiting for next scheduled update.");
      failCount = 0;
      goToDeepSleep(secondsUntilNextUpdate());
    }
  }
}

void drawLowBatteryScreen() {
  if (!display.begin<Board_XIAO_ePaper_EE02, Config_Seeed_ePaper_13inch3_Colorful_T133A01>()) {
    Serial.println(display.lastResult().message);
    return;
  }

  display.setRotation(1);
  display.fillScreen(TFT_WHITE);
  display.setTextColor(TFT_BLACK);

  display.pushImage4BPP(60, 30, 234, 94, axcel_logo, true);
  display.setFreeFont(&Poppins_Bold26pt7b);
  display.setCursor(355, 95);
  display.print(headerTitle);
  display.pushImage4BPP(0, 135, 1600, 14, accent, true);

  display.drawSmoothRoundRect(682, 390, 22, 14, 220, 110, TFT_RED);
  display.fillRect(902, 422, 18, 46, TFT_RED);
  display.fillRect(706, 414, 24, 62, TFT_RED);

  display.setTextDatum(MC_DATUM);

  display.setFreeFont(&Poppins_Bold26pt7b);
  display.setTextColor(TFT_RED);
  display.drawString("BATTERY EMPTY", 800, 585);

  display.setFreeFont(&Poppins_SemiBold22pt7b);
  display.setTextColor(TFT_BLACK);
  display.drawString("Please recharge via USB-C", 800, 665);

  display.setFreeFont(&Poppins_Regular16pt7b);
  display.drawString("Press Reset after charging to resume daily updates.", 800, 740);

  if (lastSavedDate.length() > 0) {
    display.setFreeFont(&Poppins_Regular14pt7b);
    String lastSeen = "Last " + (lastSavedTime.length() > 0 ? lastSavedTime : "updated") + " on " + lastSavedDate;
    display.drawString(lastSeen, 800, 825);
  }

  display.fillRect(0, 1134, 1600, 66, TFT_RED);
  display.setTextDatum(TL_DATUM);
  display.setTextColor(TFT_WHITE);

  display.setFreeFont(&Poppins_Regular12pt7b);
  display.setCursor(55, 1173);
  display.print("Display Paused to Protect Battery");

  display.setFreeFont(&Poppins_Regular10pt7b);
  display.setTextDatum(TR_DATUM);
  display.drawString(String(lastBatteryVoltage, 2) + "V", 1450, 1153);

  display.drawSmoothRoundRect(1470, 1145, 18, 16, 75, 36, TFT_WHITE);
  display.drawString("0%", 1525, 1153);

  display.setTextDatum(TL_DATUM);
  display.setTextColor(TFT_BLACK);

  display.refresh();
  Serial.println("Low-battery recharge screen displayed.");
}

void drawWorldNews() {
  display.pushImage4BPP(55, 175, 276, 58, worldnews, true);
  display.setFreeFont(&Poppins_Regular14pt7b);
  display.setCursor(90, 212);
  display.print("WORLD NEWS");

  drawTextInBox(display, 65, 255, 950, 150, title1, &Poppins_SemiBold22pt7b);
  drawTextInBox(display, 65, 400, 950, 210, desc1, &Poppins_Regular14pt7b);
  drawTextInBox(display, 65, 695, 950, 150, title2, &Poppins_SemiBold22pt7b);
  drawTextInBox(display, 65, 840, 950, 210, desc2, &Poppins_Regular14pt7b);

  display.setFreeFont(&Poppins_Regular10pt7b);
  display.setTextDatum(TR_DATUM);
  if (source1 == source2) {
    display.drawString("SOURCE: " + source1, 990, 1070);
  } else {
    display.drawString("SOURCE: " + source1 + ", " + source2, 990, 1070);
  }

  display.setTextDatum(TL_DATUM);
}

void drawMarketWatch() {
  display.pushImage4BPP(1100, 175, 276, 58, marketwatch, true);
  display.setFreeFont(&Poppins_Regular14pt7b);
  display.setCursor(1133, 212);
  display.print("MARKET WATCH");

  display.setFreeFont(&Poppins_Medium15pt7b);

  int stockX = 1120;
  int priceX = 1405;
  int iconX = 1430;
  int percentageX = 1567;
  int stockY1 = 295;
  int stockY2 = 515;
  int stockY3 = 515 + 23 + 38;
  int stockY4 = 515 + ((23 + 38) * 2);
  int stockY5 = 515 + ((23 + 38) * 3);

  display.drawString(stock1, stockX, stockY1 - 27);
  display.drawString(stock2, stockX, stockY2 - 27);
  display.drawString(stock3, stockX, stockY3 - 27);
  display.drawString(stock4, stockX, stockY4 - 27);
  display.drawString(stock5, stockX, stockY5 - 27);

  display.setFreeFont(&Poppins_Regular15pt7b);
  display.setTextDatum(TR_DATUM);

  display.drawString(price1, priceX, stockY1 - 27);
  display.drawString(price2, priceX, stockY2 - 27);
  display.drawString(price3, priceX, stockY3 - 27);
  display.drawString(price4, priceX, stockY4 - 27);
  display.drawString(price5, priceX, stockY5 - 27);

  display.setTextDatum(TL_DATUM);

  String slopes[] = { slope1, slope2, slope3, slope4, slope5 };
  decltype(stockY1) stockYs[] = { stockY1, stockY2, stockY3, stockY4, stockY5 };

  for (int i = 0; i < 5; i++) {
    if (slopes[i] == "down") {
      display.pushImage4BPP(iconX, stockYs[i] - 22, 32, 26, red_arrow, true);
    } else if (slopes[i] == "up" || slopes[i] == "flat") {
      display.pushImage4BPP(iconX, stockYs[i] - 22, 32, 26, green_arrow, true);
    }
  }

  display.setFreeFont(&Poppins_Regular14pt7b);
  display.setTextDatum(TR_DATUM);

  String changes[] = { change1, change2, change3, change4, change5 };

  for (int i = 0; i < 5; i++) {
    if (slopes[i] == "up" || slopes[i] == "flat") {
      display.setTextColor(TFT_GREEN);
    } else if (slopes[i] == "down") {
      display.setTextColor(TFT_RED);
    }
    display.drawString(changes[i], percentageX, stockYs[i] - 26);
  }

  display.setTextDatum(TL_DATUM);
  display.setTextColor(TFT_BLACK);

  display.setFreeFont(&Poppins_Regular15pt7b);
  drawLineGraph(1120, 330, 447, 125, history1, history2, history3, history4, history5);
}

void drawAirQuality() {
  display.pushImage4BPP(1100, 780, 276, 58, airquality, true);
  display.setFreeFont(&Poppins_Regular14pt7b);
  display.setCursor(1135, 816);
  display.print("AIR QUALITY");

  display.setFreeFont(&Poppins_Regular15pt7b);
  display.setCursor(1120, 893);
  display.print("AQI");

  display.setFreeFont(&Poppins_Medium34pt7b);
  display.setCursor(1190, 923);
  display.print(aqi);

  display.setFreeFont(&Poppins_Regular16pt7b);
  display.setTextDatum(TR_DATUM);
  if (aqi >= 251) {
    display.drawString("Hazardous", 1530, 890);
  } else if (aqi <= 250 && aqi >= 151) {
    display.drawString("Very", 1530, 850);
    display.drawString("Unhealthy", 1530, 890);
  } else if (aqi <= 150 && aqi >= 101) {
    display.drawString("Unhealthy", 1530, 890);
  } else if (aqi <= 100 && aqi >= 51) {
    display.drawString("Moderate", 1530, 890);
  } else if (aqi <= 50 && aqi >= 0) {
    display.drawString("Good", 1530, 890);
  }

  display.setTextDatum(TL_DATUM);

  display.pushImage4BPP(1105, 1030, 454, 28, threshold, true);

  display.setFreeFont(&Poppins_Regular10pt7b);
  display.setCursor(1115, 1085);
  display.print("0");

  display.setCursor(1315, 1085);
  display.print("125");

  display.setCursor(1505, 1085);
  display.print("250+");

  int arrow_aqix = 1120;

  if (aqi >= 0 && aqi <= 50) {
    arrow_aqix = map(aqi, 0, 50, 1120, 1209);
  } else if (aqi >= 51 && aqi <= 100) {
    arrow_aqix = map(aqi, 51, 100, 1209, 1298);
  } else if (aqi >= 101 && aqi <= 150) {
    arrow_aqix = map(aqi, 101, 150, 1298, 1387);
  } else if (aqi >= 151 && aqi <= 200) {
    arrow_aqix = map(aqi, 151, 200, 1387, 1477);
  } else if (aqi >= 201) {
    arrow_aqix = map(aqi, 201, 250, 1477, 1567);
  }

  arrow_aqix = constrain(arrow_aqix, 1120, 1567);
  arrow_aqix = arrow_aqix - 12;

  display.pushImage4BPP(arrow_aqix - (32 / 2), 975, 34, 30, arrow_api, true);
  display.drawLine(arrow_aqix + 1, 975, arrow_aqix + 1, 1054, TFT_BLACK);
  display.drawLine(arrow_aqix, 975, arrow_aqix, 1054, TFT_BLACK);
  display.drawLine(arrow_aqix - 1, 975, arrow_aqix - 1, 1054, TFT_BLACK);
}

void drawHeader() {
  display.pushImage4BPP(60, 30, 234, 94, axcel_logo, true);

  display.setFreeFont(&Poppins_Bold26pt7b);
  display.setCursor(355, 95);
  display.print(headerTitle);

  display.setFreeFont(&Poppins_Regular15pt7b);
  display.setTextDatum(BR_DATUM);
  display.drawString(dateDay, 1210, 95);

  display.setTextDatum(TL_DATUM);

  struct WeatherIcon {
    const char *code;
    const uint8_t *bitmap;
  };

  const WeatherIcon icons[] = {
    { "01d", clear_sky_day },
    { "01n", clear_sky_day },
    { "02d", few_clouds_day },
    { "02n", few_clouds_day },
    { "03d", clouds },
    { "04d", clouds },
    { "04n", clouds },
    { "09d", shower_rain },
    { "10d", rain_day },
    { "10n", rain_day },
    { "11d", thunderstorm },
    { "13d", snow },
    { "50d", mist }
  };

  const uint8_t *selectedBitmap = clear_sky_day;

  for (const auto &icon : icons) {
    if (weatherCondition == icon.code) {
      selectedBitmap = icon.bitmap;
      break;
    }
  }

  display.pushImage4BPP(1290, 32, 90, 90, selectedBitmap, true);

  display.setFreeFont(&Poppins_Medium30pt7b);
  display.setCursor(1400, 98);
  display.print(temperature);

  for (int i = 0; i < 3; i++) {
    display.drawEllipse(1485, 60, 4 + i, 4 + i, TFT_BLACK);
  }

  display.setFreeFont(&Poppins_Medium15pt7b);
  display.setCursor(1500, 73);
  display.print("C");
}

void drawFooter() {
  if (showLowBatteryBanner) {
    display.fillRect(0, 1134, 1600, 66, TFT_RED);
    display.setTextColor(TFT_WHITE);
  } else {
    display.setTextColor(TFT_BLACK);
  }

  display.setFreeFont(&Poppins_Regular12pt7b);
  display.setCursor(55, 1170);
  if (showLowBatteryBanner) {
    display.print("CRITICAL LOW BATTERY - PLEASE RECHARGE");
  } else {
    display.print(creditText);
  }

  display.setFreeFont(&Poppins_Regular10pt7b);
  display.setCursor(1265, 1170);
  display.print(updateTime);

  auto pillColor = showLowBatteryBanner ? TFT_WHITE : (showLowBatteryPill ? TFT_RED : TFT_BLACK);
  display.drawSmoothRoundRect(1465, 1145, 18, 16, 84, 36, pillColor);
  display.setFreeFont(&Poppins_Regular10pt7b);
  display.setTextDatum(MC_DATUM);
  display.setTextColor(pillColor);
  display.drawString(battery, 1507, 1162);

  display.setTextDatum(TL_DATUM);
  display.setTextColor(TFT_BLACK);
}

void drawDivider() {
  display.pushImage4BPP(0, 135, 1600, 14, accent, true);
  display.pushImage4BPP(0, 1120, 1600, 14, accent, true);

  for (int i = 0; i < 3; i++) {
    display.drawLine(1070 - i, 175, 1070 - i, 1090, TFT_BLACK);
  }

  for (int i = 0; i < 3; i++) {
    display.drawLine(1265 - i, 45, 1265 - i, 110, TFT_BLACK);
  }

  for (int i = 0; i < 2; i++) {
    display.drawLine(75, 650 - i, 990, 650 - i, TFT_BLACK);
  }

  for (int i = 0; i < 2; i++) {
    display.drawLine(1120, 750 - i, 1550, 750 - i, TFT_BLACK);
  }
}

void drawTextInBox(Seeed_GFX &display, int16_t x, int16_t y, int16_t w, int16_t h, const String &text, const GFXfont *font) {
  if (font != nullptr) {
    display.setFreeFont(font);
  }

  display.setTextWrap(false);
  display.setTextDatum(TL_DATUM);

  int16_t lineHeight = display.fontHeight();
  if (w <= 0 || lineHeight <= 0 || lineHeight > h) return;

  int16_t cursorY = y;
  String currentLine = "";
  int len = text.length();
  int i = 0;

  while (i < len) {
    if (text[i] == '\n') {
      if (cursorY + lineHeight > y + h) return;
      if (display.textWidth(currentLine) <= w) {
        display.drawString(currentLine, x, cursorY);
      }
      currentLine = "";
      cursorY += lineHeight;
      i++;
      continue;
    }

    if (text[i] == ' ') {
      i++;
      continue;
    }

    int wordStart = i;
    while (i < len && text[i] != ' ' && text[i] != '\n') {
      i++;
    }
    String word = text.substring(wordStart, i);

    while (display.textWidth(word) > w && word.length() > 1) {
      if (currentLine.length() > 0) {
        if (cursorY + lineHeight > y + h) return;
        display.drawString(currentLine, x, cursorY);
        currentLine = "";
        cursorY += lineHeight;
      }

      int splitIdx = 1;
      while (splitIdx < (int)word.length() && display.textWidth(word.substring(0, splitIdx + 1)) <= w) {
        splitIdx++;
      }

      if (cursorY + lineHeight > y + h) return;
      display.drawString(word.substring(0, splitIdx), x, cursorY);
      cursorY += lineHeight;
      word = word.substring(splitIdx);
    }

    String candidate = (currentLine.length() == 0) ? word : (currentLine + " " + word);

    if (display.textWidth(candidate) <= w) {
      currentLine = candidate;
    } else {
      if (cursorY + lineHeight > y + h) return;
      if (display.textWidth(currentLine) <= w) {
        display.drawString(currentLine, x, cursorY);
      }
      cursorY += lineHeight;
      currentLine = word;
    }
  }

  if (currentLine.length() > 0 && (cursorY + lineHeight <= y + h) && (display.textWidth(currentLine) < w)) {
    display.drawString(currentLine, x, cursorY);
  }
}

void drawLineGraph(int16_t x, int16_t y, int16_t width, int16_t height, float history1, float history2, float history3, float history4, float history5) {
  if (width <= 0 || height <= 0) return;

  float values[5] = { history5, history4, history3, history2, history1 };
  for (int i = 0; i < 5; i++) {
    if (!isfinite(values[i])) return;
  }

  int16_t maxRadius = min(width, height) / 4;
  if (maxRadius < 1) maxRadius = 1;
  int16_t dotRadius = constrain(height / 16, 2, 10);
  if (dotRadius > maxRadius) dotRadius = maxRadius;
  int16_t lineHalfWidth = constrain((dotRadius * 2) / 5, 1, 3);

  int16_t pad = dotRadius + 1;
  int16_t plotX = x + pad;
  int16_t plotY = y + pad;
  int16_t plotW = width - (2 * pad);
  int16_t plotH = height - (2 * pad);
  if (plotW <= 0 || plotH <= 0) return;

  auto graphColor = (slope1 == "up" || slope1 == "flat") ? TFT_GREEN : (slope1 == "down") ? TFT_RED
                                                                                          : TFT_BLACK;

  float minVal = values[0];
  float maxVal = values[0];
  for (int i = 1; i < 5; i++) {
    if (values[i] < minVal) minVal = values[i];
    if (values[i] > maxVal) maxVal = values[i];
  }
  float range = maxVal - minVal;

  int16_t px[5];
  int16_t py[5];
  for (int i = 0; i < 5; i++) {
    px[i] = plotX + (int16_t)lroundf((plotW * i) / 4.0f);
    if (range <= 1e-7f) {
      py[i] = plotY + (plotH / 2);
    } else {
      float norm = (values[i] - minVal) / range;
      py[i] = plotY + plotH - (int16_t)lroundf(norm * plotH);
    }
  }

  for (int i = 0; i < 4; i++) {
    float dx = (float)(px[i + 1] - px[i]);
    float dy = (float)(py[i + 1] - py[i]);
    float len = sqrtf(dx * dx + dy * dy);

    if (fabsf(dx) >= fabsf(dy)) {
      int16_t span = (dx == 0.0f) ? lineHalfWidth : (int16_t)lroundf(lineHalfWidth * (len / fabsf(dx)));
      for (int16_t o = -span; o <= span; o++) {
        display.drawLine(px[i], py[i] + o, px[i + 1], py[i + 1] + o, graphColor);
      }
    } else {
      int16_t span = (dy == 0.0f) ? lineHalfWidth : (int16_t)lroundf(lineHalfWidth * (len / fabsf(dy)));
      for (int16_t o = -span; o <= span; o++) {
        display.drawLine(px[i] + o, py[i], px[i + 1] + o, py[i + 1], graphColor);
      }
    }
  }

  for (int i = 0; i < 5; i++) {
    display.fillEllipse(px[i], py[i], dotRadius, dotRadius, graphColor);
  }
}

bool connectWiFi(uint32_t timeoutMs) {
  WiFi.begin(); 

  Serial.print("Connecting to saved Wi-Fi");

  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < timeoutMs) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Connected. IP: ");
    Serial.println(WiFi.localIP());
    return true;
  }

  Serial.println("Wi-Fi connection timed out.");
  return false;
}

bool checkDoubleReset(esp_reset_reason_t reason) {
  bool eligible = (reason == ESP_RST_POWERON || reason == ESP_RST_EXT);
  prefs.begin("pulse", false);

  if (!eligible) {
    prefs.putBool("armed", false);
    prefs.end();
    return false;
  }

  if (prefs.getBool("armed", false)) {
    prefs.putBool("armed", false); 
    prefs.end();
    return true;
  }

  prefs.putBool("armed", true);
  prefs.end();

  digitalWrite(LED_PIN, LOW); 
  delay(ARMED_WINDOW_MS);
  digitalWrite(LED_PIN, HIGH); 

  prefs.begin("pulse", false);
  prefs.putBool("armed", false);
  prefs.end();
  return false;
}

bool runWiFiSetupPortal(WiFiManager &wm, uint32_t timeoutMs) {
  WiFi.disconnect(false, false);
  wm.setConfigPortalBlocking(false);
  wm.startConfigPortal(SETUP_AP_NAME, SETUP_AP_PASS);

  Serial.printf("Setup Mode ON -> AP: %s\n", SETUP_AP_NAME);

  uint32_t start = millis();
  uint32_t lastBlink = 0;
  bool ledState = LOW;

  while ((millis() - start) < timeoutMs) {
    if (wm.process() && WiFi.status() == WL_CONNECTED) {
      digitalWrite(LED_PIN, HIGH);
      Serial.print("Wi-Fi configured. IP: ");
      Serial.println(WiFi.localIP());
      return true;
    }

    if (millis() - lastBlink >= 200) {
      lastBlink = millis();
      ledState = !ledState;
      digitalWrite(LED_PIN, ledState);
    }
    delay(10);
  }

  wm.stopConfigPortal();
  digitalWrite(LED_PIN, HIGH);
  Serial.println("Setup Mode timed out.");
  return false;
}

bool syncTimeNTP(uint32_t timeoutMs) {
  configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER_1, NTP_SERVER_2, NTP_SERVER_3);

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, timeoutMs)) {
    Serial.println("NTP sync failed: timed out");
    return false;
  }

  char dateBuf[32];
  strftime(dateBuf, sizeof(dateBuf), "%A, %d %b, %Y", &timeinfo);
  dateDay = String(dateBuf);

  char timeBuf[24];
  int hour12 = timeinfo.tm_hour % 12;
  if (hour12 == 0) hour12 = 12;
  snprintf(timeBuf, sizeof(timeBuf), "Updated %d:%02d%s", hour12, timeinfo.tm_min, (timeinfo.tm_hour >= 12) ? "PM" : "AM");
  updateTime = String(timeBuf);

  Serial.println("NTP synced: " + dateDay + ", " + updateTime);
  return true;
}

uint64_t secondsUntilNextUpdate() {
  setenv("TZ", "MYT-8", 1);
  tzset();

  struct tm now;
  if (!getLocalTime(&now, 100) || now.tm_year < 124) {
    Serial.println("Clock not synced; fallback sleep 5h.");
    return 5ULL * 3600ULL;
  }

  int32_t nowSec = now.tm_hour * 3600 + now.tm_min * 60 + now.tm_sec;
  const int32_t targets[] = {
    7 * 3600 + 30,        // 07:00:30
    12 * 3600 + 30,       // 12:00:30 
    (24 + 7) * 3600 + 30  // 07:00:30 tmr
  };

  for (int i = 0; i < 3; i++) {
    int32_t diff = targets[i] - nowSec;
    if (diff >= 1800) {
      return (uint64_t)diff;
    }
  }
  return 5ULL * 3600ULL;
}

void goToDeepSleep(uint64_t seconds) {
  time_t nowEpoch = time(nullptr);
  expectedWakeEpoch = (nowEpoch > 1700000000) ? ((int64_t)nowEpoch + (int64_t)seconds) : 0;

  Serial.printf("Sleeping for %llu s...\n", seconds);
  Serial.flush();
  if (test) delay(500);
  digitalWrite(LED_PIN, HIGH);
  prevAwakeMs = millis();
  esp_sleep_enable_timer_wakeup(seconds * 1000000ULL);
  esp_deep_sleep_start();
}

void goToIndefiniteDeepSleep() {
  Serial.println("Battery critical/locked. Entering indefinite deep sleep until Reset.");
  Serial.flush();
  if (test) delay(500);
  digitalWrite(LED_PIN, HIGH);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_deep_sleep_start();
}

String fetchJson(const char *url) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Fetch skipped: Wi-Fi not connected.");
    return "";
  }

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setTimeout(30000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

  if (!http.begin(client, url)) {
    Serial.println("HTTP begin failed.");
    return "";
  }
  http.addHeader("X-Pulse-Token", WORKER_TOKEN);
  http.addHeader("X-Battery-V", String(lastBatteryVoltage, 2));
  http.addHeader("X-Bat-State", String((int)batState));
  http.addHeader("X-Fail-Count", String(failCount));
  http.addHeader("X-Reset-Reason", String((int)esp_reset_reason()));
  http.addHeader("X-Wifi-Rssi", String(WiFi.RSSI()));
  http.addHeader("X-Fw-Version", "1.0");

  String diag = "adc=" + String(lastRawAdc, 1) + ";life=" + String(lifeBoots) + ";cyc=" + String(cycleBoots);
  if (prevAwakeMs > 0) diag += ";prevMs=" + String(prevAwakeMs);
  if (isfinite(dieTempC)) diag += ";t=" + String(dieTempC, 1);
  if (hasWakeDrift) diag += ";drift=" + String(wakeDriftSec);
  http.addHeader("X-Pulse-Diag", diag);

  int httpCode = http.GET();
  String payload = "";

  if (httpCode == HTTP_CODE_OK) {
    payload = http.getString();
    Serial.printf("Fetched %d bytes\n", payload.length());
  } else {
    Serial.printf("HTTP GET failed, code: %d (%s)\n", httpCode, http.errorToString(httpCode).c_str());
    if (httpCode > 0) {
      Serial.println(http.getString());
    }
  }

  http.end();
  return payload;
}

int batVoltageToPct(float v) {
  static const float curveV[] = { 4.20f, 4.11f, 4.02f, 3.95f, 3.87f, 3.84f, 3.80f, 3.77f, 3.73f, 3.69f, 3.61f, 3.30f };
  static const int curvePct[] = { 100, 90, 80, 70, 60, 50, 40, 30, 20, 10, 5, 0 };
  const int n = sizeof(curveV) / sizeof(curveV[0]);

  if (isnan(v) || isinf(v)) return 0;
  if (v >= curveV[0]) return 100;
  if (v <= curveV[n - 1]) return 0;

  for (int i = 0; i < n - 1; i++) {
    if (v >= curveV[i + 1] && v <= curveV[i]) {
      float frac = (v - curveV[i + 1]) / (curveV[i] - curveV[i + 1]);
      return (int)lroundf(curvePct[i + 1] + frac * (curvePct[i] - curvePct[i + 1]));
    }
  }
  return 0;
}

BatteryState checkBattery() {
  pinMode(VOLT_PIN, INPUT);
  pinMode(ADC_ENABLE_PIN, OUTPUT);
  digitalWrite(ADC_ENABLE_PIN, HIGH);

  delay(20);

  analogReadResolution(12);

  const int NUM_SAMPLES = 12;
  uint32_t adcSum = 0;
  for (int i = 0; i < NUM_SAMPLES; i++) {
    adcSum += analogRead(VOLT_PIN);
    delay(2);
  }

  digitalWrite(ADC_ENABLE_PIN, LOW);

  float avgAdc = adcSum / (float)NUM_SAMPLES;
  lastRawAdc = avgAdc;
  float voltage = (avgAdc / 4095.0f) * 7.16f;
  lastBatteryVoltage = voltage;

  int btyLevel = batVoltageToPct(voltage);
  battery = String(btyLevel) + "%";

  prefs.begin("pulse", false);
  bool locked = prefs.getBool("lowBatLock", false);
  lastSavedDate = prefs.getString("lastDate", "");
  lastSavedTime = prefs.getString("lastTime", "");

  lifeBoots = prefs.getUInt("lifeBoots", 0);
  cycleBoots = prefs.getUInt("cycleBoots", 0);

  BatteryState state = BAT_OK;

  if (voltage < BAT_HARD_STOP_V) {
    if (!locked) {
      prefs.putBool("lowBatLock", true);
      locked = true;
    }
    showLowBatteryPill = true;
    showLowBatteryBanner = true;
    battery = "0%";
    state = BAT_HARD_SLEEP;
  } else if (locked) {
    if (voltage >= BAT_RECOVER_V) {
      prefs.putBool("lowBatLock", false);
      locked = false;
      cycleBoots = 0;
      prefs.putUInt("cycleBoots", 0);
      prefs.putBool("lowBatLock", false);
      locked = false;
    } else {
      showLowBatteryPill = true;
      showLowBatteryBanner = true;
      battery = "0%";
      state = BAT_HARD_SLEEP;
    }
  }

  if (state != BAT_HARD_SLEEP) {
    if (voltage <= BAT_CRITICAL_V) {
      prefs.putBool("lowBatLock", true);
      locked = true;
      showLowBatteryPill = true;
      showLowBatteryBanner = true;
      battery = "0%";
      state = BAT_CRITICAL_DRAW;
    } else if (voltage <= BAT_LOW_WARN_V) {
      showLowBatteryPill = true;
      showLowBatteryBanner = false;
      state = BAT_LOW_WARN;
    } else {
      showLowBatteryPill = false;
      showLowBatteryBanner = false;
      state = BAT_OK;
    }
  }

  prefs.end();

  Serial.printf("Battery: %.2fV (%s) | locked: %d | state: %d\n",
                voltage, battery.c_str(), locked ? 1 : 0, (int)state);
  return state;
}

void loop() {
}