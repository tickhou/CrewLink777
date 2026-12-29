"""Write one offline guide with the images rendered by tools/preview.sh."""
from base64 import b64encode
from pathlib import Path

out = Path(__file__).resolve().parents[1] / "dist"
guide = out / "CrewLink777-QuickStart.html"
sections = [
    ("pair", "配對", "機長發邀請，副駕加入", "connection",
     """<p>兩人用相同版本的 CrewLink 和同款、同版機模，停在同一機位，拉好停車煞車。先讓 xPilot 離線，解除暫停，保持正常模擬速度。</p>
<p>打開 <b>Plugins → CrewLink 777 → Open crew panel</b>，核對上方的機型和版本，再確認兩邊的裝載相同。</p>
<ol><li><b>機長</b>選 Captain，點位址切換到副駕能連入的區網或 VPN 位址。按 <b>Host &amp; copy invite</b>，私下傳送整段邀請。這會替換剪貼簿內容。</li>
<li><b>副駕</b>複製完整邀請，選 First Officer，按 <b>Join from clipboard</b>。邀請有效五分鐘，連上後兩人都清除剪貼簿中的邀請。</li></ol>
<p>同一個 Wi-Fi 通常可直接選機長的區網 IP。異地可看<a href="#tail">Tailscale 聯機圖解</a>。</p>
<p>載入其他飛機時，先看機型旁是否出現 <a href="#generic">Generic 和引擎數量</a>。配對步驟相同。</p>
<details><summary>第一次安裝</summary>
<p>關閉 X-Plane，解壓縮後把整個 <b>CrewLink777</b> 資料夾放入 <code>Resources/plugins/</code>。保留套件內的 mac_x64 或 win_x64 子資料夾。Mac 版為本機簽章，尚未經 Apple 公證。</p>
<p>兩人各自使用已授權的機體。建議兩端都用 XP12。77W 需要 XP12，772 也可用相容的 XP11.50 以上版本。先核對機體狀態、裝載和操縱裝置。</p></details>
<details><summary>配對失敗或導航資料不同</summary>
<p>看到 <b>Match FF</b> 時，local 是本機版本，peer 是對方版本。先對齊機型和版本，再產生新邀請。FF 配對會核對兩端的機模導航庫和模擬器 AIRAC。同版 XP 還會核對原生導航檔和 CIFP 進離場程序。兩端各自更新後重開模擬器再配對，插件不會替另一人安裝導航資料。</p>
<p>若重新整理後顯示 <b>Select a new address</b>，請重選位址。異地需要彼此可互通的私網 VPN，共用同一出口無法保證互通。若被防火牆攔截，僅允許對方的私網 IP 連入 TCP 49777，無須公開轉發連接埠。</p></details>"""),
    ("crew", "飛行", "連上後，直接在 3D 駕駛艙操作", "0",
     """<p>配對成功後面板會自動收起。飛 FF 777 時，機長用左側 CDU，副駕用右側 CDU，各自選頁。副駕操作 CDU 不用接管飛機。</p>
<p>初次連線可試一個燈光開關，確認雙方看見相同變化。兩邊航電仍會各自計算，起飛前請一起核對航路、配載和儀表。</p>
<p>需要交接時，點提示列或選 <b>Plugins → CrewLink 777 → Open crew panel</b>。首頁會顯示誰在飛。</p>
<ol><li><b>交給副駕</b>　副駕按 <b>Request control</b>。兩人對齊操縱裝置並口頭確認，機長在 12 秒內按 <b>Give FO control</b>。等首頁確認交接，再看駕駛盤是否跟隨。</li>
<li><b>交回機長</b>　副駕按 <b>Return to CAPT</b>。機長也可直接按 <b>Take control</b> 收回操縱。</li></ol>
<p><b>Seat view</b> 切到自己的座位。<b>Back to cockpit</b> 隱藏面板並保持連線。要結束共享才按 <b>Disconnect</b>。</p>
<aside>提示列平常自動隱藏，近期操作、交接、警告或邀請會讓它暫時出現。點提示列回首頁。出現 <b>Review</b> 時，按下只會打開對應工具供你核對，接收、儲存或授權都要另行確認。</aside>
<details><summary>快速鍵和視窗操作</summary>
<p>在 X-Plane 按鍵設定搜尋 CrewLink 777，可另綁 <b>Captain take control</b> 及 <b>Disconnect and resume local control</b>。拖曳上方空白處可移動視窗，紅色按鈕隱藏面板，黃色縮到提示列，綠色將視窗置中。</p></details>
<p>想查看操作紀錄、排查差異或練習故障，請看<a href="#tools">更多工具</a>。</p>"""),
    ("tools", "更多工具", "需要核對時，再打開 Tools", "tools",
     """<p>在首頁按 <b>Tools</b>，也可以在連線後選 <b>Plugins → CrewLink 777 → Tools</b>。從工具按 <b>Home</b> 回首頁。下方圖解中的工具名稱都從這裡找，實際選項依機型顯示。</p>
<p><b>Activity</b> 可看近期操作和對方的操縱輸入。想讓提示列常駐，可在這裡開啟 <b>Pin activity strip</b>，或在插件選單選 <b>Toggle activity strip</b>。</p>
<p><b>Weight &amp; fuel</b> 可比對兩端裝載。停穩拉煞車、拖車脫離且載位相容時，可把機長的配載、油量及零油重心傳到副駕。%MAC 只核對。斷線不會復原已完成的裝載。要看哪些按鍵有回讀，打開 <b>Shared controls</b>。</p>"""),
    ("generic", "其他 XP12 飛機", "看見 Generic 就能照常配對", "generic-axes",
     """<p>在兩台 XP12 載入同款同版的陸上固定翼。符合專用設定時會直接使用，其他相容飛機會顯示 <b>Generic</b> 和引擎數量。換機後重新發邀請。無須額外下載設定檔。</p>
<p>支援一至四發。圖中是四發 B742 的模擬資料。副駕接手後，機長可以在 <b>Tools → Activity</b> 分別看四支油門。只有操縱的一方會傳送飛行軸給對方跟隨。</p>
<p>配對前對齊襟翼、無線電、應答機及燈光。雙方要有相同的飛機定義、XP 導航庫和 CIFP。機模自帶的 FMS 資料仍需自行檢查。</p>
<aside>地面試一個燈光開關和一格航向。<b>Tools → Shared controls</b> 顯示共同介面，機模也可能忽略標準指令。起落架、自訂按鈕、FMC、EFB 和機模專用故障需各自確認。</aside>"""),
    ("tail", "異地聯機", "保留 Mac 現有的 Tailscale 代理", "tail",
     """<p>同一個家庭區網請直接選區網地址。本頁適用於已經配置 CrewLink 本地設定的 Mac 使用者。Windows 和具有一般 VPN 網卡的電腦仍直接選 Tailscale 的 IPv4。</p>
<ol><li>使用各自帳號。雙方已在同一個可互通的 Tailscale 網路時不用再分享裝置。跨帳號可由機長分享自己的飛行電腦給副駕，先將對方權限限制在這台電腦的 TCP 49777。無需提供出口節點權限。</li>
<li>Mac 當機長時，點 <b>Plugins → CrewLink 777 → Host via Tailscale</b>。或在 Captain 面板點 <b>Refresh</b>，切換位址到左側標示 <b>Tailscale</b>，再按 <b>Host &amp; copy invite</b>。圖中 IP 是範例。</li>
<li>將整段 CrewLink 邀請私發給副駕。副駕複製後選 <b>First Officer → Join from clipboard</b>。若 Mac 為副駕，Windows 機長需讓 Mac 可連入，Mac 會自動選用本機 Tailscale 代理。</li></ol>
<aside>若顯示 Tailscale unavailable，先核對本機服務是否在線再按 Refresh。不要改動其他 VPN 的出口或轉發公網埠。裝置共享與駕駛艙配對分開管理，Disconnect 不會撤銷 Tailscale 權限。首次配對請保持 xPilot 離線。</aside>"""),
    ("parking", "進機位與廊橋", "先看停機引導，再接廊橋", "jetways",
     """<p>兩人在 XP12 使用相容的機場景物和 openSAM。進機位時保持 BEACON 開啟。支援的機位會有引導屏或地勤指揮員。在地面測試可按 <b>Find DGS here</b> 啟動本機搜尋。看到 STOP 就停，TOO FAR 表示已過線。停妥後拉停車煞車。</p>
<ol><li>雙方停妥，xPilot 離線，關車、關 BEACON 並撤走客梯。等兩邊引擎 N1 低於 5%。</li>
<li>兩人開 <b>Ground ops → Jetways → Link openSAM jetways</b>，兩邊 Ready 後由機長按 <b>Dock / CAPT</b>。想自動靠接時，兩人都開 <b>Auto dock once</b>，就緒維持兩秒後嘗試一次。</li>
<li>查看兩邊是否 Docked，核對實際艙門和廊橋。出發前機長按 <b>Undock / CAPT</b>，確認兩側已撤離再推車。</li></ol>
<aside>自動選橋和自動靠接是兩個動作。機場設備與可用機位取決於各自安裝的景物。停機引導不會替你煞車。</aside>"""),
    ("animation", "地勤動畫", "分開核對實際作業與外觀", "ramp",
     """<p><b>Ground ops → Animation</b> 對照雙方可讀的艙門、客梯和服務設備位置。用下方按鈕翻頁。未取得讀數時，先到兩邊機外目視確認。</p>
<p>停穩拉煞車、xPilot 離線，兩人都開 <b>FO visuals</b> 後，副駕可跟隨機長端最多 31 個可寫的地勤動畫，包括客梯、升降台和輸送帶。畫面仍列出 FF 真實回讀，以便看出差異。</p>
<aside>動畫無法代替裝卸、加油或接通電源。FF 沒有開放寫入的項目只供核對。推車前在兩台機上分別確認服務已結束，關門、移開輪擋及外電。</aside>"""),
    ("pushback", "推車", "機長規劃一次，副駕跟隨", "pushback",
     """<ol><li>兩台都裝相同版本的 BetterPushback 和相符的標準拖車設定。不要同時啟動 FF 拖車。先拉煞車，確認兩邊廊橋已撤離、服務結束，xPilot 離線，機長持有操縱權。</li>
<li>兩人在 <b>Ground ops → Pushback</b> 開啟 <b>Link BetterPushback</b>。等副駕欄顯示 <b>Ready</b>。只有機長使用 BetterPushback 規劃、啟動和結束。副駕不要再啟動一遍。</li>
<li>對照兩邊拖車與停車煞車，按拖車指示操作。等兩邊都脫離再交接。若顯示 View only，請核對版本、拖車庫和可用介面。</li></ol>
<p>要試外電和輪擋，雙方先開 <b>GPU and chock changes</b>。試艙門時先關閉推車連動、停穩關車，兩邊 N1 低於 5%，廊橋停止移動。雙方開 <b>XP door changes / CAPT to FO</b>。機長一次只動一扇門，副駕核對 XP 開關及 FF 實際門位。連線時的既有門位不會重播。</p>
<aside>以上為離線測試功能。連線中斷或狀態不符時，請各自核對拖車是否已安全退出。</aside>"""),
    ("systems", "頂板與系統", "看開關位置，也看系統回應", "systems",
     """<p>在 3D 駕駛艙操作有支援的電氣、液壓、燃油及空調開關。在 <b>Ground ops → Systems</b> 對照兩端的頂板指示及可讀損傷。首次練習，先操作一個開關，確認雙方指示再繼續。</p>
<p>若要聯動有保護蓋的開關，雙方先停穩拉煞車、xPilot 離線，關閉推車連動，在同頁開啟 <b>Guarded inputs</b>。先打開保護蓋，確認兩邊都顯示打開後再動開關。最多探測 13 組。另一端若沒跟上，先核對蓋子和開關，避免重複操作。</p>
<aside>兩套 FF 獨立計算故障與系統反應。看到把手移動仍應檢查 EICAS 和相關系統。</aside>"""),
    ("gauges", "儀表核對", "找出持續不同的讀數", "gauges",
     """<p>開 <b>Ground ops → Gauges</b>，左欄是項目，兩個數值分別來自機長與副駕。按 <b>Next</b>、<b>Previous</b> 查閱 16 頁的電氣、液壓、燃油、增壓、引擎和自動駕駛等資料。</p>
<p>兩邊都有讀數，差距超出該項容許值並持續兩秒後才會標黃。按右下角差異數可跳到有差異的頁面。遇到問題可在 <b>Bug log</b> 做標記。</p>
<aside>最多對照 96 個 X-Plane 指示。缺少資料時顯示 --。本頁只讀，FF 自己的儀表和 EICAS 仍需核對。</aside>"""),
    ("breakers", "斷路器", "先確認誰要操作", "8",
     """<p><b>Breakers</b> 預設只核對。斷路器會切斷設備電源，平時飛行建議保持關閉。</p>
<ol><li>離線練習時，兩人先停穩，拉煞車，確認選對同一個斷路器。兩邊開 <b>FF breaker pulls</b> 後，機長可拉出一個，等副駕核對位置和系統反應。</li>
<li>需要反向操作時，兩人再開 <b>Also follow FO pulls on CAPT</b>。副駕才能讓機長端跟隨新拉出的單個斷路器。每次只讓一人操作。</li>
<li>排除原因後，原操作者先復位。跟隨端核對名稱再按 <b>Confirm CAPT reset</b> 或 <b>Confirm FO reset</b>。只適用本次成功跟隨的項目。</li></ol>
<aside>沒有可用指令或可寫位置時只能核對。沒有自動復位，失敗時不會自動重試。</aside>"""),
    ("efb", "EFB 按鍵", "確認同一頁後再聯動", "efb",
     """<p>兩台停穩，拉煞車，xPilot 離線並關閉推車連動。在 <b>Ground ops → EFB</b> 兩邊開啟 <b>EFB navigation keys</b>。先在對應一側試一次上下翻頁。</p>
<p>需要選行鍵、ENT、XFR 或電源鍵時，先核對畫面和選項，再由雙方開 <b>Line keys, ENT, XFR and power</b>。每端授權 60 秒，任一端逾時便停止進階按鍵聯動。雙方都可提前關閉。</p>
<aside>按鍵可能確認操作。請避開帳戶、登入和個人資料頁面。3D 駕駛艙內的 EFB 觸控座標無法直接讀取。要跟隨觸控操作，請看<a href="#touch">瀏覽器觸控圖解</a>。</aside>"""),
    ("touch", "EFB 觸控", "雙方各開本機的同一側 EFB", "efb-touch",
     """<p><b>實驗功能，預設關閉。</b> 兩台均需 XP12.1.1 以上、本機 FF 遠端儀表和 X-Plane 本機 API。已在模擬頁面測過，實機能否接收操作仍要核對。日常用 3D 按鍵可以跳過本節。</p>
<ol><li>若決定測試，兩人在 Chrome 或 Edge 的擴充功能頁開啟開發人員模式，按「載入未封裝項目」，選解壓後的 <code>efb-touch</code> 資料夾。擴充功能需要本機 127.0.0.1 網站權限。不要把此資料夾放入 XP 插件目錄。</li>
<li>兩機停穩、拉煞車、xPilot 離線並關閉推車連動。在 <b>Ground ops → EFB → EFB touch link</b> 各按一次 <b>Copy local left EFB</b>，在自己的瀏覽器貼上。也可都選右側。不要互傳本機網址。</li>
<li>兩人確認同一頁，各按 <b>Arm for 60 seconds</b>，再按網頁右上角的「已对好页面，开启联动」。看到兩端就緒後輪流在畫面中央測試無害的翻頁。點一下便停手核對。</li>
<li>ACK 只代表瀏覽器已派發事件。實際畫面有差異要立即停止，請勿重按。隱藏頁面會停止本頁操作，插件內按 <b>Stop touch link</b> 可解除本端授權。不要在登入、付款、故障、配載或刪除頁使用。</li></ol>
<aside>兩端更新擴充套件後，在單一可見畫布或圖片上試點按及三秒內的拖曳，最多兩個轉折點。無法自動核對頁面，不支援多點觸控、鍵盤或長按。若服務不可用，保留現有網路保護設定，改用機模原有按鍵。</aside>"""),
    ("devices", "共用螢幕", "用瀏覽器操作機長端的 FF 儀表", "devices",
     """<ol><li>在可信任的區域網路或加密 VPN 中，雙方停穩拉煞車、xPilot 離線。機長於 <b>Ground ops → EFB</b> 開啟 <b>Share CAPT instrument links</b>。</li>
<li>副駕按 <b>Copy left EFB</b>、<b>Copy right EFB</b>，或在 <b>All devices</b> 選一個 EFB、CDU 或顯示器。把複製的網址貼進瀏覽器。需要機長端 FF 的遠端儀表服務可用。</li>
<li>瀏覽器操作的是機長端同一台裝置。兩人輪流操作，同時核對副駕自己的機模。用完關閉瀏覽器分頁，機長關閉分享。</li></ol>
<aside>FF 使用 HTTP，這段連線在 CrewLink 的加密通道以外。不要把埠轉發至公網或在共用螢幕輸入密碼。關閉分享只停止提供網址，無法撤回已複製的網址或中斷既有網頁連線。</aside>"""),
    ("bugs", "記錄問題", "遇到 Bug 時，按一次標記", "bugs",
     """<ol><li>連線後，兩端可從 <b>Tools → Bug log</b> 或插件選單的 <b>Bug recorder</b> 進入，按 <b>Start local log</b>。各自啟用，預設關閉。</li>
<li>遇到問題，按插件選單的 <b>Mark bug now</b>。可在 X-Plane 鍵盤或搖桿設定搜尋同名指令自行綁定。標記後再保留約 20 秒，若斷線則會自動收尾。</li>
<li>按 <b>Stop and save</b>，在 <code>Output/CrewLink777</code> 找到新產生的 <b>.log</b>。打開包裡的 <b>CrewLink777-BugReport.html</b>，同時選取一份或兩份日誌，跳到對應標記。查看器在本機運行。</li>
<li>選擇「导出所选时段」就能保存標記前後各 20 秒的文字報告。先確認內容，再附上當時誰按了什麼、預期反應與實際結果，方便重現問題。</li></ol>
<aside>不會自動上傳。檔案含時間、機型、版本、按鍵類別、連線與差異等診斷資料。沒有錄音、畫面、座標、呼號或逐字 CDU 輸入。硬性中止可能使最後幾筆資料缺失。</aside>"""),
    ("ap", "自動駕駛", "先對照兩端的 MCP 與 FMA", "1",
     """<p>正常使用時，兩人可直接操作已支援的 MCP 旋鈕及按鍵。打開 <b>Autopilot → Targets</b> 並排看航向、高度、速度及垂直速度。<b>Modes &amp; lamps</b> 會列出可讀的模擬器狀態碼和 FF 指示燈。橙色代表差異，雙橫線代表缺少資料。</p>
<p>新增 12 個 XP 飛行指引、推力、目標及伺服指示。FPA 需兩邊模式和單位相符，可用實際旋鈕或機長手動匹配。每格等候回讀。自動校正不處理 FPA。</p>
<p>若數值不同，先停手，確認兩邊單位、航路與模式一致。機長可按一次 <b>Match targets / CAPT</b>。看見 <b>MCP DISAGREE</b> 時要核對 PFD 頂端的 FMA，避免重複按會切換狀態的按鈕。</p>
<p><b>Auto align</b> 預設關閉。若要離線測試，兩台都停穩、拉煞車、斷開 xPilot，兩人各自打開。Waiting 表示仍等待對方。機長操縱期間，符合條件的穩定小偏差會嘗試校正一次。副駕接手時暫停自動校正。</p>
<aside>Targets 的 Match 只表示可讀目標相符。FF 內部模式、飛行指引與航路仍由兩台各自運算。插件不會自行接通 AP、LNAV 或 VNAV。</aside>"""),
    ("shared-fmc", "共用機長 FMC", "副駕直接操作機長端的 CDU", "shared-fmc",
     """<p>這個模式用機長電腦上的 FF 處理兩人的輸入。舉例來說，機長自己看左側 LEGS，副駕透過插件操作機長的右側 CDU。兩人見到的右側預測都來自機長那架飛機。</p>
<ol><li>兩端用相同版本的 CrewLink、XP12 和同型同版的 FF 777。先斷開 xPilot、停妥拉煞車，停用推車聯動，由機長操縱。</li>
<li>機長在右側 CDU 開 LEGS 或 PROG。兩人各自開 <b>Tools → CDU → Live FMC results</b>，選 <b>CDU R</b>。上圖示範選左側。選完先確認兩邊都收到畫面。</li>
<li>機長按 <b>Allow FO keys / CAPT flies</b>，副駕按 <b>Use CAPT FMC / CAPT flies</b>。副駕等按鍵亮起，在 <b>NAV</b> 按一次 PROG，機長確認右側 CDU 有反應、左側仍是 LEGS。</li>
<li>副駕使用這個共用鍵盤。<b>123</b> 和 <b>ABC</b> 切換數字、字母。每次等機長端回覆再按下一鍵。副駕本機 3D CDU 仍是自己的飛機。機長負責讀回輸入列、檢查航路與按 EXEC。若看不到支援的頁面，請機長先在原生 CDU 切回 LEGS。</li>
<li><b>End shared keys</b> 回到只讀。<b>Stop</b> 同時結束畫面共享。收起面板仍然共用。交接前先結束共用鍵盤，再核對兩架的生效航路、模式及高度限制。</li></ol>
<aside>只供離線練習。機長的飛行狀態帶動副駕的飛機，副駕本機的 FMC、飛行指引與自動駕駛仍獨立。機長切頁、隱藏輸入改變或連線不穩時，按鍵可能被擋下。先核對機長畫面再決定要不要重按。不要在共用鍵盤輸入密碼。</aside>"""),
    ("live-results", "FMC 即時結果", "副駕看機長的預測，保留自己的 CDU 頁面", "live-results",
     """<ol><li>兩人都用 XP12 和同型同版的 FF 777。開 <b>Tools → CDU → Live FMC results</b>，各自選同一台 CDU。L 是左、R 是右、C 是中央。選擇只影響分享來源。</li>
<li>機長在選中的實體 CDU 開 PROG、LEGS 或 PERF INIT。副駕在插件看機長的數值。雙方同一部 CDU 標題相同時，橙色短線指出內文不同的行。圖中目的地剩油和副駕本機不同。</li>
<li>按 <b>Back</b> 保持共享。要結束，從 CDU 頁底部的藍色按鈕返回，按 <b>Stop</b>。暫停、斷線或連線失效後要重選。</li></ol>
<aside>本節為只讀模式。另行開啟<a href="#shared-fmc">共用機長 FMC</a>後，副駕可用插件按鍵。航路、預計抵達時間和油量可傳給對方。此畫面省略輸入列及未識別的頁面。兩台飛機的導引和預測依舊各自運算。舊有的 CDU 按鍵聯動仍會傳按鍵。</aside>"""),
    ("route-coverage", "CDU 分頁", "機長看 LEGS，副駕可看另一頁", "route-coverage",
     """<p>兩邊載入相同的 SimBrief 計畫。聯機不需要重排班表，也不會改動起飛時間。要在 <b>CDU → Route coverage</b> 比對，請輪流在兩架飛機的對應 CDU 翻閱同一組 RTE 或 LEGS 的各頁。每頁停一下，核對顯示的覆蓋頁數。</p>
<p>左、右、中各自比對。只比對可讀且已看過的頁面，超過 120 秒需重新檢視。執行航路變更後重新核對。若只顯示 fixes agree，尚未確認限制條件。</p>
<aside>XP FMS 欄來自 X-Plane 自己的計畫，可能為空或與 FF 不同。仍要核對 FF 的生效航段、進離場、速度與高度限制。</aside>"""),
    ("share", "機長分享", "兩邊先各存一份 CLCHECK", "checkpoint",
     """<p>在地面試用 FF 的原生存檔。先用相同的 XP 主版本、FF 版本、型號、引擎、油箱和導航資料。確認位置、重量與選裝一致。雙方停穩、拉煞車、保持正常模擬速度，xPilot 離線。</p>
<ol><li>先保留原有進度，確認沒有重要情境使用 <b>CLCHECK</b> 或 <b>CLCREW</b>。兩人各自在 FF EFB 的 <b>SIMULATION → SITUATIONS</b> 新存一份 <b>CLCHECK</b>。</li>
<li>配對後，五分鐘內開 <b>Tools → FF situations → Shared state</b>。只需核對時，雙方在相隔 30 秒內按 <b>Check saved FMC</b>。分享時選 <b>FMC</b>、<b>AFDS, systems, faults</b> 或 <b>All three</b>。XP12 選 <b>Faults only</b> 可保留副駕配載及航路，只帶入故障和倒數。</li>
<li>機長按 <b>Offer selected state</b>，等副駕同意。首次演練請使用無故障情境。</li></ol>
<aside>僅限信任的夥伴。原生檔案可能含航班、位置和航路。載入後可能改變油量、系統狀態並觸發故障。此功能仍待兩套 FF 實測。</aside>"""),
    ("receive", "副駕核對", "先看差異，再決定是否另存", "fo-checkpoint",
     """<ol><li>副駕打開 <b>Tools → FF situations → Shared state</b>，於 60 秒內按 <b>Receive into memory</b>。接收完成後，90 秒內先按 <b>Review with CLCHECK</b>，核對範圍、差異和故障數，再按 <b>Save new CLCREW</b>。若收到意料外的故障，按 <b>Cancel</b>。已有同名情境時停止，插件不會覆蓋。</li>
<li>等副駕確認另存成功。兩人先 <b>Disconnect</b>，再到 FF 的 <b>SIMULATION → SITUATIONS</b>，約好同時手動載入。機長選 <b>CLCHECK</b>，副駕選 <b>CLCREW</b>。若 FF 看不到情境或拒絕載入，請停止並保留原檔。</li>
<li>比較位置、油量、LEGS、FMA、EICAS 和 <b>FAILED ONLY</b>，一致才重新配對。若結果異常，保持斷線，還原各自的原始情境。</li></ol>
<aside>兩台 FMC 會繼續各自計算。可讀畫面的資料不符或缺失時，插件會攔下對方的 EXEC。先核對兩端實際航路和已執行的一側，再決定下一步。</aside>"""),
    ("review", "讀懂差異", "只核對存檔時，看到結果即可取消", "fo-review",
     """<p>圖中示例表示 <b>FMC differs</b>，兩份 FMC 存檔內容不同。<b>AFDS matches</b> 表示存下來的飛行指引與自動駕駛檔案相符。<b>0 nonzero fault codes</b> 表示機長存檔的故障碼全部為零。</p>
<p>下方 <b>Differences</b> 顯示有多少筆內容不同。此例有 4 個系統數值不同，6 個倒數不同，故障碼沒有差異。兩台電腦的存檔時間差也可能讓倒數不同。</p>
<p>載入後要驗證時，先額外保留各自的原始情境。兩人同一時間再存測試用的 CLCHECK，重做提議、接收和核對。只想看結果就按 <b>Cancel</b>，無須另存。既有 CLCREW 可保留。</p>
<aside>核對結果只對應當次存檔。FF 會繼續計算，實際飛行模式與未來的故障時機仍要另外確認。</aside>"""),
    ("engine", "發動機聯動", "讓副駕跟隨機長的發動機故障", "engine",
     """<p>兩端使用同版 CrewLink 和同型、同版的 XP12 FF 777 v2。先斷開 xPilot，結束推車並關閉推車聯動，停穩、拉好停車煞車。以下兩種方式可以一起用。</p>
<p><b>突發故障</b>　兩人都開啟 <b>Tools → Engine link → Engine follow / CAPT to FO</b>。看到 <b>On</b> 才算就緒。只練發動機時，通用 XP failures 可以保持關閉。機長出現受支援的新故障後，副駕會先等待本機反應，必要時才嘗試寫入同側 XP 故障。開啟前已存在的故障不會補發。</p>
<p><b>指定 FF 演練</b>　若想兩套 FF 用同一項故障和倒數，請先完成以下步驟，再開啟上述聯動。</p>
<ol><li>雙方在 FF Situations 各存一份新的無故障 <code>CLCHECK</code>。需要保留的舊進度請先用別的名稱備份。</li>
<li>五分鐘內，機長在 <b>Engine link</b> 選左右、故障和分鐘，按 <b>Offer exercise with CAPT timers</b>。其他故障倒數也會採用機長的值。</li>
<li>核對機側、故障名稱、分鐘。兩人都在 90 秒內按 <b>Save new CLENGINE</b>。若已有同名副本，請保留或先另行備份。兩人確認存好後中斷 CrewLink，同時在各自的 FF 載入 <code>CLENGINE</code>，再配對並開啟聯動。</li></ol>
<aside>兩台的 FF 各自計時，實際時間可能不同。XP linked 表示副駕的 XP 故障碼已回讀。請再核對 EICAS 和 FF 的 FAILED ONLY，特別是只能判斷失去動力的情況。尚未在兩套執行中的 FF 驗證。只供離線練習。</aside>"""),
    ("indications", "故障監看", "先看哪一邊的指示改變了", "ff-indications",
     """<p><b>FF situations → Live indications</b> 顯示雙方可讀的損傷、警示燈與斷路器。持續差異會標示出來。試燈也可能亮起，請一起檢查 EICAS 及 FF 的 FAILED ONLY。</p>
<p>XP12 同型同版時，停穩拉煞車、停用拖車連動、xPilot 離線，雙方開 <b>FF sensor damage to FO / XP effects</b>。等雙方顯示 On 後再開始。機長新發生的左或右迎角探頭、總溫探頭或兩個結冰探測器同時損壞，可在副駕嘗試觸發相應的 X-Plane 故障。至少持續半秒，副駕已有故障、已排程、無法回寫的項目會跳過。</p>
<p>關閉連動不會修復已觸發的感測器，請在副駕的 XP 故障設定手動修復。仍須核對 FF 自己的狀態，無法由指示燈重建所有原廠故障。</p>
<p>需要核對故障碼時，確認原本的 CLCHECK 沒有要保留的進度。兩邊保持 xPilot 離線，打開 <b>Watch new CLCHECK saves</b>。等雙方同意後，各自在 FF Situations 新存一次 CLCHECK。結果有效 90 秒。</p>
<aside>監看只讀取和比對，不會替你儲存或觸發故障。若要練習同一故障，請看<a href="#scenario">指定故障流程</a>。</aside>"""),
    ("random", "隨機故障", "在獨立副本試用相同的故障倒數", "fo-timers",
     """<p><b>實驗功能</b>　只供離線訓練。平常雙人飛行可跳過本節，讓 X-Plane 頁面的 XP failures 和 Breakers 頁面的 FF breaker pulls 保持 Off。</p>
<ol><li>兩人停穩、拉煞車並保持 xPilot 離線。各自在 FF EFB 的 <b>SIMULATION → SITUATIONS</b> 將沒有活動故障的機體另存成 <b>CLCHECK</b>。先確認這個名稱沒有用於重要存檔。</li>
<li>五分鐘內，機長在 <b>FF situations → Random timers</b> 按 <b>Send CLCHECK timers</b>。僅傳送倒數與用於核對清單的摘要。畫面示例是副駕等待接收的狀態。</li>
<li>副駕收到後 90 秒內按 <b>Create local CLTIMERS copy</b>。插件複製副駕自己的 CLCHECK，只在新副本更新對應的倒數。已存在 CLTIMERS 時停止，原檔保留。</li>
<li>等副駕看到 <b>CLTIMERS saved</b>，兩人再按 <b>Disconnect</b>。若中途斷線，背景寫入仍可能完成。各自在 FF 的情境清單確認存檔。機長載入 CLCHECK，副駕載入 CLTIMERS，盡量同時操作。載入情境也會恢復該存檔的其他機體狀態。若 FF 看不到副本，請停止本次練習。</li>
<li>重新配對後，兩邊約好同時再次儲存測試用 CLCHECK。機長再送一次時間，副駕按 <b>Check saved times</b>，查看有多少項倒數相差不超過五秒。結果不符就不要依賴這份時間表。</li></ol>
<aside>尚未實機驗證 FF 會讀入並保留這些倒數。各自的模擬時間、隨機重算和機體狀態都會影響結果。飛行中臨時發生的 FF 內部故障不會自動複製。</aside>"""),
    ("scenario", "指定故障", "兩人練習同一個指定事件", "7",
     """<ol><li>各自在 FF EFB 的 <b>FAILURE SCENARIOS</b> 建立相同的部件與觸發條件，存好並選中同一事件。</li>
<li>兩邊在 <b>FF situations → Scenarios</b> 按 <b>Compare saved files</b>。比對範圍是整套已儲存的場景，請再口頭確認選中的事件。</li>
<li>機長按 <b>5 s ACTIVATE cue / CAPT</b>。倒數到零時，兩人各自在 FF EFB 按 <b>ACTIVATE</b>。核對兩端 EICAS 及 FAILED ONLY。</li>
<li>要檢查已儲存的故障碼，可各自儲存新的測試用 CLCHECK，再按 <b>Compare CLCHECK</b>。這個按鈕只做比對。</li></ol>
<aside><b>XP failures</b> 會處理 X-Plane 通用故障，開啟後可能影響飛行。<b>FF breaker pulls</b> 可能令設備失去電源。這兩個開關與 FF 倒數分開，練習指定場景時都可保持關閉。</aside>"""),
    ("voice", "通話核對", "分清發話、收訊和對方聽見", "voice-check",
     """<p>兩端完成離線測試後，按 xPilot 的共享駕駛艙流程，各自登入。機長用 Pilot，副駕用 Observer 並在機長呼號後加一個字母。<b>VATSIM → Voice check</b> 會顯示可讀的發話鍵、選擇頻率、兩個 COM 的收訊、監聽和電源。雙橫線表示沒有讀到。</p>
<p>正常通話時，等對方放開 PTT，確實透過 xPilot 聽見內容的人在 20 秒內按 <b>I heard FO</b> 或 <b>I heard CAPT</b>。按鈕不發話。避免把其他語音軟體或同頻別人的聲音當成測試結果。</p>
<aside>未實測雙人通話。只有 ATC 的回覆才能確認對方收到。不要為測試佔用管制頻率。</aside>"""),
    ("plan", "航路與通話", "SimBrief、FMS 和機組發話", "9",
     """<p>兩人在各自的 FF EFB 取回同一份 SimBrief 簡報，核對 AIRAC、起降場和航班。在同一部 CDU 開啟相同的非生效航路，一人按 <b>REQUEST</b>。等兩邊都出現 <b>LOAD</b>，再由一人按下。兩邊檢查航點、程序及斷點後才執行。</p>
<p>在 Flight plan 頁核對兩端 AIRAC。手動 REQUEST 時也要核對 CDU IDENT 的生效週期，尤其在更新導航庫後。XP12 分享 .fms 時，計畫週期必須同時符合 FF 和模擬器。</p>
<p>若改用匯出的 .fms，請放入機長的 <code>Output/FMS plans</code>。機長在 Flight plan 頁預覽並分享，副駕儲存。再核對雙方的 CO ROUTE 代號。兩種方法選一種即可。</p>
<p>先離線綁定並測試 <b>Radio PTT (hold)</b>。機長可另綁 <b>Captain priority PTT (hold)</b>，按住後要等對方釋放才會取得發話權。接管飛行和搶麥是兩個獨立動作。</p>
<aside>尚未完成 VATSIM 實際連線驗證。第一次練習請保持 xPilot 離線。詳見壓縮檔內的 docs/zh-Hant.md。</aside>""")
]
# Each topic remains directly linkable, even from a file:// URL. CSS :target
# reveals it without JavaScript or reliance on auto-expanding nested details.
groups = [
    ("飛行與通話", ("generic", "ap", "shared-fmc", "live-results", "route-coverage", "plan", "voice")),
    ("地勤與系統", ("pushback", "parking", "animation", "systems", "gauges")),
    ("EFB 與儀表", ("efb", "touch", "devices")),
    ("故障練習", ("engine", "scenario", "random", "indications", "breakers")),
    ("FF 情境存檔", ("share", "receive", "review")),
    ("連線與診斷", ("tail", "bugs")),
]
labels = {key: label for key, label, *_ in sections}
topics = [key for _, keys in groups for key in keys]
assert len(labels) == len(sections)
assert sorted(topics) == sorted(set(labels) - {"pair", "crew", "tools"})

