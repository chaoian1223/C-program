# 115 高階語言實習-期末專題 報告草稿

**班級-學號-姓名**：
- 組員 A（組長）：`________-________-________`（負責分支：`feat/db-core`）
- 組員 B：`________-________-________`（負責分支：`feat/gui-charts`）
- 組員 C：`________-________-________`（負責分支：`feat/lib-analytics`）

> 本草稿完整對應課程提供的報告模板「115 高階語言實習-期末專題」，可自行微調文字並貼入實際截圖後輸出為報告或簡報。

---

## 1. 動機 (5 分)

在日常生活中，大學生與小資族常常需要管理餐飲、交通、住宿、網購以及海外訂閱（如 USD、JPY 計價）等支出。然而：
- 市面上的手機記帳 App 多數需要註冊帳號並將財務資料上傳雲端，存在隱私顧慮；
- 專業桌面會計軟體（如 GnuCash）介面複雜且需要雙式記帳背景，上手門檻過高；
- Excel / Google 試算表雖然彈性高，但每次新增紀錄後仍需手動調整公式與統計圖表，缺乏即時互動與超支提醒。

因此，我們希望運用課堂所學的 **C 語言基礎技巧**，並延伸結合 **Win32 API、SQLite3、libcurl 與 cJSON**，開發一款**離線安全、輕量快速、具即時圖表可視化與外幣匯率自動換算**的桌面端個人記帳工具。

---

## 2. 小組分工 (5 分)

| 組員 | Git Branch | 負責功能與檔案 | 簡報與技術解釋分工 |
| :--- | :--- | :--- | :--- |
| **組員 A（組長）** | `feat/db-core` | SQLite3 資料庫設計、CRUD、預算與匯率快取、Demo 範例資料（`src/db.h`, `src/db.c`）、建置腳本與 PR 合併 | 動機、系統架構、課外 Library 一（SQLite3） |
| **組員 B** | `feat/gui-charts` | Win32 主視窗介面、ListView、預算設定視窗（`src/ui_main.c`）、GDI 雙緩衝圖表（`src/charts.c`） | 流程圖、課外 Library 二（Win32 API + GDI）、程式結果展示 |
| **組員 C** | `feat/lib-analytics` | 自訂函式庫（`src/finance_lib.h`, `src/finance_lib.c`）、libcurl + cJSON 即時匯率 API（`src/fx_api.c`） | 課堂技術一～三、自訂 Library、競品比較表、libcurl + cJSON |

> （請在此貼上 GitHub Branch 列表、Commit 紀錄、**Network graph 分支圖** 與組長 Merge PR 截圖）

---

## 3. 流程圖 (10 分)

> 建議將 `README.md` 中的 Mermaid 流程圖與系統架構圖匯出為圖片後放入此處。

### 程式主流程說明
1. 啟動程式並啟用 DPI 感知，開啟本地 SQLite 資料庫 `finance.db` 並讀取預算與匯率快取。
2. 若資料庫尚無紀錄，自動寫入近 6 個月範例資料，確保儀表板能完整展示。
3. 主畫面查詢資料後，呼叫**遞迴快速排序**與統計函式，繪製 KPI 卡片、甜甜圈圖與近 6 個月雙長條圖。
4. 使用者可透過 `switch-case` 事件分派執行新增／編輯／刪除紀錄、更新即時匯率、篩選排序、匯入／匯出 CSV 與設定月預算。
5. 每次新增或修改支出後，自動檢查當月支出是否超過預算上限，超過則立即跳出警示視窗。

---

## 4. 程式介紹 (5 分)

本專案採用模組化 C 語言架構，將資料層、邏輯層、網路層與介面層清楚分離：
- `src/main.c`：程式進入點 `WinMain`，啟用高 DPI 感知。
- `src/finance_lib.h` / `src/finance_lib.c`：**自訂函式庫**，包含動態陣列管理、分類轉換、遞迴 QuickSort、遞迴加總、預算統計、CSV 匯入／匯出與設定檔讀寫。
- `src/db.h` / `src/db.c`：**SQLite3 資料庫模組**，實作資料表初始化、參數化 CRUD 查詢、預算與匯率快取。
- `src/fx_api.h` / `src/fx_api.c`：**網路與 JSON 模組**，透過 `libcurl` 呼叫 `https://open.er-api.com/v6/latest/TWD` 並以 `cJSON` 解析即時匯率。
- `src/charts.h` / `src/charts.c`：**GDI 視覺化模組**，使用雙緩衝繪製 KPI 卡片、預算進度條、支出分類甜甜圈圖與近 6 個月收支雙長條圖。
- `src/ui_main.h` / `src/ui_main.c`：**Win32 GUI 模組**，實作原生視窗控制項、ListView 表格、篩選列、檔案對話框與預算設定視窗。

---

## 5. 結果展示 (5 分)

> （請在此貼上以下實機畫面截圖）
> 1. 主畫面儀表板（KPI 卡片、甜甜圈圖、近 6 個月長條圖、ListView 交易明細）
> 2. 點擊「更新匯率」成功視窗與外幣換算紀錄
> 3. 預算超支警示彈窗與進度條變紅效果
> 4. 匯出 CSV 後以 Excel 開啟之中文不亂碼畫面

---

## 6. 使用課堂上用到的技術 (40 分)

