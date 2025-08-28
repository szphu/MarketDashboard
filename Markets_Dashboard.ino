#include <WiFi.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <XPT2046_Touchscreen.h>
#include <time.h>
#include <esp_sntp.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>

const char* WIFI_SSID = ""; //WiFiのSSIDを記入
const char* WIFI_PASS = ""; //WiFiのPassを記入

const char* GMO_FX_TICKER = "https://forex-api.coin.z.com/public/v1/ticker";
static uint32_t lastFxFetchMs = 0;
static const uint32_t FX_REFRESH_MS = 15000;

const char* MEMPOOL_FEE_URL = "https://mempool.space/api/v1/fees/recommended";
static uint32_t lastFeeFetchMs = 0;
static const uint32_t FEE_REFRESH_MS = 600000;

const char* ETH_RPC_URL = "https://ethereum-rpc.publicnode.com";
static uint32_t lastGasFetchMs = 0;
static const uint32_t GAS_REFRESH_MS = 30000;
const char* ETH_RPC_FALLBACK = "https://cloudflare-eth.com";

#define TFT_SCLK 19
#define TFT_MOSI 18
#define TFT_MISO 20
#define TFT_CS   21
#define TFT_DC   2
#define TFT_RST  1
#define TOUCH_CS  0
#define TOUCH_IRQ 17

Adafruit_ILI9341 tft(TFT_CS, TFT_DC, TFT_RST);
XPT2046_Touchscreen ts(TOUCH_CS, TOUCH_IRQ);

#define COLOR565(r,g,b) ( ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b) >> 3) )
const uint16_t BG_COLOR          = ILI9341_BLACK;
const uint16_t BOX_COLOR         = COLOR565(60, 80, 96);
const uint16_t TOPBAR_BG         = COLOR565(255,153,0);
const uint16_t TITLE_COLOR       = COLOR565(0, 0, 0);
const uint16_t LABEL_COLOR       = COLOR565(255,153,0);
const uint16_t TIME_OPEN_COLOR   = COLOR565(0, 255, 90);
const uint16_t TIME_CLOSED_COLOR = COLOR565(0, 40, 80);
const uint16_t SUBTEXT_COLOR     = COLOR565(200,200,200);
const uint16_t SEP_COLOR         = COLOR565(35,35,35);

const int TOPBAR_H = 20;
const int BOX_W    = 300;
const int BOX_H    = 56;
const int BOX_X    = 10;
const int BOX_GAP  = 14;
const int BOX_Y1   = TOPBAR_H + 6;
const int BOX_Y2   = BOX_Y1 + BOX_H + BOX_GAP;
const int LABEL_X  = 20;
const int TIME_BOX_LEFT = 92;

const GFXfont* TITLE_FONT = &FreeSans9pt7b;
const GFXfont* LABEL_FONT = &FreeSansBold12pt7b;
const GFXfont* TIME_FONT  = &FreeSansBold24pt7b;

int LDN_LABEL_BASE, NYC_LABEL_BASE, LDN_TIME_BASE, NYC_TIME_BASE;
int TIME_BOX_W = 0, TIME_BOX_H = 0, TIME_BOX_YOFF = 0;

GFXcanvas16* timeCanvas   = nullptr;
GFXcanvas16* midCanvas    = nullptr;
GFXcanvas16* footerCanvas = nullptr;

const int MID_H = 18;
const int MID_TOP_MARGIN = 6;
const GFXfont* MID_FONT = &FreeSans9pt7b;
uint32_t lastMidMs = 0;
const uint32_t MID_REFRESH_MS = 5000;
float FX_USDJPY = 153.42f;
float FX_DXY    = 101.23f;

const int FOOTER_H = 28;
const GFXfont* FOOTER_FONT = &FreeSans9pt7b;
uint32_t lastFooterMs = 0;
const uint32_t FOOTER_REFRESH_MS = 5000;
float ETH_GAS_GWEI  = 12.0f;
int BTC_FEE_SATVB = 7;

const char* NTP1 = "pool.ntp.org";
const char* NTP2 = "time.google.com";

String prevLdn = "--:--:--", prevNyc = "--:--:--";
uint32_t lastDrawMs = 0;