parts = ["""<!doctype html>
<html lang="zh-Hant">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none';img-src data:;style-src 'unsafe-inline';base-uri 'none';form-action 'none'">
<title>CrewLink 777 雙人駕駛圖解</title>
<style>
*{box-sizing:border-box}
html{scroll-padding-top:72px}
body{margin:0;background:#f3f6fa;color:#1a2431;font:16px/1.75 -apple-system,BlinkMacSystemFont,"Segoe UI",sans-serif;overflow-wrap:anywhere}
main,nav div,header{max-width:900px;margin:auto;padding:0 clamp(14px,4vw,24px)}
header{padding-block:40px 24px}
header p{color:#52637b;margin:0}
h1,h2,h3{letter-spacing:-.02em;line-height:1.35;margin:8px 0 14px}
h1{font-size:clamp(29px,5vw,42px)}
h2{font-size:clamp(22px,3.4vw,28px)}
h3{font-size:16px;margin:0 0 6px}
b{font-weight:650}
p,ol{margin-block:12px}
section{margin:22px 0;padding:clamp(18px,4vw,36px);background:white;border:1px solid #dce3ee;border-radius:22px}
small{color:#0867cd;font-size:14px;font-weight:650}
nav{background:#fff;position:sticky;top:0;border-block:1px solid #dce3ee;z-index:1}
nav div{display:flex;gap:clamp(16px,4vw,32px)}
nav a{padding:12px 0;white-space:nowrap}
nav a:last-child{margin-left:auto}
a{color:#095eae;text-decoration:none;font-weight:600}
a:hover,summary:hover{text-decoration:underline}
a:focus-visible,summary:focus-visible{outline:3px solid #2081e6;outline-offset:3px;border-radius:4px}
img{width:100%;border-radius:14px;margin:16px auto;display:block}
aside{background:#edf5ff;border-radius:12px;padding:14px 18px;color:#234266;margin:14px 0}
ol{padding-left:1.6em}
li{padding-left:.25em;margin:9px 0}
li::marker{color:#0969ce;font-weight:650}
details{border-top:1px solid #e0e7f0}
summary{padding:11px 0;cursor:pointer;color:#095eae;font-weight:600}
details[open] summary{padding-bottom:0}
.index{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:16px 28px;margin-block:20px}
.group{border-top:1px solid #dce3ee;padding-top:12px}
.group a{display:inline-block;font-size:15px;padding:4px 0;margin-right:18px}
.back{display:flex;justify-content:space-between;align-items:center;gap:12px;font-size:14px}
footer{color:#52637b;text-align:center;margin:20px 0 40px;font-size:14px}
@media screen{.extra:not(:target){display:none}}
@media(max-width:620px){.index{grid-template-columns:1fr}header{padding-block:26px 18px}}
@media print{nav,.index,.back{display:none}section{break-before:page;padding:10px;border:0}section:first-child{break-before:auto}img{width:61%}body{font-size:11pt}}
</style>
</head>
<body>
<header><small>CREWLINK 777　 /　0.17.0 ALPHA 1</small>
<h1>第一次雙人駕駛</h1>
<p>配對後就能收起面板。需要交接或核對差異時，再回到首頁。</p></header>
<nav aria-label="圖解目錄"><div>"""]
for key in ("pair", "crew", "tools"):
    parts.append(f'<a href="#{key}">{labels[key]}</a>')