### 課堂技術一：動態陣列（Array）、結構體（Struct）與指標（Pointer） (10 分)
- **程式位置**：`src/finance_lib.h`（`TransactionList`）、`src/finance_lib.c`（`tx_list_push`）
```c
int tx_list_push(TransactionList *list, const Transaction *tx) {
    if (!list || !tx) return 0;
    if (list->count >= list->capacity) {
        size_t new_cap = (list->capacity == 0) ? 32 : list->capacity * 2;
        Transaction *new_buf = (Transaction *)realloc(list->items, new_cap * sizeof(Transaction));
        if (!new_buf) return 0;
        list->items = new_buf;
        list->capacity = new_cap;
    }
    *(list->items + list->count) = *tx; /* 指標算術寫入元素 */
    list->count++;
    return 1;
}
```
- **解釋**：透過 `struct` 定義交易明細與動態陣列容器，當筆數超過目前容量時使用 `realloc` 倍增配置記憶體，並以指標 `*(list->items + list->count)` 寫入資料，避免浪費空間或溢位。

### 課堂技術二：檔案讀寫（`FILE*`）與迴圈（`for` / `while` / `do-while`） (10 分)
- **程式位置**：`src/finance_lib.c`（`export_transactions_csv`、`import_transactions_csv`、`calc_recent_months`）
```c
while (fgets(line, (int)sizeof(line), fp) != NULL) {
    /* 逐行解析 CSV 欄位，跳過標題列與無效日期，加入 TransactionList */
}
```
```c
idx = RECENT_MONTHS - 1;
do {
    snprintf(out_months[idx].month, MAX_MONTH_LEN, "%04d-%02d", year, month);
    month--;
    if (month < 1) { month = 12; year--; }
    idx--;
} while (idx >= 0);
```
- **解釋**：利用 `fopen`/`fprintf`/`fgets`/`fclose` 實作 CSV 匯入與匯出（並寫入 UTF-8 BOM 解決 Excel 中文亂碼）；以 `while` 逐行讀檔、`for` 累計分類總額、`do-while` 往回推算近 6 個月份標籤。

### 課堂技術三：`switch-case` 與遞迴（Recursion） (10 分)
- **程式位置**：`src/finance_lib.c`（`category_to_zh`、`tx_quicksort_recursive`、`tx_sum_recursive`）
```c
void tx_quicksort_recursive(Transaction *arr, int low, int high, SortField field, int ascending) {
    if (!arr || low >= high) return; /* 遞迴終止條件 */
    int pi = tx_partition(arr, low, high, field, ascending);
    tx_quicksort_recursive(arr, low, pi - 1, field, ascending);
    tx_quicksort_recursive(arr, pi + 1, high, field, ascending);
}

double tx_sum_recursive(const Transaction *arr, int index, int count, TxType target_type) {
    if (!arr || index >= count) return 0.0;
    double current = (arr[index].type == target_type) ? arr[index].amount_twd : 0.0;
    return current + tx_sum_recursive(arr, index + 1, count, target_type);
}
```
- **解釋**：使用 `switch` 分派交易分類、幣別換算與視窗事件；手寫**遞迴快速排序（QuickSort）**依日期或金額排列交易紀錄，並以**遞迴加總函式**計算篩選結果的總收入與總支出。

### 自訂 Library (10 分)
- **程式位置**：`src/finance_lib.h` + `src/finance_lib.c`
- **解釋**：將核心商業邏輯（結構體定義、動態陣列、分類轉換、遞迴排序/統計、日期驗證、CSV 讀寫、預算設定檔）抽離成獨立標頭檔與實作檔，讓介面層（`ui_main.c`）與資料庫層（`db.c`）只需 `#include "finance_lib.h"` 即可重用，提升可讀性與團隊分工效率。

---

## 7. 使用課外延伸的技術 (30 分)

### 課外 Library 技術一：SQLite3 嵌入式資料庫 (15 分)
- **程式位置**：`src/db.c`（`db_open`、`db_insert_tx`、`db_query_tx`）
```c
sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL);
sqlite3_bind_text(stmt, 1, tx->date, -1, SQLITE_TRANSIENT);
sqlite3_bind_int(stmt, 2, (int)tx->type);
sqlite3_bind_double(stmt, 4, tx->amount_twd);
sqlite3_step(stmt);
sqlite3_finalize(stmt);
```
- **解釋**：使用 SQLite3 官方 amalgamation 版本內嵌於專案，免安裝額外資料庫伺服器。透過 `sqlite3_prepare_v2` 與 `sqlite3_bind_*` 參數化查詢安全完成新增、修改、刪除與條件查詢，並將預算上限與最新匯率快取於 `settings` 資料表。

### 課外 Library 技術二：Win32 API + GDI 雙緩衝圖表繪製 (15 分)
- **程式位置**：`src/ui_main.c`、`src/charts.c`（`charts_draw_dashboard`、`draw_donut_chart_panel`、`draw_bar_chart_panel`）
- **解釋**：直接以 C 語言呼叫 Windows 原生 API（`CreateWindowExW`、`ListView`、`GetOpenFileNameW`、`WM_PAINT`）建置桌面介面，並利用 `CreateCompatibleDC` / `CreateCompatibleBitmap` / `BitBlt` 雙緩衝技術防閃爍，結合 `Pie`、`Ellipse`、`RoundRect` 與 `math.h` 三角函數即時繪製 KPI 卡片、甜甜圈圖與近 6 個月雙長條圖。

### 額外課外延伸亮點：libcurl + cJSON 即時匯率換算
- **程式位置**：`src/fx_api.c`（`fx_fetch_latest_rates`）
- **解釋**：透過 `libcurl` 以 HTTPS GET 連線至免費匯率 API（`https://open.er-api.com/v6/latest/TWD`），搭配 CA 憑證驗證與回呼函式 `fx_curl_write_cb` 收集回應字串，再由 `cJSON_Parse` 與 `cJSON_GetObjectItemCaseSensitive` 解析 `USD` / `JPY` / `EUR` / `KRW` 匯率並換算為 TWD，寫入資料庫快取供離線使用。
