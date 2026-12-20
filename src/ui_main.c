#include "ui_main.h"

#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "charts.h"
#include "db.h"
#include "finance_lib.h"
#include "fx_api.h"

#ifdef _MSC_VER
#pragma comment(linker,"\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

/* 視窗控制項 ID */
enum {
    ID_BTN_UPDATE_FX = 1001,
    ID_BTN_BUDGET,
    ID_BTN_IMPORT_CSV,
    ID_BTN_EXPORT_CSV,
    ID_BTN_SEED_DEMO,

    ID_EDIT_DATE = 1101,
    ID_COMBO_TYPE,
    ID_COMBO_CATEGORY,
    ID_EDIT_AMOUNT,
    ID_COMBO_CURRENCY,
    ID_EDIT_NOTE,
    ID_BTN_ADD,
    ID_BTN_UPDATE,
    ID_BTN_DELETE,

    ID_EDIT_FLT_MONTH = 1201,
    ID_COMBO_FLT_TYPE,
    ID_EDIT_FLT_KW,
    ID_COMBO_SORT_FIELD,
    ID_COMBO_SORT_DIR,
    ID_BTN_APPLY_FILTER,
    ID_BTN_RESET_FILTER,
    ID_LBL_FX_INFO,

    ID_LISTVIEW = 1301,
    ID_STATUSBAR = 1302,

    ID_DLG_BUDGET_EDIT = 1401,
    ID_DLG_BUDGET_OK,
    ID_DLG_BUDGET_CANCEL
};

#define CLR_APP_BG    RGB(243, 245, 249)
#define CLR_HEADER_BG RGB(30, 41, 59)

/* 全域應用程式狀態 */
typedef struct {
    HWND            hwnd;
    HINSTANCE       hinst;
    HFONT           font_ui;
    HFONT           font_title;
    HFONT           font_sub;
    HFONT           font_small;
    HBRUSH          br_bg;
    HBRUSH          br_header;

    FinanceDB       db;
    ExchangeRates   rates;
    double          monthly_budget;
    char            db_path[MAX_PATH];
    char            cfg_path[MAX_PATH];

    TransactionList all_list;      /* 完整紀錄 (供近 6 個月趨勢圖) */
    TransactionList view_list;     /* 篩選並遞迴排序後的紀錄 */
    FinanceSummary  summary;
    CategoryStat    cat_stats[CAT_COUNT];
    int             nonzero_cats;
    MonthlyStat     months[RECENT_MONTHS];
    char            scope_label[64];

    int             selected_tx_id;

    /* 控制項 handles */
    HWND hLblTitle, hLblSub;
    HWND hBtnFx, hBtnBudget, hBtnImport, hBtnExport, hBtnSeed;

    HWND hLblDate, hEditDate;
    HWND hLblType, hComboType;
    HWND hLblCat, hComboCat;
    HWND hLblAmt, hEditAmt;
    HWND hLblCur, hComboCur;
    HWND hLblNote, hEditNote;
    HWND hBtnAdd, hBtnUpdate, hBtnDelete;

    HWND hLblFltMonth, hEditFltMonth;
    HWND hLblFltType, hComboFltType;
    HWND hLblFltKw, hEditFltKw;
    HWND hLblSort, hComboSortField, hComboSortDir;
    HWND hBtnApply, hBtnReset;
    HWND hLblFxInfo;

    HWND hListView;
    HWND hStatus;

    RECT chart_area;
} AppState;

static AppState g_app;

/* 字串轉換輔助 */
static void wide_to_utf8(const wchar_t *w, char *out_utf8, int out_size) {
    if (!out_utf8 || out_size <= 0) return;
    if (!w || w[0] == L'\0') {
        out_utf8[0] = '\0';
        return;
    }
    if (WideCharToMultiByte(CP_UTF8, 0, w, -1, out_utf8, out_size, NULL, NULL) <= 0) {
        out_utf8[0] = '\0';
    }
}

static void get_ctrl_utf8(HWND h, char *out_utf8, int out_size) {
    wchar_t wbuf[256];
    GetWindowTextW(h, wbuf, 256);
    wide_to_utf8(wbuf, out_utf8, out_size);
}

static void set_ctrl_utf8(HWND h, const char *utf8) {
    wchar_t wbuf[256];
    charts_utf8_to_wide(utf8 ? utf8 : "", wbuf, 256);
    SetWindowTextW(h, wbuf);
}

static void set_status_utf8(const char *msg_utf8) {
    wchar_t wbuf[256];
    if (!g_app.hStatus) return;
    charts_utf8_to_wide(msg_utf8 ? msg_utf8 : "", wbuf, 256);
    SendMessageW(g_app.hStatus, SB_SETTEXTW, 0, (LPARAM)wbuf);
}

static void get_exe_dir_utf8(char *out_dir, size_t out_size) {
    wchar_t wpath[MAX_PATH];
    wchar_t *slash;
    GetModuleFileNameW(NULL, wpath, MAX_PATH);
    slash = wcsrchr(wpath, L'\\');
    if (slash) *(slash + 1) = L'\0';
    wide_to_utf8(wpath, out_dir, (int)out_size);
}

static void update_fx_label(void) {
    char buf[256];
    snprintf(buf, sizeof(buf),
             "匯率(%s): USD %.2f | JPY %.3f | EUR %.2f | KRW %.4f",
             g_app.rates.is_online ? "即時" : "快取",
             g_app.rates.usd_to_twd,
             g_app.rates.jpy_to_twd,
             g_app.rates.eur_to_twd,
             g_app.rates.krw_to_twd);
    set_ctrl_utf8(g_app.hLblFxInfo, buf);
}

static void populate_listview(void) {
    size_t i;
    SendMessageW(g_app.hListView, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g_app.hListView);

    for (i = 0; i < g_app.view_list.count; i++) {
        const Transaction *tx = &g_app.view_list.items[i];
        LVITEMW lvi;
        wchar_t wbuf[160];
        char orig_buf[64];

        memset(&lvi, 0, sizeof(lvi));
        lvi.mask = LVIF_TEXT | LVIF_PARAM;
        lvi.iItem = (int)i;
        lvi.lParam = (LPARAM)tx->id;

        swprintf(wbuf, 160, L"%d", tx->id);
        lvi.pszText = wbuf;
        ListView_InsertItem(g_app.hListView, &lvi);

        charts_utf8_to_wide(tx->date, wbuf, 160);
        ListView_SetItemText(g_app.hListView, (int)i, 1, wbuf);

        charts_utf8_to_wide(tx_type_to_zh(tx->type), wbuf, 160);
        ListView_SetItemText(g_app.hListView, (int)i, 2, wbuf);

        charts_utf8_to_wide(category_to_zh(tx->category), wbuf, 160);
        ListView_SetItemText(g_app.hListView, (int)i, 3, wbuf);

        if (tx->type == TX_INCOME) {
            swprintf(wbuf, 160, L"+%.0f", tx->amount_twd);
        } else {
            swprintf(wbuf, 160, L"-%.0f", tx->amount_twd);
        }
        ListView_SetItemText(g_app.hListView, (int)i, 4, wbuf);

        snprintf(orig_buf, sizeof(orig_buf), "%s %.2f",
                 tx->currency[0] ? tx->currency : "TWD", tx->original_amount);
        charts_utf8_to_wide(orig_buf, wbuf, 160);
        ListView_SetItemText(g_app.hListView, (int)i, 5, wbuf);

        charts_utf8_to_wide(tx->note, wbuf, 160);
        ListView_SetItemText(g_app.hListView, (int)i, 6, wbuf);
    }

    SendMessageW(g_app.hListView, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_app.hListView, NULL, TRUE);
}

