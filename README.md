# 桌面端個人記帳與收支可視化工具（Personal Finance Tracker）

> **115 高階程式語言實習 期末專題（三人小組）**  
> 技術棧：**C 語言** × **Win32 API + GDI** × **SQLite3** × **libcurl + cJSON**  
> 截止日期：**2026 年 12 月 31 日**

- **GitHub 公開專案連結**：https://github.com/chaoian1223/C-program
- **YouTube Demo 影片連結**：`https://youtu.be/<your-video-id>`（標題格式：`第 X 組_桌面端個人記帳與收支可視化工具`）

---

## 一、專案特色與功能

1. **離線本地 SQLite 資料庫**：所有記帳紀錄、預算上限與匯率快取皆儲存於本地 `finance.db`，無需連網也能安全使用，並採用 Prepared Statement 防止 SQL Injection。
2. **即時視覺化儀表板（Win32 GDI 雙緩衝）**：
   - 4 張 KPI 摘要卡片（總收入、總支出、結餘與儲蓄率、預算使用率進度條與**超支警示**）
   - 支出分類佔比**甜甜圈圖（Donut Chart）**與百分比圖例
   - 近 6 個月收支趨勢**雙長條圖（Grouped Bar Chart）**
3. **多幣別記帳＋即時匯率換算（libcurl + cJSON）**：支援 `TWD` / `USD` / `JPY` / `EUR` / `KRW`，點擊「更新匯率」即透過 HTTPS 連線免費 API (`open.er-api.com`) 並以 cJSON 解析，離線時自動回退 SQLite 本地快取。
4. **CSV 匯入／匯出（UTF-8 BOM）**：使用標準 C `FILE*` 讀寫檔，匯出的報表以 Excel 開啟中文不亂碼，亦支援批次匯入並統計略過列數。
5. **自訂篩選與遞迴排序**：支援依月份、收支類型、關鍵字篩選，以及**手寫遞迴 QuickSort** 依日期或金額排序（遞增／遞減）。
6. **一鍵展示資料**：首次啟動自動載入近 6 個月範例資料，方便 Demo 與功能測試。

---

## 二、競品比較表（簡報參考）

| 功能 / 特色 | **本專案（桌面記帳工具）** | GnuCash | Money Manager Ex | Excel / Google 試算表 |
| :--- | :---: | :---: | :---: | :---: |
| 離線本地資料庫（隱私安全） | O（SQLite） | O | O | X（雲端為主）/ 需手動備份 |
| 輕量快速記帳（免會計門檻） | O | X（雙式記帳門檻高） | O | 需自行建模板 |
| 即時視覺化圖表（圓餅＋長條） | O | O | O | 需手動拉圖表 |
| 一鍵 CSV 匯入 / 匯出 | O | O | O | O |
| 預算超支即時警示 | O | X | O | 需寫公式 |
| 即時匯率自動換算 | O（libcurl + cJSON） | 需外掛設定 | 需手動更新 | 需寫函數 |

---

## 三、系統架構與流程圖

```mermaid
flowchart TD
    UI["桌面端 GUI 介面 (src/ui_main.c)"] --> CTRL["事件分派層 (WM_COMMAND switch)"]
    CTRL --> LIB["自訂核心函式庫 (src/finance_lib.h / .c)"]
    CTRL --> CHART["GDI 雙緩衝圖表模組 (src/charts.c)"]
    LIB --> DB["SQLite3 資料庫 (src/db.c)"]
    LIB --> CSV["CSV 報表與設定檔 (FILE*)"]
    CTRL --> FX["即時匯率模組 (src/fx_api.c: libcurl + cJSON)"]
    FX --> DB
    DB --> UI
    CHART --> UI
```

```mermaid
flowchart LR
    Start(["啟動程式"]) --> OpenDB["開啟 finance.db / 讀取設定與匯率快取"]
    OpenDB --> Seed{"資料庫是否為空?"}
    Seed -->|"是"| Demo["自動載入 6 個月範例資料"]
    Seed -->|"否"| Render["查詢資料 + 遞迴 QuickSort + 繪製儀表板"]
    Demo --> Render
    Render --> Loop{"使用者操作 (switch)"}
    Loop -->|"新增/更新/刪除"| CRUD["寫入 SQLite + 檢查預算超支"]
    Loop -->|"更新匯率"| API["libcurl HTTPS + cJSON 解析"]
    Loop -->|"篩選/排序"| Sort["指標陣列 + 遞迴排序"]
    Loop -->|"匯入/匯出 CSV"| FileIO["FILE* 讀寫檔"]
    CRUD --> Render
    API --> Render
    Sort --> Render
    FileIO --> Render
```

---

## 四、評分標準對應表（100 分）