int baselineCenteredY(const GFXfont* font, const char* text, int top, int h) {
  tft.setFont(font);
  int16_t x1, y1; uint16_t w, hh;
  tft.getTextBounds(text, 0, 0, &x1, &y1, &w, &hh);
  return top + (h - hh) / 2 - y1;
}
String timeInTZ(const char* tz, time_t now) {
  struct tm tt; setenv("TZ", tz, 1); tzset(); localtime_r(&now, &tt);
  char buf[16]; strftime(buf, sizeof(buf), "%H:%M:%S", &tt);
  return String(buf);
}
bool isMarketOpen(const char* tz, int startMin, int endMin, time_t now) {
  struct tm tt; setenv("TZ", tz, 1); tzset(); localtime_r(&now, &tt);
  if (tt.tm_wday == 0 || tt.tm_wday == 6) return false;
  int m = tt.tm_hour * 60 + tt.tm_min; return (m >= startMin && m < endMin);
}
void ensureTimeSynced() {
  configTime(0, 0, NTP1, NTP2);
  for (int i = 0; i < 80; ++i) { if (time(nullptr) > 1700000000) return; delay(200); }
}

void computeLayout() {
  LDN_LABEL_BASE = baselineCenteredY(LABEL_FONT, "LDN", BOX_Y1, BOX_H);
  NYC_LABEL_BASE = baselineCenteredY(LABEL_FONT, "NYC", BOX_Y2, BOX_H);
  LDN_TIME_BASE  = baselineCenteredY(TIME_FONT,  "88:88:88", BOX_Y1, BOX_H);
  NYC_TIME_BASE  = baselineCenteredY(TIME_FONT,  "88:88:88", BOX_Y2, BOX_H);
  tft.setFont(TIME_FONT);
  int16_t x1, y1; uint16_t w, h;
  tft.getTextBounds("88:88:88", 0, 0, &x1, &y1, &w, &h);
  TIME_BOX_W   = (int)w;
  TIME_BOX_H   = (int)h;
  TIME_BOX_YOFF = (int)y1;
  if (timeCanvas)   { delete timeCanvas;   timeCanvas   = nullptr; }
  if (midCanvas)    { delete midCanvas;    midCanvas    = nullptr; }
  if (footerCanvas) { delete footerCanvas; footerCanvas = nullptr; }
  timeCanvas   = new GFXcanvas16(TIME_BOX_W, TIME_BOX_H);
  midCanvas    = new GFXcanvas16(tft.width(), (MID_H < 12 ? 12 : MID_H));
  footerCanvas = new GFXcanvas16(tft.width(), FOOTER_H);
}

void drawTopBar() {
  tft.fillRect(0, 0, tft.width(), TOPBAR_H, TOPBAR_BG);
  tft.setFont(TITLE_FONT);
  tft.setTextColor(TITLE_COLOR, TOPBAR_BG);
  tft.setCursor(6, 15);
  tft.print("MARKETS / FX DASHBOARD");
}

void drawStaticUI() {
  tft.fillScreen(BG_COLOR);
  tft.setRotation(1);
  tft.setTextWrap(false);
  drawTopBar();
  computeLayout();
  tft.drawRect(BOX_X, BOX_Y1, BOX_W, BOX_H, BOX_COLOR);
  tft.drawRect(BOX_X, BOX_Y2, BOX_W, BOX_H, BOX_COLOR);
  tft.drawFastVLine(82, BOX_Y1 + 4, BOX_H - 8, LABEL_COLOR);
  tft.drawFastVLine(82, BOX_Y2 + 4, BOX_H - 8, LABEL_COLOR);
  tft.setFont(LABEL_FONT);
  tft.setTextColor(LABEL_COLOR, BG_COLOR);
  tft.setCursor(LABEL_X, LDN_LABEL_BASE); tft.print("LDN");
  tft.setCursor(LABEL_X, NYC_LABEL_BASE); tft.print("NYC");
  tft.fillCircle(BOX_X + 6, LDN_LABEL_BASE - 2, 3, TIME_CLOSED_COLOR);
  tft.fillCircle(BOX_X + 6, NYC_LABEL_BASE - 2, 3, TIME_CLOSED_COLOR);
  tft.drawFastHLine(0, tft.height() - FOOTER_H - 1, tft.width(), SEP_COLOR);
}