static void refresh_data_and_ui(const char *status_override) {
    FilterCriteria flt;
    int flt_type_sel;
    int sort_field_sel;
    int sort_dir_sel;
    SortField sf;
    int ascending;
    char anchor_month[MAX_MONTH_LEN];

    memset(&flt, 0, sizeof(flt));
    get_ctrl_utf8(g_app.hEditFltMonth, flt.month, sizeof(flt.month));
    get_ctrl_utf8(g_app.hEditFltKw, flt.keyword, sizeof(flt.keyword));

    flt_type_sel = (int)SendMessageW(g_app.hComboFltType, CB_GETCURSEL, 0, 0);
    switch (flt_type_sel) {
        case 1:  flt.type_filter = TX_EXPENSE; break;
        case 2:  flt.type_filter = TX_INCOME;  break;
        default: flt.type_filter = -1;         break;
    }

    /* 查詢全部資料供趨勢圖使用 */
    db_query_tx(&g_app.db, NULL, &g_app.all_list);
    /* 查詢篩選資料供 KPI、圓餅圖與表格使用 */
    db_query_tx(&g_app.db, &flt, &g_app.view_list);

    sort_field_sel = (int)SendMessageW(g_app.hComboSortField, CB_GETCURSEL, 0, 0);
    sort_dir_sel   = (int)SendMessageW(g_app.hComboSortDir, CB_GETCURSEL, 0, 0);
    sf = (sort_field_sel == 1) ? SORT_BY_AMOUNT : SORT_BY_DATE;
    ascending = (sort_dir_sel == 1) ? 1 : 0;

    if (g_app.view_list.count > 1) {
        /* 呼叫自訂遞迴快速排序 (QuickSort) */
        tx_quicksort_recursive(g_app.view_list.items, 0, (int)g_app.view_list.count - 1, sf, ascending);
    }

    if (strlen(flt.month) == 7) {
        strncpy(anchor_month, flt.month, MAX_MONTH_LEN - 1);
        anchor_month[MAX_MONTH_LEN - 1] = '\0';
        snprintf(g_app.scope_label, sizeof(g_app.scope_label), "%s ", flt.month);
    } else {
        get_current_month_str(anchor_month);
        strncpy(g_app.scope_label, "篩選區間", sizeof(g_app.scope_label) - 1);
    }

    calc_summary(&g_app.view_list, g_app.monthly_budget, &g_app.summary);
    calc_expense_categories(&g_app.view_list, g_app.cat_stats, &g_app.nonzero_cats);
    calc_recent_months(&g_app.all_list, anchor_month, g_app.months);

    populate_listview();
    update_fx_label();
    InvalidateRect(g_app.hwnd, &g_app.chart_area, FALSE);

    if (status_override) {
        set_status_utf8(status_override);
    } else {
        char sbuf[256];
        snprintf(sbuf, sizeof(sbuf),
                 "顯示 %zu 筆紀錄 (資料庫共 %zu 筆)  |  收入 $%.0f  支出 $%.0f  結餘 $%.0f  |  匯率更新: %s",
                 g_app.view_list.count, g_app.all_list.count,
                 g_app.summary.total_income, g_app.summary.total_expense, g_app.summary.balance,
                 g_app.rates.updated_at);
        set_status_utf8(sbuf);
    }
}

static int read_form_tx(Transaction *out_tx) {
    char amt_str[64];
    int cur_idx;
    static const char *CURRENCIES[] = { "TWD", "USD", "JPY", "EUR", "KRW" };

    memset(out_tx, 0, sizeof(*out_tx));
    get_ctrl_utf8(g_app.hEditDate, out_tx->date, sizeof(out_tx->date));
    if (!is_valid_date_str(out_tx->date)) {
        MessageBoxW(g_app.hwnd, L"請輸入正確的日期格式（YYYY-MM-DD），例如 2026-12-20。", L"輸入提示", MB_ICONWARNING);
        return 0;
    }

    out_tx->type = (SendMessageW(g_app.hComboType, CB_GETCURSEL, 0, 0) == 1) ? TX_INCOME : TX_EXPENSE;
    out_tx->category = (TxCategory)SendMessageW(g_app.hComboCat, CB_GETCURSEL, 0, 0);
    if (out_tx->category < 0 || out_tx->category >= CAT_COUNT) out_tx->category = CAT_OTHER;

    get_ctrl_utf8(g_app.hEditAmt, amt_str, sizeof(amt_str));
    if (!parse_money(amt_str, &out_tx->original_amount) || out_tx->original_amount <= 0.0) {
        MessageBoxW(g_app.hwnd, L"請輸入大於 0 的金額。", L"輸入提示", MB_ICONWARNING);
        return 0;
    }

    cur_idx = (int)SendMessageW(g_app.hComboCur, CB_GETCURSEL, 0, 0);
    if (cur_idx < 0 || cur_idx > 4) cur_idx = 0;
    strncpy(out_tx->currency, CURRENCIES[cur_idx], MAX_CURRENCY_LEN - 1);

    out_tx->amount_twd = convert_to_twd(out_tx->original_amount, out_tx->currency, &g_app.rates);
    get_ctrl_utf8(g_app.hEditNote, out_tx->note, sizeof(out_tx->note));
    return 1;
}

