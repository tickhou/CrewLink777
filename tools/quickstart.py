"""Write one offline guide with the images rendered by tools/preview.sh."""
from base64 import b64encode
from pathlib import Path

out = Path(__file__).resolve().parents[1] / "dist"
guide = out / "CrewLink777-QuickStart.html"
sections = [
    ("pair", "配對", "兩台電腦先停在同一機位", "connection",
     """<p>雙方關閉 X-Plane，解壓縮後把整個 <b>CrewLink777</b> 資料夾放入 <code>Resources/plugins/</code>。保留 mac_x64 和 win_x64。Mac 版為本機簽章，尚未經 Apple 公證。</p>
<p>兩人各自使用已授權的機體，選相同型號及版本。77W 使用 XP12。772 可用相容的 XP11.50 以上版本或 XP12，請先用相同模擬器版本。打開 <b>Plugins → CrewLink 777 → Open crew panel</b>，比對下方的 Aircraft。</p>
<ol><li>兩人停在同一機位，拉停車煞車，對齊機體狀態、裝載和操縱裝置。使用正常速度，解除暫停，先讓 xPilot 離線。</li>
<li><b>機長</b>選 Captain。點畫面中的位址切換到副駕能到達的區網或 VPN 位址，按 <b>Host &amp; copy invite</b>。剪貼簿會被替換。把整段邀請私下傳給副駕。</li>
<li><b>副駕</b>複製完整邀請，選 First Officer，按 <b>Join from clipboard</b>。邀請五分鐘後過期。連線後請清掉剪貼簿中的邀請。</li></ol>
<aside>同一個 Wi-Fi 通常可直接選機長的區網 IP。異地請使用彼此可互通的私網 VPN。只用同一個 VPN 出口無法保證互通。若被防火牆攔截，僅允許對方的私網 IP 連入 TCP 49777，無須公開轉發連接埠。</aside>"""),
    ("crew", "交接", "在 3D 駕駛艙直接操作", "0",
     """<p>配對後面板自動收起。點左下活動列可重新開啟。紅色按鈕隱藏面板，黃色縮到活動列，綠色將視窗置中。拖曳上方空白處可移動。只有 <b>Disconnect</b> 會結束這次共享。</p>
<ol><li>先讓副駕按右側 CDU 的 LEGS，機長看自己右側 CDU。再試一次航向旋鈕。只會同步雙方已接入的控制項，動畫由兩台機模各自顯示。</li>
<li>要讓副駕飛，副駕按 <b>Request control</b>。對齊操縱裝置，口頭確認後，機長在 12 秒內按 <b>Give FO control</b>。交換後再看駕駛盤是否跟隨。</li>
<li>機長按 <b>Take control</b> 收回操縱。建議在 X-Plane 按鍵設定搜尋 CrewLink 777，另綁 <b>Captain take control</b> 及 <b>Disconnect and resume local control</b>。</li></ol>
<aside>飛行前先核對 Weight &amp; fuel。機長的部分配載、油量與重心數值在停穩後可傳到副駕。斷線不會復原已完成的裝載。想看哪些按鍵有回讀，可開 Shared controls。</aside>"""),
    ("ap", "自動駕駛", "先對照兩端的 MCP 與 FMA", "1",
     """<p>正常使用時，兩人可直接操作已支援的 MCP 旋鈕及按鍵。打開 <b>Autopilot → Targets</b> 並排看航向、高度、速度及垂直速度。<b>Modes &amp; lamps</b> 會列出可讀的模擬器狀態碼和 FF 指示燈。橙色代表差異，雙橫線代表缺少資料。</p>
<p>若數值不同，先停手，確認兩邊單位、航路與模式一致。機長可按一次 <b>Match targets / CAPT</b>。看見 <b>MCP DISAGREE</b> 時要核對 PFD 頂端的 FMA，避免重複按會切換狀態的按鈕。</p>
<p><b>Auto align</b> 預設關閉。若要離線測試，兩台都停穩、拉煞車、斷開 xPilot，兩人各自打開。Waiting 表示仍等待對方。機長操縱期間，符合條件的穩定小偏差會嘗試校正一次。副駕接手時暫停自動校正。</p>
<aside>Targets 的 Match 只表示可讀目標相符。FF 內部模式、飛行指引與航路仍由兩台各自運算。插件不會自行接通 AP、LNAV 或 VNAV。</aside>"""),
    ("random", "隨機故障", "在獨立副本試用相同的故障倒數", "fo-timers",
     """<p><b>實驗功能</b>　只供離線訓練。平常雙人飛行可跳過本節，讓 X-Plane 頁面的 XP failures 和 Breakers 頁面的 FF breaker pulls 保持 Off。</p>
<ol><li>兩人停穩、拉煞車並保持 xPilot 離線。各自在 FF EFB 的 <b>SIMULATION → SITUATIONS</b> 將沒有活動故障的機體另存成 <b>CLCHECK</b>。先確認這個名稱沒有用於重要存檔。</li>
<li>五分鐘內，機長在 <b>FF failures → Random timers</b> 按 <b>Send CLCHECK timers</b>。僅傳送倒數與用於核對清單的摘要。畫面示例是副駕等待接收的狀態。</li>
<li>副駕收到後 90 秒內按 <b>Create local CLTIMERS copy</b>。插件複製副駕自己的 CLCHECK，只在新副本更新對應的倒數。已存在 CLTIMERS 時停止，原檔保留。</li>
<li>兩人先按 <b>Disconnect</b>。各自在 FF 的情境清單確認存檔。機長載入 CLCHECK，副駕載入 CLTIMERS，盡量同時操作。載入情境也會恢復該存檔的其他機體狀態。若 FF 看不到副本，請停止本次練習。</li>
<li>重新配對後，兩邊約好同時再次儲存測試用 CLCHECK。機長再送一次時間，副駕按 <b>Check saved times</b>，查看有多少項倒數相差不超過五秒。結果不符就不要依賴這份時間表。</li></ol>
<aside>尚未實機驗證 FF 會讀入並保留這些倒數。各自的模擬時間、隨機重算和機體狀態都會影響結果。飛行中臨時發生的 FF 內部故障不會自動複製。</aside>"""),
    ("scenario", "指定故障", "兩人練習同一個指定事件", "7",
     """<ol><li>各自在 FF EFB 的 <b>FAILURE SCENARIOS</b> 建立相同的部件與觸發條件，存好並選中同一事件。</li>
<li>兩邊在 <b>FF failures → Scenarios</b> 按 <b>Compare saved files</b>。比對範圍是整套已儲存的場景，請再口頭確認選中的事件。</li>
<li>機長按 <b>5 s ACTIVATE cue / CAPT</b>。倒數到零時，兩人各自在 FF EFB 按 <b>ACTIVATE</b>。核對兩端 EICAS 及 FAILED ONLY。</li>
<li>要檢查已儲存的故障碼，可各自儲存新的測試用 CLCHECK，再按 <b>Compare CLCHECK</b>。這個按鈕只做比對。</li></ol>
<aside><b>XP failures</b> 會處理 X-Plane 通用故障，開啟後可能影響飛行。<b>FF breaker pulls</b> 可能令設備失去電源。這兩個開關與 FF 倒數分開，練習指定場景時都可保持關閉。</aside>"""),
    ("plan", "航路與通話", "SimBrief、FMS 和機組發話", "9",
     """<p>兩人在各自的 FF EFB 取回同一份 SimBrief 簡報，核對 AIRAC、起降場和航班。在同一部 CDU 開啟相同的非生效航路，一人按 <b>REQUEST</b>。等兩邊都出現 <b>LOAD</b>，再由一人按下。兩邊檢查航點、程序及斷點後才執行。</p>
<p>若改用匯出的 .fms，請放入機長的 <code>Output/FMS plans</code>。機長在 Flight plan 頁預覽並分享，副駕儲存。再核對雙方的 CO ROUTE 代號。兩種方法選一種即可。</p>
<p>先離線綁定並測試 <b>Radio PTT (hold)</b>。機長可另綁 <b>Captain priority PTT (hold)</b>，按住後要等對方釋放才會取得發話權。接管飛行和搶麥是兩個獨立動作。</p>
<aside>尚未完成 VATSIM 實際連線驗證。第一次練習請保持 xPilot 離線。詳見壓縮檔內的 docs/zh-Hant.md。</aside>""")
]
base = """<!doctype html><html lang="zh-Hant"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none';img-src data:;style-src 'unsafe-inline'">
<title>CrewLink 777 雙人駕駛圖解</title><style>
*{box-sizing:border-box}html{scroll-padding-top:72px}body{margin:0;background:#f3f6fa;color:#1a2431;font:16px/1.78 -apple-system,BlinkMacSystemFont,"Segoe UI",sans-serif}main,nav div,header{max-width:900px;margin:auto;padding:0 24px}header{padding-top:52px;padding-bottom:25px}h1,h2{letter-spacing:-.02em;line-height:1.3;margin:8px 0 15px}h1{font-size:clamp(30px,5vw,44px)}h2{font-size:clamp(22px,3.4vw,28px)}b{font-weight:650}section{margin:26px 0;padding:clamp(20px,4vw,40px);background:white;border:1px solid #dce3ee;border-radius:22px}small{color:#0867cd;font-size:14px;font-weight:650}nav{background:#fff;position:sticky;top:0;border-block:1px solid #dce3ee}nav div{display:flex;overflow:auto;gap:24px}a{color:#095eae;text-decoration:none;padding:12px 0;white-space:nowrap;font-weight:600}a:hover{text-decoration:underline}img{width:100%;border-radius:16px;margin:10px auto;display:block}aside{background:#edf5ff;border-radius:12px;padding:14px 18px;color:#234266}ol{padding-left:1.6em}li{padding-left:.25em;margin:9px 0}li::marker{color:#0969ce;font-weight:650}code{overflow-wrap:anywhere}header p{color:#52637b;margin:0}footer{color:#577088;text-align:center;margin:20px 0 40px}@media print{nav{display:none}section{break-before:page;padding:10px;border:0}img{width:61%}body{font-size:11pt}}
</style><header><small>CREWLINK 777　 /　0.6.0 ALPHA 1</small><h1>第一次雙人駕駛</h1><p>先離線配對，試一次交接，再選擇訓練功能。圖中數值來自離線模擬，與實機連線結果可能不同。</p></header><nav><div>"""
base += "".join(f'<a href="#{key}">{label}</a>' for key, label, *_ in sections)
base += "</div></nav><main>"
for number, (key, label, title, shot, content) in enumerate(sections, 1):
    image = b64encode((out / f"preview-{shot}.png").read_bytes()).decode()
    base += f'<section id="{key}"><small>{number:02}　{label}</small><h2>{title}</h2><img alt="CrewLink 777 {label}離線示意" src="data:image/png;base64,{image}">{content}</section>'
guide.write_text(base + "<footer>CrewLink 777　·　macOS / Windows x64　·　離線測試版</footer></main></html>", encoding="utf-8")
print(guide)