void blitTimeRightAligned(int baselineY, const String& text, uint16_t color, int boxLeftX) {
  if (!timeCanvas) return;
  timeCanvas->fillScreen(BG_COLOR);
  timeCanvas->setFont(TIME_FONT);
  timeCanvas->setTextWrap(false);
  int baseInCanvasY = -TIME_BOX_YOFF;
  int16_t x1, y1; uint16_t w, h;
  timeCanvas->getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
  int drawX = TIME_BOX_W - ((int)x1 + (int)w);
  timeCanvas->setTextColor(color);
  timeCanvas->setCursor(drawX, baseInCanvasY);
  timeCanvas->print(text);
  int dstY = baselineY + TIME_BOX_YOFF;
  tft.drawRGBBitmap(boxLeftX, dstY, timeCanvas->getBuffer(), TIME_BOX_W, TIME_BOX_H);
}

void showTimes() {
  if (millis() - lastDrawMs < 1000) return;
  lastDrawMs = millis();
  time_t now = time(nullptr);
  String ldn = timeInTZ("GMT0BST,M3.5.0/1,M10.5.0/2", now);
  String nyc = timeInTZ("EST5EDT,M3.2.0/2,M11.1.0/2", now);
  bool ldnOpen = isMarketOpen("GMT0BST,M3.5.0/1,M10.5.0/2", 8*60, 16*60+30, now);
  bool nycOpen = isMarketOpen("EST5EDT,M3.2.0/2,M11.1.0/2", 9*60+30, 16*60, now);
  tft.fillCircle(BOX_X + 6, LDN_LABEL_BASE - 2, 3, ldnOpen ? TIME_OPEN_COLOR : TIME_CLOSED_COLOR);
  tft.fillCircle(BOX_X + 6, NYC_LABEL_BASE - 2, 3, nycOpen ? TIME_OPEN_COLOR : TIME_CLOSED_COLOR);
  if (ldn != prevLdn) { blitTimeRightAligned(LDN_TIME_BASE, ldn, ldnOpen ? TIME_OPEN_COLOR : TIME_CLOSED_COLOR, TIME_BOX_LEFT); prevLdn = ldn; }
  if (nyc != prevNyc) { blitTimeRightAligned(NYC_TIME_BASE, nyc, nycOpen ? TIME_OPEN_COLOR : TIME_CLOSED_COLOR, TIME_BOX_LEFT); prevNyc = nyc; }
}

int baselineInCanvas(GFXcanvas16* c, const GFXfont* font, int h) {
  c->setFont(font);
  int16_t x1, y1; uint16_t w, hh;
  c->getTextBounds("H", 0, 0, &x1, &y1, &w, &hh);
  return (h - hh)/2 - y1;
}

void renderMid(float usdJpy, float dxy) {
  if (!midCanvas) return;
  midCanvas->fillScreen(BG_COLOR);
  midCanvas->setFont(MID_FONT);
  midCanvas->setTextWrap(false);
  char buf[64];
  snprintf(buf, sizeof(buf), "USD/JPY %.2f", usdJpy);
  int baseY = baselineInCanvas(midCanvas, MID_FONT, midCanvas->height());
  midCanvas->setTextColor(SUBTEXT_COLOR);
  midCanvas->setCursor(8, baseY);
  midCanvas->print(buf);
  int sepY = tft.height() - FOOTER_H - 1;
  int dstY = BOX_Y2 + BOX_H + MID_TOP_MARGIN;
  if (dstY + midCanvas->height() > sepY - 2) {
    dstY = sepY - 2 - midCanvas->height();
  }
  if (dstY < BOX_Y2 + BOX_H) dstY = BOX_Y2 + BOX_H;
  tft.drawRGBBitmap(0, dstY, midCanvas->getBuffer(), midCanvas->width(), midCanvas->height());
}

