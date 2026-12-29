# CrewLink 777 副駕工作台

The browser station is a separate download. Open CrewLink777-FO.html locally, keep access private and start with input locked. It uses one aircraft and does not give the FO flight controls. The code uses the MIT license. The photographs retain their original licenses and credits below.

**v1.1-alpha.2 · XP12 · FlightFactor 777 v2 B772 / B77W**

機長用一架 FF 777 飛行。副駕透過瀏覽器查看同一架飛機的原廠畫面，經同意後操作右 CDU。這架飛機裡仍有原廠設計的兩部 FMC、三台 CDU。兩人不必在兩台模擬器之間搬運計算狀態。左、右 CDU 可以各自翻頁，按到同一台 CDU 時會共用那台的頁面。[FlightFactor 產品說明](https://www.flightfactor.aero/upgrades/777/generated/FlightFactor%20777-%28200ER%29%28200LR%29%28300ER%29%28EE%29.html) 與機模的 `docs/remote instrumentation manual.pdf` 第 3–4 頁列出了相關設備和連接方式。

這個模式只提供遠端儀表。飛行操縱、飛行模型、自動駕駛、故障和航路計算留在機長的 FF。工作台不提供獨立 3D 駕駛艙、駕駛盤、油門、PTT 或 xPilot。若兩人各自開 FF，工作台也不會把計算寫入第二架飛機。請先在地面離線試用，兩人依各自適用的原廠授權使用。不要分享帳號、金鑰或序號。

## 第一次連線

1. 機長在 XP12 載入同一架要飛的 772 或 77W，停妥並讓儀表通電。副駕端只需 `CrewLink777-FO.html`。這個模式不需要安裝或更新 CrewLink 插件，也不用建立配對邀請。不要同時用 CrewLink 共用鍵盤操作同一台 CDU。
2. 機長在 Mac 執行 `FO-Address-Mac.command`。這個選用工具用於本機 Steam 版 XP12 的 FF 777 Ultimate。選同一 Wi-Fi 的網址，或跨地區時選已授權的 Tailscale 網址。只私下傳給可信任的副駕。若系統阻止腳本或未安裝 Python 3，請直接用下一段的手動方法。
3. 副駕把 HTML 存在本機，以新版 Chrome 或 Edge 打開，貼上收到的右 CDU 網址，按「開啟副駕工作台」。不要用聊天軟體內的預覽。工作台首次開啟僅供檢視。若瀏覽器要求本機網路授權，先核對連線目標和檔案來源。
4. 連線前可先選版面。桌面預設選「飛行儀表」，顯示副駕內側、外側顯示器和右 CDU。「雙螢幕」顯示上中央儀表及右 CDU。「單一儀表」只開右 CDU。先由機長用原生右 CDU 在 LEGS 和 PROG 之間切換，兩人核對頁碼與欄位。左 CDU 可停在另一頁。小螢幕可用單一儀表模式，減少連線與負擔。
5. 機長同意後，副駕只解鎖右 CDU，試按一次 PROG，機長核對右 CDU 變化。操作直接交給原廠儀表處理，**包含 EXEC、刪除和航路變更**。工作台沒有 v0.16 共用鍵盤的按鍵過濾與確認機制。建議由機長負責最後的 EXEC。沒有反應時先鎖定、核對，不要連按。
6. 下拉選單可換成左、中 CDU、其他顯示器或 EFB。支援全螢幕的瀏覽器可以使用上方的放大按鈕。工作台切換全螢幕時會先鎖定。橙色外框及「立即鎖定」代表該畫面已開放輸入。同時最多打開三塊，工作台內最多解鎖一塊。切換版面、重載、切到背景或瀏覽器回報離線時會重新鎖定。切換版面時，工作台會優先保留仍顯示的右 CDU 連線，關閉不再顯示的儀表。若資料凍結，瀏覽器可能仍顯示在線，請手動按「全部鎖定」再核對。
7. 飛完按「結束」，另行關閉獨立打開的原廠分頁。若有臨時分享的 VPN 裝置存取權，使用後請另行撤銷。

## 哪些操作要在駕駛艙做

| 目的 | FF 777 v2 的操作方式 |
|---|---|
| 查看航路和預計抵達時間 | 用 CDU 的 LEGS 查看航段，PROG 看進度。左右 CDU 可以各自翻頁。 |
| 修改航段 | 用 CDU 的鍵盤和螢幕兩側選行鍵。若產生待執行修改，先核對航路與選項，再由約定的人按 EXEC。一般翻頁不需要按 EXEC。 |
| 看姿態、速度、高度和模式 | 看 PFD。調整選定速度、航向、高度時使用駕駛艙 MCP 面板。 |
| 切換航圖顯示方式和距離 | 看 ND，使用對應座位的 EFIS 控制面板選擇模式與範圍。 |
| 操作電子飛行包 | 工作台切換至對應 EFB，在原廠頁面操作。請勿在共用畫面輸入密碼。 |

工作台的「解鎖操作」控制滑鼠能否送進原廠網頁。它不會把 PFD 或 ND 改成觸控飛行面板，也沒有新增遠端 MCP 或 EFIS 旋鈕。只有一台模擬器時，這些旋鈕由機長端在 3D 駕駛艙操作。詳見隨機模附帶的 `docs/cockpit.pdf` 第 15–17、22、28、31–32、63–65 頁，以及 `docs/remote instrumentation manual.pdf` 第 3–4 頁。

## 照片和說明

在連線頁按右下方的縮圖，可切換三張真實的 777 照片。相機按鈕可查看作者及授權。右上角的問號提供連線說明。時鐘顯示電腦的 UTC 時間，與模擬器設定無關。請把 HTML 檔案儲存在本機後使用。照片和圖示已嵌入，開啟連線頁不會要求伺服器下載圖片。

## 網路與手動輸入

副駕可以直接填機長的私網 IPv4 及機模的 **WEB INSTRUMENTS PORT** 起始埠。也可以貼完整右 CDU 網址，例如 `http://192.168.1.20:18388/`。這是示例，請換成機長實際位址。左、中、右 CDU 原廠網址沒有名稱，只靠連接埠區別。貼沒有路徑的網址時，工作台一律當作右 CDU 反推起始埠。請勿貼入左或中央 CDU 網址。

| 原廠裝置 | 起始埠偏移 | 預設 TCP |
|---|---|---|
| 左 CDU | 0 | 18387 |
| 右 CDU | +1 | 18388 |
| 中央 CDU | +2 | 18389 |
| 左右 EFB 和六塊顯示器 | +3 | 18390 |

- 同區網請使用機長的實際私網 IPv4。若訪客 Wi-Fi 隔離裝置，兩台電腦可能無法互通。127.0.0.1 只適合機長本機自測。
- 遠端請使用兩端可互通的私人加密 VPN。Tailscale 只需要有權存取機長裝置及所選儀表的 TCP 連接埠。原廠服務不經 CrewLink 的 49777 連線。預設三塊儀表使用 18388 和 18390。Mac 機長的 userspace Tailscale 可接收入站轉送，Windows 副駕瀏覽器仍需能直接到達機長的 Tailscale IPv4。這與兩人連到同一家商用 VPN 或同一個出口節點不同。[Tailscale 的 userspace 說明](https://tailscale.com/docs/reference/faq/other-vpns)
- 若空白，先在單一儀表模式確認右 CDU。再確認對端位址、起始埠、機模是否載入、私網存取權和瀏覽器權限。若瀏覽器無法嵌入，與機長確認後可按「原廠分頁」單獨開啟。請勿關閉系統安全保護或把 FF 連接埠轉發至公網。
- 原廠服務使用 HTTP。請只在可信網路或私有 VPN 使用。知道網址且有網路存取權的人可能可以直接控制原廠頁面。「僅檢視」是工作台的防誤觸功能，無法限制直接存取原廠服務。工作台的鎖定、結束及 CrewLink 的斷線都無法撤銷別人已取得的網址或關閉原廠伺服器。請勿輸入帳密或開啟含私人資料的頁面。
- 工作台不設遙測、不保存連線歷史，不讀取飛行資料來轉寫另一架飛機。瀏覽器會直接向所選的 FF 網頁請求內容並建立原廠連線。瀏覽器本身可能保存快取、分頁歷史。Mac 工具只讀取指定機模的起始埠、一般網卡的私網位址和已設定的本機 Tailscale 服務狀態，輸出的網址可能留在終端機畫面中。它不改網路或啟動服務。

## 照片署名

照片來自 Wikimedia Commons。工作台使用其 1920 像素版本，以 CSS 按視窗裁切和疊加漸層。原圖及其顯示調整沿用各自授權。授權範圍僅限對應照片。

- Simply Aviation 拍攝 [Aeroflot Boeing 777-300ER at Moscow Sheremtyevo Airport during sunset](https://commons.wikimedia.org/wiki/File:Aeroflot_Boeing_777-300ER_at_Moscow_Sheremtyevo_Airport_during_sunset.jpg)，[CC BY 2.0](https://creativecommons.org/licenses/by/2.0/)。
- Artem Katranzhi 拍攝 [Domodedovo IMG 2571](https://commons.wikimedia.org/wiki/File:Domodedovo_IMG_2571_%288062177133%29.jpg)，[CC BY-SA 2.0](https://creativecommons.org/licenses/by-sa/2.0/)。
- Bahnfrend 拍攝 [Cathay Pacific Boeing 777 B-KQV Perth 2024 (01)](https://commons.wikimedia.org/wiki/File:Cathay_Pacific_Boeing_777_B-KQV_Perth_2024_%2801%29.jpg)，[CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)。

## 驗證範圍

1.1-alpha.2 版使用 Chrome 和合成儀表畫面，測試三種起始版面、鎖定、切換、切斷連線及手機與電腦的排版。範例截圖中的航路與儀表數值專供展示，工作台連線後顯示的是 FF 原廠網頁。

### 1.0 版連線測試紀錄

本機已啟動的 XP12 FF 777 上，11 個裝置網頁都收到 HTTP 200。Chrome 透過機長 Mac 自己的區網位址載入預設三塊儀表，三條原廠連線都有接收資料，結束後由模擬器端確認連線已關閉。再透過同機已設定的 Tailscale userspace 節點測試，三塊原廠儀表都有收到資料，按「結束」兩秒後模擬器端的這三條連線歸零。測試期間沒有對實際 FF 按鍵。點擊鎖、切換與鍵盤測試使用合成頁面。仍待兩台實體電腦驗證跨區延遲、Windows 瀏覽器相容性與原廠按鍵結果。