parts.append("</div></nav><main>")

for key, label, title, shot, content in sections:
    daily = key in ("pair", "crew")
    section_class = "daily" if daily else "extra"
    parts.append(f'<section id="{key}" class="{section_class}">')
    if daily:
        number = "01" if key == "pair" else "02"
        parts.append(f"<small>{number}　{label}</small>")
    else:
        destination, link = ("crew", "回到飛行") if key == "tools" else ("tools", "所有工具")
        parts.append(f'<div class="back"><a href="#{destination}">‹ {link}</a><small>{label}</small></div>')
    parts.append(f"<h2>{title}</h2>")
    if key == "tools":
        parts.append('<div class="index">')
        for group, keys in groups:
            parts.append(f'<div class="group"><h3>{group}</h3>')
            parts.extend(f'<a href="#{item}">{labels[item]}</a>' for item in keys)
            parts.append("</div>")
        parts.append("</div>")

    image = b64encode((out / f"preview-{shot}.png").read_bytes()).decode()
    picture = f'<img alt="CrewLink 777 {label}離線示意" src="data:image/png;base64,{image}">'
    if daily:
        # Keep the first action above the fold even on a narrow screen.
        intro, rest = content.split("</p>", 1)
        parts.extend((intro, "</p>", picture, rest))
    else:
        parts.extend((picture, content))
    if key in topics:
        parts.append('<div class="back"><a href="#tools">‹ 所有工具</a><a href="#crew">回到飛行</a></div>')
    parts.append("</section>")

parts.append("""<footer>CrewLink 777　·　macOS / Windows x64　·　離線測試版<br>
圖中數值來自離線模擬，尚未用兩套執行中的 FF 777 驗證。</footer></main></body></html>""")
guide.write_text("".join(parts), encoding="utf-8")
print(guide)

windows = out / "CrewLink777-Windows-Start.html"
page = Path(__file__).with_name("windows-start.html").read_text(encoding="utf-8")
page = page.replace("@VERSION@", "0.17.0-alpha.1")
for key, shot in (("CAPT", "connection"), ("FO", "join"), ("HOME", "0")):
    image = b64encode((out / f"preview-{shot}.png").read_bytes()).decode("ascii")
    page = page.replace(f"@{key}@", image)
windows.write_text(page, encoding="utf-8")
print(windows)