void renderFooter(float ethGwei, int btcSatVB) {
  if (!footerCanvas) return;
  footerCanvas->fillScreen(BG_COLOR);
  footerCanvas->setFont(FOOTER_FONT);
  footerCanvas->setTextWrap(false);
  String line = String("ETH ") + String(ethGwei, 2) + String(" gwei   BTC ") + String(btcSatVB) + String(" sat/vB");
  int16_t x1, y1; uint16_t w, h;
  footerCanvas->getTextBounds(line, 0, 0, &x1, &y1, &w, &h);
  int baseY = (FOOTER_H - h)/2 - y1;
  footerCanvas->setTextColor(SUBTEXT_COLOR);
  footerCanvas->setCursor(8, baseY);
  footerCanvas->print(line);
  tft.drawFastHLine(0, tft.height() - FOOTER_H - 1, tft.width(), SEP_COLOR);
  tft.drawRGBBitmap(0, tft.height() - FOOTER_H, footerCanvas->getBuffer(), footerCanvas->width(), FOOTER_H);
}

bool fetchUsdJpy(float &outMid) {
  WiFiClientSecure client;
  client.setTimeout(6000);
  client.setInsecure();
  HTTPClient https;
  if (!https.begin(client, GMO_FX_TICKER)) return false;
  int code = https.GET();
  if (code != HTTP_CODE_OK) { https.end(); return false; }
  String payload = https.getString();
  https.end();
  StaticJsonDocument<6144> doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) return false;
  JsonArray arr = doc["data"].as<JsonArray>();
  if (arr.isNull()) return false;
  for (JsonObject o : arr) {
    const char* sym = o["symbol"] | "";
    if (strcmp(sym, "USD_JPY") == 0) {
      const char* askS = o["ask"] | "0";
      const char* bidS = o["bid"] | "0";
      float ask = atof(askS);
      float bid = atof(bidS);
      if (ask > 0 && bid > 0) {
        outMid = (ask + bid) * 0.5f;
        return true;
      }
    }
  }
  return false;
}

bool fetchBtcFee(int &outHourFee) {
  WiFiClientSecure client;
  client.setTimeout(6000);
  client.setInsecure();
  HTTPClient https;
  if (!https.begin(client, MEMPOOL_FEE_URL)) return false;
  int code = https.GET();
  if (code != HTTP_CODE_OK) { https.end(); return false; }
  String payload = https.getString();
  https.end();
  StaticJsonDocument<512> doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) return false;
  if (!doc.containsKey("hourFee")) return false;
  outHourFee = doc["hourFee"].as<int>();
  return outHourFee >= 0;
}

bool fetchEthGasGwei(float &outGwei) {
  const char* rpcList[2] = { ETH_RPC_URL, ETH_RPC_FALLBACK };
  const String bodyGasPrice = F("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"eth_gasPrice\",\"params\":[]}");
  const String bodyFeeHist  = F("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"eth_feeHistory\",\"params\":[1,\"latest\",[]]}");
  for (int i = 0; i < 2; ++i) {
    WiFiClientSecure client;
    client.setTimeout(10000);
    client.setInsecure();
    HTTPClient https;
    https.setReuse(false);
    if (!https.begin(client, rpcList[i])) continue;
    https.addHeader("Content-Type", "application/json");
    https.addHeader("Connection", "close");
    int code = https.POST(bodyGasPrice);
    String payload = https.getString();
    https.end();
    Serial.printf("[gas] RPC %d HTTP=%d", i, code);
    if (code == HTTP_CODE_OK) {
      Serial.println(payload);
      StaticJsonDocument<256> doc;
      DeserializationError err = deserializeJson(doc, payload);
      if (!err && !doc.containsKey("error")) {
        String hexStr = doc["result"].as<String>();
        if (hexStr.length() > 0) {
          const char* p = (hexStr.startsWith("0x") || hexStr.startsWith("0X")) ? hexStr.c_str() + 2 : hexStr.c_str();
          uint64_t wei = 0ULL;
          for (const char* q = p; *q; ++q) {
            char c = *q;
            uint8_t v = (c >= '0' && c <= '9') ? (c - '0') : (c >= 'a' && c <= 'f') ? (c - 'a' + 10) : (c >= 'A' && c <= 'F') ? (c - 'A' + 10) : 255;
            if (v == 255) { wei = 0ULL; break; }
            wei = (wei << 4) | v;
          }
          if (wei > 0ULL) {
            outGwei = (float)((double)wei / 1000000000.0);
            Serial.printf("[gas] gwei=%.6f", outGwei);
            return true;
          }
        }
      }
    }
    if (!https.begin(client, rpcList[i])) continue;
    https.addHeader("Content-Type", "application/json");
    https.addHeader("Connection", "close");
    code = https.POST(bodyFeeHist);
    payload = https.getString();
    https.end();
    Serial.printf("[gas] feeHistory RPC %d HTTP=%d", i, code);
    if (code != HTTP_CODE_OK) continue;
    Serial.println(payload);
    StaticJsonDocument<768> doc2;
    DeserializationError err2 = deserializeJson(doc2, payload);
    if (err2 || doc2.containsKey("error")) continue;
    JsonObject res = doc2["result"];
    if (res.isNull()) continue;
    JsonArray baseFees = res["baseFeePerGas"].as<JsonArray>();
    if (baseFees.isNull() || baseFees.size() == 0) continue;
    String hexFeeStr = baseFees[baseFees.size() - 1].as<String>();
    if (hexFeeStr.length() == 0) continue;
    const char* p2 = (hexFeeStr.startsWith("0x") || hexFeeStr.startsWith("0X")) ? hexFeeStr.c_str() + 2 : hexFeeStr.c_str();
    uint64_t wei2 = 0ULL;
    for (const char* q = p2; *q; ++q) {
      char c = *q; uint8_t v = (c >= '0' && c <= '9') ? (c - '0') : (c >= 'a' && c <= 'f') ? (c - 'a' + 10) : (c >= 'A' && c <= 'F') ? (c - 'A' + 10) : 255;
      if (v == 255) { wei2 = 0ULL; break; }
      wei2 = (wei2 << 4) | v;
    }
    if (wei2 == 0ULL) continue;
    outGwei = (float)((double)wei2 / 1000000000.0);
    Serial.printf("[gas] feeHistory gwei=%.6f", outGwei);
    return true;
  }
  return false;
}