static void check_budget_warning_for_month(const char *date_str) {
    char month[MAX_MONTH_LEN];
    FilterCriteria flt;
    TransactionList tmp;
    FinanceSummary s;

    if (g_app.monthly_budget <= 0.0 || strlen(date_str) < 7) return;
    strncpy(month, date_str, 7);
    month[7] = '\0';

    memset(&flt, 0, sizeof(flt));
    strncpy(flt.month, month, MAX_MONTH_LEN - 1);
    flt.type_filter = -1;

    tx_list_init(&tmp);
    if (db_query_tx(&g_app.db, &flt, &tmp)) {
        calc_summary(&tmp, g_app.monthly_budget, &s);
        if (s.is_over_budget) {
            wchar_t msg[256];
            wchar_t m_w[16];
            charts_utf8_to_wide(month, m_w, 16);
            swprintf(msg, 256,
                     L"%s 總支出已達 $%.0f，超過每月預算上限 $%.0f（%.1f%%）！",
                     m_w, s.total_expense, g_app.monthly_budget, s.budget_usage_pct);
            MessageBoxW(g_app.hwnd, msg, L"預算超支警示", MB_ICONWARNING);
        }
    }
    tx_list_free(&tmp);
}

static void load_tx_into_form(int tx_id) {
    size_t i;
    for (i = 0; i < g_app.view_list.count; i++) {
        const Transaction *tx = &g_app.view_list.items[i];
        if (tx->id == tx_id) {
            char amt_buf[64];
            int cur_idx = 0;

            g_app.selected_tx_id = tx->id;
            set_ctrl_utf8(g_app.hEditDate, tx->date);
            SendMessageW(g_app.hComboType, CB_SETCURSEL, (tx->type == TX_INCOME) ? 1 : 0, 0);
            SendMessageW(g_app.hComboCat, CB_SETCURSEL, (int)tx->category, 0);
            snprintf(amt_buf, sizeof(amt_buf), "%.2f", tx->original_amount);
            set_ctrl_utf8(g_app.hEditAmt, amt_buf);

            if (strcmp(tx->currency, "USD") == 0) cur_idx = 1;
            else if (strcmp(tx->currency, "JPY") == 0) cur_idx = 2;
            else if (strcmp(tx->currency, "EUR") == 0) cur_idx = 3;
            else if (strcmp(tx->currency, "KRW") == 0) cur_idx = 4;
            SendMessageW(g_app.hComboCur, CB_SETCURSEL, cur_idx, 0);
            set_ctrl_utf8(g_app.hEditNote, tx->note);
            break;
        }
    }
}

/* ============================================================================
 * 預算設定對話視窗 (純 Win32 動態建立，不需 .rc 資源檔)
 * ============================================================================ */
typedef struct {
    int    confirmed;
    double value;
    HWND   hEdit;
} BudgetDlgData;

static LRESULT CALLBACK BudgetDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    BudgetDlgData *data = (BudgetDlgData *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (msg) {
        case WM_CREATE: {
            CREATESTRUCTW *cs = (CREATESTRUCTW *)lParam;
            wchar_t init_buf[64];
            HWND hLbl, hOk, hCancel;
            data = (BudgetDlgData *)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)data);

            hLbl = CreateWindowW(L"STATIC", L"請輸入每月支出預算上限（TWD，輸入 0 表示不限制）：",
                                 WS_CHILD | WS_VISIBLE, 20, 20, 320, 24, hwnd, NULL, g_app.hinst, NULL);
            swprintf(init_buf, 64, L"%.0f", data->value);
            data->hEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", init_buf,
                                          WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                          20, 50, 320, 28, hwnd, (HMENU)ID_DLG_BUDGET_EDIT, g_app.hinst, NULL);
            hOk = CreateWindowW(L"BUTTON", L"儲存設定",
                                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                156, 94, 88, 30, hwnd, (HMENU)ID_DLG_BUDGET_OK, g_app.hinst, NULL);
            hCancel = CreateWindowW(L"BUTTON", L"取消",
                                    WS_CHILD | WS_VISIBLE,
                                    252, 94, 88, 30, hwnd, (HMENU)ID_DLG_BUDGET_CANCEL, g_app.hinst, NULL);

            SendMessageW(hLbl, WM_SETFONT, (WPARAM)g_app.font_ui, TRUE);
            SendMessageW(data->hEdit, WM_SETFONT, (WPARAM)g_app.font_ui, TRUE);
            SendMessageW(hOk, WM_SETFONT, (WPARAM)g_app.font_ui, TRUE);
            SendMessageW(hCancel, WM_SETFONT, (WPARAM)g_app.font_ui, TRUE);
            SetFocus(data->hEdit);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == ID_DLG_BUDGET_OK && data) {
                char buf[64];
                double val;
                get_ctrl_utf8(data->hEdit, buf, sizeof(buf));
                if (!parse_money(buf, &val)) {
                    MessageBoxW(hwnd, L"請輸入非負數字，停用預算請填 0。", L"提示", MB_ICONWARNING);
                    return 0;
                }
                data->value = val;
                data->confirmed = 1;
                DestroyWindow(hwnd);
                return 0;
            } else if (LOWORD(wParam) == ID_DLG_BUDGET_CANCEL) {
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void show_budget_dialog(void) {
    static int registered = 0;
    const wchar_t *cls = L"FinanceBudgetDlgClass";
    BudgetDlgData data;
    RECT pr;
    int w = 376, h = 172, x, y;
    HWND hdlg;
    MSG msg;

    if (!registered) {
        WNDCLASSW wc = {0};
        wc.lpfnWndProc = BudgetDlgProc;
        wc.hInstance = g_app.hinst;
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = cls;
        RegisterClassW(&wc);
        registered = 1;
    }

    data.confirmed = 0;
    data.value = g_app.monthly_budget;
    data.hEdit = NULL;

    GetWindowRect(g_app.hwnd, &pr);
    x = pr.left + ((pr.right - pr.left) - w) / 2;
    y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    hdlg = CreateWindowExW(WS_EX_DLGMODALFRAME, cls, L"每月預算設定",
                           WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                           x, y, w, h, g_app.hwnd, NULL, g_app.hinst, &data);
    EnableWindow(g_app.hwnd, FALSE);

    while (IsWindow(hdlg) && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            DestroyWindow(hdlg);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    EnableWindow(g_app.hwnd, TRUE);
    SetForegroundWindow(g_app.hwnd);

    if (data.confirmed) {
        if (!db_set_budget(&g_app.db, data.value)) {
            MessageBoxW(g_app.hwnd, L"預算寫入失敗，保留原設定。", L"錯誤", MB_ICONERROR);
            return;
        }
        g_app.monthly_budget = data.value;
        refresh_data_and_ui(save_budget_config(g_app.cfg_path, data.value)
            ? "已更新每月預算上限並同步寫入資料庫與設定檔。"
            : "預算已存入資料庫，但設定檔寫入失敗。");
    }
}

/* ============================================================================
 * 按鈕動作處理
 * ============================================================================ */
static void on_update_fx(void) {
    ExchangeRates fresh;
    char err[256] = {0};
    HCURSOR old_cur = SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_WAIT));

    set_status_utf8("正在透過 libcurl + cJSON 連線取得最新即時匯率...");
    UpdateWindow(g_app.hwnd);

    if (fx_fetch_latest_rates(&fresh, err, sizeof(err))) {
        g_app.rates = fresh;
        db_save_fx_rates(&g_app.db, &g_app.rates);
        SetCursor(old_cur);
        refresh_data_and_ui("即時匯率更新成功，已寫入 SQLite 本地快取！");
        {
            wchar_t msg[256];
            swprintf(msg, 256,
                     L"匯率更新成功！（資料來源：open.er-api.com）\n\n"
                     L"1 USD = %.2f TWD\n"
                     L"1 JPY = %.4f TWD\n"
                     L"1 EUR = %.2f TWD\n"
                     L"1 KRW = %.4f TWD",
                     fresh.usd_to_twd, fresh.jpy_to_twd, fresh.eur_to_twd, fresh.krw_to_twd);
            MessageBoxW(g_app.hwnd, msg, L"即時匯率更新成功", MB_ICONINFORMATION);
        }
    } else {
        wchar_t werr[300];
        SetCursor(old_cur);
        charts_utf8_to_wide(err, werr, 300);
        set_status_utf8("匯率更新失敗，繼續使用本地快取或預設匯率。");
        {
            wchar_t msg[384];
            swprintf(msg, 384, L"無法取得即時匯率，將繼續使用目前匯率。\n\n原因：%s", werr);
            MessageBoxW(g_app.hwnd, msg, L"匯率連線提示", MB_ICONWARNING);
        }
    }
}