| 評分項目 | 分數 | 本專案對應檔案 / 說明 |
| :--- | :---: | :--- |
| 課堂技術一：array / struct / pointer | 10 | `src/finance_lib.h`、`src/finance_lib.c`：`TransactionList` 動態陣列、`realloc`、指標操作 |
| 課堂技術二：讀寫檔 / 迴圈 | 10 | `src/finance_lib.c`：`export_transactions_csv` / `import_transactions_csv`（`FILE*` + `while`/`for`）、`calc_recent_months`（`do-while`） |
| 課堂技術三：switch / 遞迴 | 10 | `src/finance_lib.c`：`category_to_zh` / `convert_to_twd`（`switch`）、`tx_quicksort_recursive`（遞迴快速排序）、`tx_sum_recursive`（遞迴加總） |
| 自訂 Library | 10 | `src/finance_lib.h` + `src/finance_lib.c`（介面與實作分離） |
| 課外 Library 一：SQLite3 | 15 | `src/db.h` + `src/db.c`（CRUD、Prepared Statement、預算與匯率快取） |
| 課外 Library 二：Win32 API + GDI | 15 | `src/ui_main.c` + `src/charts.c`（原生視窗、ListView、雙緩衝甜甜圈圖與長條圖） |
| 課外延伸亮點：libcurl + cJSON | 加分 | `src/fx_api.h` + `src/fx_api.c`（HTTPS 即時匯率查詢與 JSON 解析） |

---

## 五、三人小組分工與 Git Branch 指南

| 組員 | Branch 名稱 | 負責檔案 | 簡報與 Q&A 負責範圍 |
| :--- | :--- | :--- | :--- |
| **組員 A（組長）** | `feat/db-core` | `src/db.h`, `src/db.c`, `build.bat`, `CMakeLists.txt` | 動機、系統架構、SQLite3 技術、PR 合併管理 |
| **組員 B** | `feat/gui-charts` | `src/ui_main.h`, `src/ui_main.c`, `src/charts.h`, `src/charts.c` | 流程圖、Win32 API + GDI 圖表技術、Demo 展示 |
| **組員 C** | `feat/lib-analytics` | `src/finance_lib.h`, `src/finance_lib.c`, `src/fx_api.h`, `src/fx_api.c` | 課堂技術一～三、自訂 Library、libcurl + cJSON、競品比較 |

### GitHub 分支操作指令（產生符合規定之分支圖）

```bash
# 組長先將專案推上 GitHub Public Repo
git remote add origin https://github.com/chaoian1223/C-program.git
git push -u origin main

# 三位組員各自建立分支並提交自己的模組 commit
git checkout -b feat/db-core        # 組員 A
git checkout -b feat/gui-charts     # 組員 B
git checkout -b feat/lib-analytics  # 組員 C

# 完成後各自 push，於 GitHub 發起 Pull Request，由組長 Review 並 Merge 到 main
# 最後至 GitHub -> Insights -> Network 截取「分支圖」放入簡報！
```

---

## 六、編譯與執行方式

### 方式一：MSVC（Visual Studio，推薦）
直接雙擊或執行：
```bat
build.bat
build\PersonalFinance.exe
```

### 方式二：MinGW / GCC
```bat
build_mingw.bat
build\PersonalFinance.exe
```

### 方式三：CMake
```bat
cmake -B build -S .
cmake --build build --config Release
```

> 編譯腳本會自動將 `third_party/curl/libcurl-x64.dll` 與 `curl-ca-bundle.crt` 複製至 `build/`，確保執行檔可直接執行並進行 HTTPS 匯率連線。

---

## 七、繳交前檢核清單
- [ ] GitHub 設為 **Public**，並含三位組員各自的 branch、commit 與組長 Merge 紀錄
- [ ] 投影片第一頁放上 **YouTube 影片連結** 與 **GitHub 程式連結**
- [ ] 投影片包含：主題、動機、競品比較（至少 3 個＋Table）、自己功能介紹、系統架構、流程圖、分工（含分支圖）、程式介紹
- [ ] YouTube 影片標題格式：`組別_題目`（含投影片報告與程式 Demo）
- [ ] 2026/12/31 前將 PPT 上傳至 `7333.italkutalk.com` 的 `Final Project/Upload/PPT`

## 資料驗證與測試

使用 Visual Studio C++ 桌面工具，在專案根目錄執行 `tests\run.bat`。加上 `--online` 可另測 HTTPS 匯率服務。測試使用記憶體資料庫與獨立暫存目錄，不改動使用者帳本。

- 首次建立資料庫時加入示範資料。清空後重新啟動會保留空帳本，可用「載入範例」手動補回。
- 金額請輸入十進位數字，不加千分位或貨幣符號。預算輸入 0 可停用警示。
- CSV 使用 UTF-8，每筆一行。依序為日期、類型、分類、台幣金額，可再加幣別與原幣金額，最後選填備註。使用程式匯出的分類名稱。外幣列的台幣金額填 0 可按現有匯率換算。
- 格式無效的列會略過並統計。其餘資料以同一筆交易寫入，資料庫出錯會回滾。重複匯入同一份報表會新增重複紀錄。
