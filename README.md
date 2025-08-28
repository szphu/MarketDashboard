# ESP32C6 FX Dashboard

ESP32-C6 と 320×240 ILI9341 TFT を使ったミニ・マーケットダッシュボードです。  
取得データは以下のとおりです。

- USD/JPY（GMOコイン FX Public REST, 15秒ごと）
- BTC 手数料（mempool.space `hourFee`, 10分ごと）
- ETH ガス価格（JSON-RPC `eth_gasPrice`, 30秒ごと／失敗時は `eth_feeHistory` にフォールバック）

London / New York のマーケット時刻を同時表示し、値更新時のみ再描画することでチラつきを抑えています。

---

## ハードウェア

- Seeed **XIAO ESP32-C6**
- ILI9341 320×240 SPI TFT（Adafruit 互換）
- XPT2046 タッチコントローラ（タッチは未使用でも可）

### 配線（XIAO ESP32-C6 ⇄ ILI9341 / XPT2046）

| 信号 | XIAO ピン | 備考 |
|---|---:|---|
| TFT_SCLK | D8 (GPIO19) | SPI SCK |
| TFT_MOSI | D10 (GPIO18) | SPI MOSI |
| TFT_MISO | D9 (GPIO20) | SPI MISO |
| TFT_CS   | D3 (GPIO21) | 画面 CS |
| TFT_DC   | D2 (GPIO2)  | D/C |
| TFT_RST  | D1 (GPIO1)  | RESET |
| TOUCH_CS | D0 (GPIO0)  | タッチ CS（未使用可） |
| TOUCH_IRQ| D7 (GPIO17) | タッチ IRQ（未使用可） |

---

## ソフトウェア要件

- Arduino IDE（または PlatformIO）
- ESP32 ボードパッケージ（ESP32-C6 対応版）
- ライブラリ
  - `Adafruit_ILI9341`
  - `Adafruit_GFX`
  - `XPT2046_Touchscreen`
  - `ArduinoJson`
  - `HTTPClient`（ESP32 標準）
  - `WiFiClientSecure`（ESP32 標準）

---

## 取得するAPI

- **GMOコイン FX Public REST**  
  `GET https://forex-api.coin.z.com/public/v1/ticker`  
  `USD_JPY` の `ask` / `bid` を取得し、中値 `(ask+bid)/2` を表示。

- **mempool.space**  
  `GET https://mempool.space/api/v1/fees/recommended`  
  `hourFee`（sat/vB）を表示。

- **Ethereum Public RPC**  
  1st:`https://ethereum-rpc.publicnode.com` / 2nd(フォールバック):`https://cloudflare-eth.com`  
  `eth_gasPrice`（失敗時は `eth_feeHistory`）で gwei を算出。

---

## セットアップ

1. 本リポジトリの `.ino` を開く。
2. Wi-Fi 情報をコード先頭の定数に設定。
   ```cpp
   const char* WIFI_SSID = "your-ssid";
   const char* WIFI_PASS = "your-password";