static void on_export_csv(void) {
    OPENFILENAMEW ofn;
    wchar_t path_w[MAX_PATH] = L"finance_export.csv";
    char path_utf8[MAX_PATH * 2];

    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_app.hwnd;
    ofn.lpstrFilter = L"CSV 報表檔 (*.csv)\0*.csv\0所有檔案 (*.*)\0*.*\0";
    ofn.lpstrFile = path_w;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"csv";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (GetSaveFileNameW(&ofn)) {
        wide_to_utf8(path_w, path_utf8, sizeof(path_utf8));
        if (export_transactions_csv(path_utf8, &g_app.view_list)) {
            set_status_utf8("已成功匯出 CSV 報表（含 UTF-8 BOM，Excel 開啟中文不亂碼）。");
            MessageBoxW(g_app.hwnd, L"CSV 匯出成功！", L"匯出完成", MB_ICONINFORMATION);
        } else {
            MessageBoxW(g_app.hwnd, L"匯出 CSV 失敗，請確認檔案未被其他程式佔用。", L"錯誤", MB_ICONERROR);
        }
    }
}

static void on_import_csv(void) {
    OPENFILENAMEW ofn;
    wchar_t path_w[MAX_PATH] = L"";
    char path_utf8[MAX_PATH * 2];

    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_app.hwnd;
    ofn.lpstrFilter = L"CSV 報表檔 (*.csv)\0*.csv\0所有檔案 (*.*)\0*.*\0";
    ofn.lpstrFile = path_w;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (GetOpenFileNameW(&ofn)) {
        TransactionList tmp;
        int skipped = 0;
        int imported;
        size_t i;
        int saved = 0;

        wide_to_utf8(path_w, path_utf8, sizeof(path_utf8));
        tx_list_init(&tmp);
        imported = import_transactions_csv(path_utf8, &tmp, &g_app.rates, &skipped);
        if (imported < 0) {
            tx_list_free(&tmp);
            MessageBoxW(g_app.hwnd, L"無法讀取 CSV 檔案。", L"匯入錯誤", MB_ICONERROR);
            return;
        }

        if (sqlite3_exec(g_app.db.conn, "BEGIN TRANSACTION;", NULL, NULL, NULL) != SQLITE_OK) {
            tx_list_free(&tmp);
            MessageBoxW(g_app.hwnd, L"無法開始匯入，請稍後再試。", L"匯入錯誤", MB_ICONERROR);
            return;
        }
        for (i = 0; i < tmp.count; i++) {
            if (!db_insert_tx(&g_app.db, &tmp.items[i], NULL)) break;
            saved++;
        }
        if (saved != imported || sqlite3_exec(g_app.db.conn, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
            sqlite3_exec(g_app.db.conn, "ROLLBACK;", NULL, NULL, NULL);
            tx_list_free(&tmp);
            MessageBoxW(g_app.hwnd, L"資料庫寫入失敗，已取消本次匯入。", L"匯入錯誤", MB_ICONERROR);
            return;
        }
        tx_list_free(&tmp);

        {
            wchar_t msg[160];
            swprintf(msg, 160, L"CSV 匯入完成！\n成功匯入：%d 筆\n略過無效列：%d 筆", saved, skipped);
            refresh_data_and_ui("已完成 CSV 匯入並更新資料庫。");
            MessageBoxW(g_app.hwnd, msg, L"匯入結果", MB_ICONINFORMATION);
        }
    }
}

/* ============================================================================
 * 介面建立與動態排版
 * ============================================================================ */
static void layout_controls(int cw, int ch) {
    int pad = 16;
    int header_h = 56;
    int status_h = 24;
    int chart_top = header_h + 12;
    int chart_h = 310;
    int row1_y, row2_y, list_top, list_h;
    int right_x;

    if (cw < 900) cw = 900;
    if (ch < 600) ch = 600;

    /* 標題列 */
    MoveWindow(g_app.hLblTitle, pad, 8, 420, 26, TRUE);
    MoveWindow(g_app.hLblSub, pad, 32, 480, 18, TRUE);

    right_x = cw - pad;
    MoveWindow(g_app.hBtnSeed,   right_x - 86,  13, 86, 30, TRUE); right_x -= 94;
    MoveWindow(g_app.hBtnExport, right_x - 82,  13, 82, 30, TRUE); right_x -= 90;
    MoveWindow(g_app.hBtnImport, right_x - 82,  13, 82, 30, TRUE); right_x -= 90;
    MoveWindow(g_app.hBtnBudget, right_x - 82,  13, 82, 30, TRUE); right_x -= 90;
    MoveWindow(g_app.hBtnFx,     right_x - 88,  13, 88, 30, TRUE);

    /* 圖表區 */
    g_app.chart_area.left = pad;
    g_app.chart_area.top = chart_top;
    g_app.chart_area.right = cw - pad;
    g_app.chart_area.bottom = chart_top + chart_h;

    /* 第 1 列: 新增/編輯表單 */
    row1_y = g_app.chart_area.bottom + 14;
    {
        int x = pad;
        int note_w;
        int btn_total = 78 * 3 + 12;
        MoveWindow(g_app.hLblDate,   x, row1_y + 5, 34, 20, TRUE); x += 34;
        MoveWindow(g_app.hEditDate,  x, row1_y + 1, 90, 24, TRUE); x += 98;

        MoveWindow(g_app.hLblType,   x, row1_y + 5, 34, 20, TRUE); x += 34;
        MoveWindow(g_app.hComboType, x, row1_y + 1, 66, 120, TRUE); x += 74;

        MoveWindow(g_app.hLblCat,    x, row1_y + 5, 34, 20, TRUE); x += 34;
        MoveWindow(g_app.hComboCat,  x, row1_y + 1, 78, 220, TRUE); x += 86;

        MoveWindow(g_app.hLblAmt,    x, row1_y + 5, 34, 20, TRUE); x += 34;
        MoveWindow(g_app.hEditAmt,   x, row1_y + 1, 82, 24, TRUE); x += 90;

        MoveWindow(g_app.hLblCur,    x, row1_y + 5, 34, 20, TRUE); x += 34;
        MoveWindow(g_app.hComboCur,  x, row1_y + 1, 64, 150, TRUE); x += 72;

        MoveWindow(g_app.hLblNote,   x, row1_y + 5, 34, 20, TRUE); x += 34;
        note_w = (cw - pad - btn_total - 10) - x;
        if (note_w < 100) note_w = 100;
        MoveWindow(g_app.hEditNote,  x, row1_y + 1, note_w, 24, TRUE);

        x = cw - pad - btn_total;
        MoveWindow(g_app.hBtnAdd,    x, row1_y, 78, 27, TRUE); x += 84;
        MoveWindow(g_app.hBtnUpdate, x, row1_y, 78, 27, TRUE); x += 84;
        MoveWindow(g_app.hBtnDelete, x, row1_y, 78, 27, TRUE);
    }

    /* 第 2 列: 篩選與排序列 */
    row2_y = row1_y + 34;
    {
        int x = pad;
        int fx_x;
        MoveWindow(g_app.hLblFltMonth,    x, row2_y + 5, 38, 20, TRUE); x += 38;
        MoveWindow(g_app.hEditFltMonth,   x, row2_y + 1, 74, 24, TRUE); x += 82;

        MoveWindow(g_app.hLblFltType,     x, row2_y + 5, 34, 20, TRUE); x += 34;
        MoveWindow(g_app.hComboFltType,   x, row2_y + 1, 66, 120, TRUE); x += 74;

        MoveWindow(g_app.hLblFltKw,       x, row2_y + 5, 44, 20, TRUE); x += 44;
        MoveWindow(g_app.hEditFltKw,      x, row2_y + 1, 110, 24, TRUE); x += 118;

        MoveWindow(g_app.hLblSort,        x, row2_y + 5, 34, 20, TRUE); x += 34;
        MoveWindow(g_app.hComboSortField, x, row2_y + 1, 66, 120, TRUE); x += 72;
        MoveWindow(g_app.hComboSortDir,   x, row2_y + 1, 62, 120, TRUE); x += 70;

        MoveWindow(g_app.hBtnApply,       x, row2_y, 68, 26, TRUE); x += 74;
        MoveWindow(g_app.hBtnReset,       x, row2_y, 68, 26, TRUE); x += 80;

        fx_x = x;
        if (cw - pad - fx_x > 120) {
            MoveWindow(g_app.hLblFxInfo, fx_x, row2_y + 5, cw - pad - fx_x, 20, TRUE);
            ShowWindow(g_app.hLblFxInfo, SW_SHOW);
        } else {
            ShowWindow(g_app.hLblFxInfo, SW_HIDE);
        }
    }

    /* 交易明細表格 */
    list_top = row2_y + 34;
    list_h = ch - status_h - list_top - 8;
    if (list_h < 100) list_h = 100;
    MoveWindow(g_app.hListView, pad, list_top, cw - pad * 2, list_h, TRUE);

    /* 調整備註欄寬度填滿表格 */
    {
        int fixed_w = 52 + 96 + 64 + 80 + 100 + 120 + 26;
        int note_col_w = (cw - pad * 2) - fixed_w;
        if (note_col_w < 160) note_col_w = 160;
        ListView_SetColumnWidth(g_app.hListView, 6, note_col_w);
    }

    SendMessageW(g_app.hStatus, WM_SIZE, 0, 0);
}

static void create_controls(HWND hwnd) {
    int i;
    char today[MAX_DATE_LEN];
    char cur_month[MAX_MONTH_LEN];
    static const wchar_t *CURRENCIES[] = { L"TWD", L"USD", L"JPY", L"EUR", L"KRW" };
    LVCOLUMNW lvc;

    g_app.font_ui = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft JhengHei UI");
    g_app.font_title = CreateFontW(-19, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft JhengHei UI");
    g_app.font_sub = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft JhengHei UI");
    g_app.font_small = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft JhengHei UI");
    g_app.br_bg = CreateSolidBrush(CLR_APP_BG);
    g_app.br_header = CreateSolidBrush(CLR_HEADER_BG);

    /* Header */
    g_app.hLblTitle = CreateWindowW(L"STATIC", L"個人記帳與收支可視化工具", WS_CHILD | WS_VISIBLE,
                                    0, 0, 10, 10, hwnd, NULL, g_app.hinst, NULL);
    g_app.hLblSub = CreateWindowW(L"STATIC", L"C 語言 × Win32 API × SQLite × libcurl / cJSON", WS_CHILD | WS_VISIBLE,
                                  0, 0, 10, 10, hwnd, NULL, g_app.hinst, NULL);

    g_app.hBtnFx     = CreateWindowW(L"BUTTON", L"更新匯率", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, (HMENU)ID_BTN_UPDATE_FX, g_app.hinst, NULL);
    g_app.hBtnBudget = CreateWindowW(L"BUTTON", L"預算設定", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, (HMENU)ID_BTN_BUDGET, g_app.hinst, NULL);
    g_app.hBtnImport = CreateWindowW(L"BUTTON", L"匯入 CSV", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, (HMENU)ID_BTN_IMPORT_CSV, g_app.hinst, NULL);
    g_app.hBtnExport = CreateWindowW(L"BUTTON", L"匯出 CSV", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, (HMENU)ID_BTN_EXPORT_CSV, g_app.hinst, NULL);
    g_app.hBtnSeed   = CreateWindowW(L"BUTTON", L"載入範例", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, (HMENU)ID_BTN_SEED_DEMO, g_app.hinst, NULL);

    /* Entry Row */
    g_app.hLblDate   = CreateWindowW(L"STATIC", L"日期", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, NULL, g_app.hinst, NULL);
    g_app.hEditDate  = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, hwnd, (HMENU)ID_EDIT_DATE, g_app.hinst, NULL);

    g_app.hLblType   = CreateWindowW(L"STATIC", L"類型", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, NULL, g_app.hinst, NULL);
    g_app.hComboType = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 0, 0, 10, 10, hwnd, (HMENU)ID_COMBO_TYPE, g_app.hinst, NULL);
    SendMessageW(g_app.hComboType, CB_ADDSTRING, 0, (LPARAM)L"支出");
    SendMessageW(g_app.hComboType, CB_ADDSTRING, 0, (LPARAM)L"收入");
    SendMessageW(g_app.hComboType, CB_SETCURSEL, 0, 0);

    g_app.hLblCat    = CreateWindowW(L"STATIC", L"分類", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, NULL, g_app.hinst, NULL);
    g_app.hComboCat  = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 0, 0, 10, 10, hwnd, (HMENU)ID_COMBO_CATEGORY, g_app.hinst, NULL);
    for (i = 0; i < CAT_COUNT; i++) {
        wchar_t cat_w[32];
        charts_utf8_to_wide(category_to_zh((TxCategory)i), cat_w, 32);
        SendMessageW(g_app.hComboCat, CB_ADDSTRING, 0, (LPARAM)cat_w);
    }
    SendMessageW(g_app.hComboCat, CB_SETCURSEL, 0, 0);

    g_app.hLblAmt    = CreateWindowW(L"STATIC", L"金額", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, NULL, g_app.hinst, NULL);
    g_app.hEditAmt   = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, hwnd, (HMENU)ID_EDIT_AMOUNT, g_app.hinst, NULL);

    g_app.hLblCur    = CreateWindowW(L"STATIC", L"幣別", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, NULL, g_app.hinst, NULL);
    g_app.hComboCur  = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 0, 0, 10, 10, hwnd, (HMENU)ID_COMBO_CURRENCY, g_app.hinst, NULL);
    for (i = 0; i < 5; i++) {
        SendMessageW(g_app.hComboCur, CB_ADDSTRING, 0, (LPARAM)CURRENCIES[i]);
    }
    SendMessageW(g_app.hComboCur, CB_SETCURSEL, 0, 0);

    g_app.hLblNote   = CreateWindowW(L"STATIC", L"備註", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, NULL, g_app.hinst, NULL);
    g_app.hEditNote  = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, hwnd, (HMENU)ID_EDIT_NOTE, g_app.hinst, NULL);

    g_app.hBtnAdd    = CreateWindowW(L"BUTTON", L"新增紀錄", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 0, 0, 10, 10, hwnd, (HMENU)ID_BTN_ADD, g_app.hinst, NULL);
    g_app.hBtnUpdate = CreateWindowW(L"BUTTON", L"更新選取", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, (HMENU)ID_BTN_UPDATE, g_app.hinst, NULL);
    g_app.hBtnDelete = CreateWindowW(L"BUTTON", L"刪除選取", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, (HMENU)ID_BTN_DELETE, g_app.hinst, NULL);

    /* Filter Row */
    g_app.hLblFltMonth  = CreateWindowW(L"STATIC", L"月份", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, NULL, g_app.hinst, NULL);
    g_app.hEditFltMonth = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, hwnd, (HMENU)ID_EDIT_FLT_MONTH, g_app.hinst, NULL);

    g_app.hLblFltType   = CreateWindowW(L"STATIC", L"篩選", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, NULL, g_app.hinst, NULL);
    g_app.hComboFltType = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 0, 0, 10, 10, hwnd, (HMENU)ID_COMBO_FLT_TYPE, g_app.hinst, NULL);
    SendMessageW(g_app.hComboFltType, CB_ADDSTRING, 0, (LPARAM)L"全部");
    SendMessageW(g_app.hComboFltType, CB_ADDSTRING, 0, (LPARAM)L"支出");
    SendMessageW(g_app.hComboFltType, CB_ADDSTRING, 0, (LPARAM)L"收入");
    SendMessageW(g_app.hComboFltType, CB_SETCURSEL, 0, 0);

    g_app.hLblFltKw  = CreateWindowW(L"STATIC", L"關鍵字", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, NULL, g_app.hinst, NULL);
    g_app.hEditFltKw = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, hwnd, (HMENU)ID_EDIT_FLT_KW, g_app.hinst, NULL);

    g_app.hLblSort        = CreateWindowW(L"STATIC", L"排序", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, NULL, g_app.hinst, NULL);
    g_app.hComboSortField = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 0, 0, 10, 10, hwnd, (HMENU)ID_COMBO_SORT_FIELD, g_app.hinst, NULL);
    SendMessageW(g_app.hComboSortField, CB_ADDSTRING, 0, (LPARAM)L"日期");
    SendMessageW(g_app.hComboSortField, CB_ADDSTRING, 0, (LPARAM)L"金額");
    SendMessageW(g_app.hComboSortField, CB_SETCURSEL, 0, 0);

    g_app.hComboSortDir = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 0, 0, 10, 10, hwnd, (HMENU)ID_COMBO_SORT_DIR, g_app.hinst, NULL);
    SendMessageW(g_app.hComboSortDir, CB_ADDSTRING, 0, (LPARAM)L"遞減");
    SendMessageW(g_app.hComboSortDir, CB_ADDSTRING, 0, (LPARAM)L"遞增");
    SendMessageW(g_app.hComboSortDir, CB_SETCURSEL, 0, 0);

    g_app.hBtnApply  = CreateWindowW(L"BUTTON", L"套用篩選", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, (HMENU)ID_BTN_APPLY_FILTER, g_app.hinst, NULL);
    g_app.hBtnReset  = CreateWindowW(L"BUTTON", L"全部顯示", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, (HMENU)ID_BTN_RESET_FILTER, g_app.hinst, NULL);
    g_app.hLblFxInfo = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_RIGHT, 0, 0, 10, 10, hwnd, (HMENU)ID_LBL_FX_INFO, g_app.hinst, NULL);

    /* ListView */
    g_app.hListView = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        0, 0, 10, 10, hwnd, (HMENU)ID_LISTVIEW, g_app.hinst, NULL
    );
    ListView_SetExtendedListViewStyle(g_app.hListView,
        LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);

    memset(&lvc, 0, sizeof(lvc));
    lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
    {
        struct { const wchar_t *name; int width; int fmt; } cols[] = {
            { L"ID",          52,  LVCFMT_CENTER },
            { L"日期",        96,  LVCFMT_CENTER },
            { L"類型",        64,  LVCFMT_CENTER },
            { L"分類",        80,  LVCFMT_CENTER },
            { L"金額 (TWD)", 100,  LVCFMT_RIGHT  },
            { L"原幣別/金額",120,  LVCFMT_RIGHT  },
            { L"備註",       300,  LVCFMT_LEFT   }
        };
        for (i = 0; i < 7; i++) {
            lvc.pszText = (LPWSTR)cols[i].name;
            lvc.cx = cols[i].width;
            lvc.fmt = cols[i].fmt;
            ListView_InsertColumn(g_app.hListView, i, &lvc);
        }
    }

    /* StatusBar */
    g_app.hStatus = CreateWindowExW(0, STATUSCLASSNAMEW, L"",
                                    WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
                                    0, 0, 0, 0, hwnd, (HMENU)ID_STATUSBAR, g_app.hinst, NULL);

    /* 套用字型 */
    {
        HWND all_ctrls[] = {
            g_app.hBtnFx, g_app.hBtnBudget, g_app.hBtnImport, g_app.hBtnExport, g_app.hBtnSeed,
            g_app.hLblDate, g_app.hEditDate, g_app.hLblType, g_app.hComboType,
            g_app.hLblCat, g_app.hComboCat, g_app.hLblAmt, g_app.hEditAmt,
            g_app.hLblCur, g_app.hComboCur, g_app.hLblNote, g_app.hEditNote,
            g_app.hBtnAdd, g_app.hBtnUpdate, g_app.hBtnDelete,
            g_app.hLblFltMonth, g_app.hEditFltMonth, g_app.hLblFltType, g_app.hComboFltType,
            g_app.hLblFltKw, g_app.hEditFltKw, g_app.hLblSort, g_app.hComboSortField,
            g_app.hComboSortDir, g_app.hBtnApply, g_app.hBtnReset,
            g_app.hListView, g_app.hStatus
        };
        size_t k;
        for (k = 0; k < sizeof(all_ctrls) / sizeof(all_ctrls[0]); k++) {
            SendMessageW(all_ctrls[k], WM_SETFONT, (WPARAM)g_app.font_ui, TRUE);
        }
    }
    SendMessageW(g_app.hLblTitle, WM_SETFONT, (WPARAM)g_app.font_title, TRUE);
    SendMessageW(g_app.hLblSub, WM_SETFONT, (WPARAM)g_app.font_sub, TRUE);
    SendMessageW(g_app.hLblFxInfo, WM_SETFONT, (WPARAM)g_app.font_small, TRUE);

    /* 預設填入今日日期與當月篩選 */
    get_today_date_str(today);
    get_current_month_str(cur_month);
    set_ctrl_utf8(g_app.hEditDate, today);
    set_ctrl_utf8(g_app.hEditFltMonth, cur_month);
}

