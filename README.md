# MarketDashboard
ESP32-C6 + ILI9341 で動く為替/手数料ダッシュボード。GMOコインのFX Public RESTからUSD/JPYを15秒ごと、mempool.spaceからBTC推奨手数料（hourFee）を10分ごと、Ethereum Public RPCからガス価格（gwei）を30秒ごとに取得して表示します。LDN/NYCのマーケット時刻と連動したUI、チラつきの少ない右寄せ描画、障害時のフォールバック（ETH RPC）を実装。