void setup() {
  Serial.begin(115200);
  delay(200);
  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TFT_CS);
  tft.begin();
  tft.setRotation(1);
  ts.begin();
  tft.fillScreen(BG_COLOR);
  tft.setFont(); tft.setTextColor(ILI9341_WHITE, BG_COLOR);
  tft.setCursor(10, 10); tft.print("WiFi connecting...");
  WiFi.mode(WIFI_STA); WiFi.setAutoReconnect(true); WiFi.persistent(false);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) { delay(200); }
  sntp_set_sync_interval(6UL * 60UL * 60UL * 1000UL);
  ensureTimeSynced();
  drawStaticUI();
  renderMid(FX_USDJPY, FX_DXY);
  renderFooter(ETH_GAS_GWEI, BTC_FEE_SATVB);
  int bootstrapFee; 
  if (fetchBtcFee(bootstrapFee)) {
    BTC_FEE_SATVB = bootstrapFee;
    renderFooter(ETH_GAS_GWEI, BTC_FEE_SATVB);
  }
  float bootstrapGas;
  if (fetchEthGasGwei(bootstrapGas)) {
    ETH_GAS_GWEI = bootstrapGas;
    renderFooter(ETH_GAS_GWEI, BTC_FEE_SATVB);
  }
}

void loop() {
  showTimes();
  if (millis() - lastFxFetchMs > FX_REFRESH_MS) {
    lastFxFetchMs = millis();
    float mid;
    if (fetchUsdJpy(mid)) {
      FX_USDJPY = mid;
      renderMid(FX_USDJPY, FX_DXY);
    }
  }
  if (millis() - lastFeeFetchMs > FEE_REFRESH_MS) {
    lastFeeFetchMs = millis();
    int fee;
    if (fetchBtcFee(fee)) {
      BTC_FEE_SATVB = fee;
      renderFooter(ETH_GAS_GWEI, BTC_FEE_SATVB);
    }
  }
  if (millis() - lastGasFetchMs > GAS_REFRESH_MS) {
    lastGasFetchMs = millis();
    float g;
    if (fetchEthGasGwei(g)) {
      ETH_GAS_GWEI = g;
      renderFooter(ETH_GAS_GWEI, BTC_FEE_SATVB);
    }
  }
  if (millis() - lastMidMs > MID_REFRESH_MS)    { lastMidMs = millis();    renderMid(FX_USDJPY, FX_DXY); }
  if (millis() - lastFooterMs > FOOTER_REFRESH_MS){ lastFooterMs = millis(); renderFooter(ETH_GAS_GWEI, BTC_FEE_SATVB); }
  delay(30);
}