/* ============================================================================
 * Win32 主視窗訊息迴圈 (switch-case 事件分派)
 * ============================================================================ */
static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            char exe_dir[MAX_PATH];
            RECT cr;
            g_app.hwnd = hwnd;
            tx_list_init(&g_app.all_list);
            tx_list_init(&g_app.view_list);
            fx_rates_init_default(&g_app.rates);
            g_app.monthly_budget = 30000.0;
            g_app.selected_tx_id = -1;

            get_exe_dir_utf8(exe_dir, sizeof(exe_dir));
            snprintf(g_app.db_path, sizeof(g_app.db_path), "%sfinance.db", exe_dir);
            snprintf(g_app.cfg_path, sizeof(g_app.cfg_path), "%sconfig.ini", exe_dir);

            wchar_t db_file[MAX_PATH];
            charts_utf8_to_wide(g_app.db_path, db_file, MAX_PATH);
            int new_db = GetFileAttributesW(db_file) == INVALID_FILE_ATTRIBUTES &&
                         GetLastError() == ERROR_FILE_NOT_FOUND;
            if (!db_open(&g_app.db, g_app.db_path)) {
                MessageBoxW(hwnd, L"無法初始化 SQLite 資料庫 finance.db。", L"嚴重錯誤", MB_ICONERROR);
                return -1;
            }

            if (!db_get_budget(&g_app.db, &g_app.monthly_budget)) {
                double cfg_budget = 0.0;
                if (load_budget_config(g_app.cfg_path, &cfg_budget)) {
                    g_app.monthly_budget = cfg_budget;
                    db_set_budget(&g_app.db, cfg_budget);
                }
            }
            db_load_fx_rates(&g_app.db, &g_app.rates);

            /* 首次執行自動載入展示用資料，讓介面與圖表立刻完整呈現 */
            if (new_db && db_count_all_tx(&g_app.db) == 0) {
                db_seed_demo_data(&g_app.db, &g_app.rates);
            }

            create_controls(hwnd);
            GetClientRect(hwnd, &cr);
            layout_controls(cr.right - cr.left, cr.bottom - cr.top);
            refresh_data_and_ui(NULL);
            return 0;
        }

        case WM_GETMINMAXINFO: {
            MINMAXINFO *mmi = (MINMAXINFO *)lParam;
            mmi->ptMinTrackSize.x = 1120;
            mmi->ptMinTrackSize.y = 700;
            return 0;
        }

        case WM_SIZE:
            layout_controls(LOWORD(lParam), HIWORD(lParam));
            InvalidateRect(hwnd, NULL, TRUE);
            return 0;

        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wParam;
            HWND hctrl = (HWND)lParam;
            if (hctrl == g_app.hLblTitle) {
                SetTextColor(hdc, RGB(255, 255, 255));
                SetBkColor(hdc, CLR_HEADER_BG);
                return (LRESULT)g_app.br_header;
            }
            if (hctrl == g_app.hLblSub) {
                SetTextColor(hdc, RGB(191, 219, 254));
                SetBkColor(hdc, CLR_HEADER_BG);
                return (LRESULT)g_app.br_header;
            }
            if (hctrl == g_app.hLblFxInfo) {
                SetTextColor(hdc, RGB(37, 99, 235));
            } else {
                SetTextColor(hdc, RGB(51, 65, 85));
            }
            SetBkColor(hdc, CLR_APP_BG);
            return (LRESULT)g_app.br_bg;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT cr, hdr;

            GetClientRect(hwnd, &cr);
            FillRect(hdc, &cr, g_app.br_bg);

            hdr.left = 0; hdr.top = 0; hdr.right = cr.right; hdr.bottom = 56;
            FillRect(hdc, &hdr, g_app.br_header);

            charts_draw_dashboard(
                hdc,
                &g_app.chart_area,
                &g_app.summary,
                g_app.cat_stats,
                g_app.nonzero_cats,
                g_app.months,
                g_app.scope_label
            );

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_NOTIFY: {
            NMHDR *nm = (NMHDR *)lParam;
            if (nm->idFrom == ID_LISTVIEW && nm->code == LVN_ITEMCHANGED) {
                NMLISTVIEW *pnmv = (NMLISTVIEW *)lParam;
                if ((pnmv->uNewState & LVIS_SELECTED) && !(pnmv->uOldState & LVIS_SELECTED)) {
                    load_tx_into_form((int)pnmv->lParam);
                }
            } else if (nm->idFrom == ID_LISTVIEW && nm->code == NM_CUSTOMDRAW) {
                NMLVCUSTOMDRAW *cd = (NMLVCUSTOMDRAW *)lParam;
                if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
                    return CDRF_NOTIFYITEMDRAW;
                }
                if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                    return CDRF_NOTIFYSUBITEMDRAW;
                }
                if (cd->nmcd.dwDrawStage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM)) {
                    if (cd->iSubItem == 4) {
                        size_t idx = (size_t)cd->nmcd.dwItemSpec;
                        if (idx < g_app.view_list.count) {
                            cd->clrText = (g_app.view_list.items[idx].type == TX_INCOME)
                                ? RGB(16, 185, 129) : RGB(220, 38, 38);
                        }
                    } else {
                        cd->clrText = RGB(30, 41, 59);
                    }
                    return CDRF_NEWFONT;
                }
            }
            break;
        }

        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case ID_BTN_UPDATE_FX:
                    on_update_fx();
                    return 0;

                case ID_BTN_BUDGET:
                    show_budget_dialog();
                    return 0;

                case ID_BTN_IMPORT_CSV:
                    on_import_csv();
                    return 0;

                case ID_BTN_EXPORT_CSV:
                    on_export_csv();
                    return 0;

                case ID_BTN_SEED_DEMO:
                    if (MessageBoxW(hwnd, L"是否再載入一組近 6 個月的展示用範例資料？",
                                    L"載入範例資料", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                        int n = db_seed_demo_data(&g_app.db, &g_app.rates);
                        char sbuf[128];
                        snprintf(sbuf, sizeof(sbuf), "已新增 %d 筆展示範例資料。", n);
                        refresh_data_and_ui(sbuf);
                    }
                    return 0;

                case ID_BTN_ADD: {
                    Transaction tx;
                    int new_id = 0;
                    if (!read_form_tx(&tx)) return 0;
                    if (db_insert_tx(&g_app.db, &tx, &new_id)) {
                        set_ctrl_utf8(g_app.hEditAmt, "");
                        set_ctrl_utf8(g_app.hEditNote, "");
                        g_app.selected_tx_id = -1;
                        refresh_data_and_ui("已成功新增一筆記帳紀錄至 SQLite 資料庫。");
                        if (tx.type == TX_EXPENSE) {
                            check_budget_warning_for_month(tx.date);
                        }
                    } else {
                        MessageBoxW(hwnd, L"寫入資料庫失敗。", L"錯誤", MB_ICONERROR);
                    }
                    return 0;
                }

                case ID_BTN_UPDATE: {
                    Transaction tx;
                    if (g_app.selected_tx_id <= 0) {
                        MessageBoxW(hwnd, L"請先在下方表格點選一筆要更新的紀錄。", L"提示", MB_ICONINFORMATION);
                        return 0;
                    }
                    if (!read_form_tx(&tx)) return 0;
                    tx.id = g_app.selected_tx_id;
                    if (db_update_tx(&g_app.db, &tx)) {
                        refresh_data_and_ui("已成功更新選取的記帳紀錄。");
                        if (tx.type == TX_EXPENSE) {
                            check_budget_warning_for_month(tx.date);
                        }
                    } else {
                        MessageBoxW(hwnd, L"更新資料庫紀錄失敗。", L"錯誤", MB_ICONERROR);
                    }
                    return 0;
                }

                case ID_BTN_DELETE:
                    if (g_app.selected_tx_id <= 0) {
                        MessageBoxW(hwnd, L"請先在下方表格點選一筆要刪除的紀錄。", L"提示", MB_ICONINFORMATION);
                        return 0;
                    }
                    if (MessageBoxW(hwnd, L"確定要刪除這筆記帳紀錄嗎？", L"確認刪除",
                                    MB_YESNO | MB_ICONQUESTION) == IDYES) {
                        if (db_delete_tx(&g_app.db, g_app.selected_tx_id)) {
                            g_app.selected_tx_id = -1;
                            refresh_data_and_ui("已刪除選取的紀錄。");
                        } else {
                            MessageBoxW(hwnd, L"刪除失敗。", L"錯誤", MB_ICONERROR);
                        }
                    }
                    return 0;

                case ID_BTN_APPLY_FILTER:
                    refresh_data_and_ui(NULL);
                    return 0;

                case ID_BTN_RESET_FILTER:
                    set_ctrl_utf8(g_app.hEditFltMonth, "");
                    set_ctrl_utf8(g_app.hEditFltKw, "");
                    SendMessageW(g_app.hComboFltType, CB_SETCURSEL, 0, 0);
                    SendMessageW(g_app.hComboSortField, CB_SETCURSEL, 0, 0);
                    SendMessageW(g_app.hComboSortDir, CB_SETCURSEL, 0, 0);
                    refresh_data_and_ui("已顯示全部紀錄（取消所有篩選條件）。");
                    return 0;

                case ID_COMBO_SORT_FIELD:
                case ID_COMBO_SORT_DIR:
                case ID_COMBO_FLT_TYPE:
                    if (HIWORD(wParam) == CBN_SELCHANGE) {
                        refresh_data_and_ui(NULL);
                    }
                    return 0;
            }
            break;

        case WM_DESTROY:
            db_close(&g_app.db);
            tx_list_free(&g_app.all_list);
            tx_list_free(&g_app.view_list);
            if (g_app.font_ui) DeleteObject(g_app.font_ui);
            if (g_app.font_title) DeleteObject(g_app.font_title);
            if (g_app.font_sub) DeleteObject(g_app.font_sub);
            if (g_app.font_small) DeleteObject(g_app.font_small);
            if (g_app.br_bg) DeleteObject(g_app.br_bg);
            if (g_app.br_header) DeleteObject(g_app.br_header);
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int ui_run(HINSTANCE hInstance, int nCmdShow) {
    const wchar_t *class_name = L"PersonalFinanceWin32Main";
    WNDCLASSEXW wc;
    INITCOMMONCONTROLSEX icex;
    HWND hwnd;
    MSG msg;

    memset(&g_app, 0, sizeof(g_app));
    g_app.hinst = hInstance;

    icex.dwSize = sizeof(icex);
    icex.dwICC = ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icex);

    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hIcon = LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);
    wc.hbrBackground = NULL; /* 由 WM_PAINT 繪製避免閃爍 */
    wc.lpszClassName = class_name;

    if (!RegisterClassExW(&wc)) {
        return 1;
    }

    hwnd = CreateWindowExW(
        0,
        class_name,
        L"桌面端個人記帳與收支可視化工具",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1240, 770,
        NULL, NULL, hInstance, NULL
    );

    if (!hwnd) {
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}
