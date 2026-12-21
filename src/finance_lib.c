#include "finance_lib.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* ============================================================================
 * 內部輔助: Windows UTF-8 檔名開檔 (支援中文路徑)
 * ============================================================================ */
static FILE *open_file_utf8(const char *path_utf8, const char *mode) {
#ifdef _WIN32
    wchar_t wpath[MAX_PATH * 2];
    wchar_t wmode[16];
    if (!path_utf8 || !mode) return NULL;
    if (MultiByteToWideChar(CP_UTF8, 0, path_utf8, -1, wpath, (int)(sizeof(wpath) / sizeof(wpath[0]))) <= 0) {
        return NULL;
    }
    if (MultiByteToWideChar(CP_UTF8, 0, mode, -1, wmode, (int)(sizeof(wmode) / sizeof(wmode[0]))) <= 0) {
        return NULL;
    }
    return _wfopen(wpath, wmode);
#else
    return fopen(path_utf8, mode);
#endif
}

/* ============================================================================
 * 課堂技術一: 動態陣列 + struct + pointer
 * ============================================================================ */
void tx_list_init(TransactionList *list) {
    if (!list) return;
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

void tx_list_clear(TransactionList *list) {
    if (!list) return;
    list->count = 0;
}

void tx_list_free(TransactionList *list) {
    if (!list) return;
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

int tx_list_push(TransactionList *list, const Transaction *tx) {
    if (!list || !tx) return 0;

    if (list->count >= list->capacity) {
        size_t new_cap = (list->capacity == 0) ? 32 : list->capacity * 2;
        Transaction *new_buf = (Transaction *)realloc(list->items, new_cap * sizeof(Transaction));
        if (!new_buf) return 0;
        list->items = new_buf;
        list->capacity = new_cap;
    }

    /* 使用指標寫入新元素 */
    *(list->items + list->count) = *tx;
    list->count++;
    return 1;
}

/* ============================================================================
 * 課堂技術三 (部分 A): switch-case 分類與幣別轉換
 * ============================================================================ */
const char *category_to_zh(TxCategory cat) {
    switch (cat) {
        case CAT_FOOD:          return "飲食";
        case CAT_TRANSPORT:     return "交通";
        case CAT_ENTERTAINMENT: return "娛樂";
        case CAT_SHOPPING:      return "購物";
        case CAT_MEDICAL:       return "醫療";
        case CAT_EDUCATION:     return "教育";
        case CAT_HOUSING:       return "居住";
        case CAT_SALARY:        return "薪資";
        case CAT_BONUS:         return "獎金";
        case CAT_INVESTMENT:    return "投資";
        case CAT_OTHER:
        default:                return "其他";
    }
}

TxCategory zh_to_category(const char *zh) {
    int i;
    if (!zh) return CAT_OTHER;
    for (i = 0; i < CAT_COUNT; i++) {
        if (strcmp(zh, category_to_zh((TxCategory)i)) == 0) {
            return (TxCategory)i;
        }
    }
    return CAT_OTHER;
}

const char *tx_type_to_zh(TxType type) {
    switch (type) {
        case TX_INCOME:  return "收入";
        case TX_EXPENSE:
        default:         return "支出";
    }
}

void fx_rates_init_default(ExchangeRates *rates) {
    if (!rates) return;
    rates->usd_to_twd = 32.00;
    rates->jpy_to_twd = 0.21;
    rates->eur_to_twd = 34.50;
    rates->krw_to_twd = 0.023;
    strncpy(rates->updated_at, "內建預設匯率", sizeof(rates->updated_at) - 1);
    rates->updated_at[sizeof(rates->updated_at) - 1] = '\0';
    rates->is_online = 0;
}

double convert_to_twd(double original_amount, const char *currency, const ExchangeRates *rates) {
    ExchangeRates fallback;
    const ExchangeRates *r = rates;
    char code = 'T';

    if (!r) {
        fx_rates_init_default(&fallback);
        r = &fallback;
    }
    if (currency && currency[0] != '\0') {
        code = (char)toupper((unsigned char)currency[0]);
    }

    switch (code) {
        case 'U': return original_amount * r->usd_to_twd; /* USD */
        case 'J': return original_amount * r->jpy_to_twd; /* JPY */
        case 'E': return original_amount * r->eur_to_twd; /* EUR */
        case 'K': return original_amount * r->krw_to_twd; /* KRW */
        case 'T':
        default:  return original_amount;                 /* TWD */
    }
}

/* ============================================================================
 * 課堂技術三 (部分 B): 遞迴演算法 (QuickSort 與遞迴加總)
 * ============================================================================ */
static int compare_tx(const Transaction *a, const Transaction *b, SortField field, int ascending) {
    int cmp = 0;
    switch (field) {
        case SORT_BY_AMOUNT:
            if (a->amount_twd < b->amount_twd) cmp = -1;
            else if (a->amount_twd > b->amount_twd) cmp = 1;
            else cmp = (a->id < b->id) ? -1 : ((a->id > b->id) ? 1 : 0);
            break;
        case SORT_BY_DATE:
        default:
            cmp = strcmp(a->date, b->date);
            if (cmp == 0) {
                cmp = (a->id < b->id) ? -1 : ((a->id > b->id) ? 1 : 0);
            }
            break;
    }
    return ascending ? cmp : -cmp;
}

static void swap_tx(Transaction *a, Transaction *b) {
    Transaction tmp = *a;
    *a = *b;
    *b = tmp;
}

static int tx_partition(Transaction *arr, int low, int high, SortField field, int ascending) {
    Transaction pivot = arr[high];
    int i = low - 1;
    int j;

    for (j = low; j < high; j++) {
        if (compare_tx(&arr[j], &pivot, field, ascending) <= 0) {
            i++;
            swap_tx(&arr[i], &arr[j]);
        }
    }
    swap_tx(&arr[i + 1], &arr[high]);
    return i + 1;
}

/* 遞迴快速排序 */
void tx_quicksort_recursive(Transaction *arr, int low, int high, SortField field, int ascending) {
    if (!arr || low >= high) {
        return; /* 遞迴終止條件 (Base case) */
    }
    {
        int pi = tx_partition(arr, low, high, field, ascending);
        tx_quicksort_recursive(arr, low, pi - 1, field, ascending);
        tx_quicksort_recursive(arr, pi + 1, high, field, ascending);
    }
}

/* 遞迴計算指定類型 (收入或支出) 之金額總和 */
double tx_sum_recursive(const Transaction *arr, int index, int count, TxType target_type) {
    if (!arr || index >= count) {
        return 0.0; /* 遞迴終止條件 */
    }
    {
        double current = (arr[index].type == target_type) ? arr[index].amount_twd : 0.0;
        return current + tx_sum_recursive(arr, index + 1, count, target_type);
    }
}

/* ============================================================================
 * 統計運算 (for / do-while 迴圈)
 * ============================================================================ */
int savings_rate(const FinanceSummary *summary, double *percent) {
    if (!summary || !percent || !isfinite(summary->total_income) ||
        summary->total_income <= 0.0 || !isfinite(summary->balance)) return 0;

    /* 赤字保留負號。先除再乘，避免大額結餘乘 100 時溢位。 */
    double rate = summary->balance / summary->total_income * 100.0;
    if (!isfinite(rate)) return 0;
    *percent = rate;
    return 1;
}

void calc_summary(const TransactionList *list, double budget_limit, FinanceSummary *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->budget_limit = budget_limit;

    if (list && list->count > 0 && list->items) {
        /* 呼叫遞迴函式進行收支加總 */
        out->total_income  = tx_sum_recursive(list->items, 0, (int)list->count, TX_INCOME);
        out->total_expense = tx_sum_recursive(list->items, 0, (int)list->count, TX_EXPENSE);
    }

    out->balance = out->total_income - out->total_expense;
    if (budget_limit > 0.0) {
        out->budget_usage_pct = (out->total_expense / budget_limit) * 100.0;
        out->is_over_budget = (out->total_expense > budget_limit) ? 1 : 0;
    }
}

static int compare_cat_stat_desc(const void *a, const void *b) {
    const CategoryStat *ca = (const CategoryStat *)a;
    const CategoryStat *cb = (const CategoryStat *)b;
    if (cb->amount > ca->amount) return 1;
    if (cb->amount < ca->amount) return -1;
    return 0;
}

void calc_expense_categories(const TransactionList *list, CategoryStat out_stats[CAT_COUNT], int *out_nonzero_count) {
    double sums[CAT_COUNT] = {0};
    double total = 0.0;
    size_t i;
    int c, n = 0;

    if (list && list->items) {
        for (i = 0; i < list->count; i++) {
            const Transaction *tx = &list->items[i];
            if (tx->type == TX_EXPENSE && tx->category >= 0 && tx->category < CAT_COUNT) {
                sums[tx->category] += tx->amount_twd;
                total += tx->amount_twd;
            }
        }
    }

    for (c = 0; c < CAT_COUNT; c++) {
        out_stats[c].category = (TxCategory)c;
        out_stats[c].amount = sums[c];
        out_stats[c].percentage = (total > 0.0) ? (sums[c] / total) * 100.0 : 0.0;
        if (sums[c] > 0.0) n++;
    }

    qsort(out_stats, CAT_COUNT, sizeof(CategoryStat), compare_cat_stat_desc);
    if (out_nonzero_count) *out_nonzero_count = n;
}

void calc_recent_months(const TransactionList *list, const char *anchor_month, MonthlyStat out_months[RECENT_MONTHS]) {
    int year = 2026, month = 12;
    int idx = 0;
    size_t i;

    if (anchor_month && strlen(anchor_month) == 7) {
        if (sscanf(anchor_month, "%d-%d", &year, &month) != 2 || month < 1 || month > 12) {
            char cur[MAX_MONTH_LEN];
            get_current_month_str(cur);
            sscanf(cur, "%d-%d", &year, &month);
        }
    } else {
        char cur[MAX_MONTH_LEN];
        get_current_month_str(cur);
        sscanf(cur, "%d-%d", &year, &month);
    }

    /* 使用 do-while 迴圈往回產生近 6 個月份標籤 */
    idx = RECENT_MONTHS - 1;
    do {
        snprintf(out_months[idx].month, MAX_MONTH_LEN, "%04d-%02d", year, month);
        out_months[idx].income = 0.0;
        out_months[idx].expense = 0.0;
        month--;
        if (month < 1) {
            month = 12;
            year--;
        }
        idx--;
    } while (idx >= 0);

    /* 累計每個月收支 */
    if (list && list->items) {
        for (i = 0; i < list->count; i++) {
            const Transaction *tx = &list->items[i];
            int m;
            for (m = 0; m < RECENT_MONTHS; m++) {
                if (strncmp(tx->date, out_months[m].month, 7) == 0) {
                    if (tx->type == TX_INCOME) {
                        out_months[m].income += tx->amount_twd;
                    } else {
                        out_months[m].expense += tx->amount_twd;
                    }
                    break;
                }
            }
        }
    }
}

/* ============================================================================
 * 日期驗證與時間輔助
 * ============================================================================ */
int is_valid_date_str(const char *date_str) {
    int y = 0, m = 0, d = 0;
    int max_day = 31;
    if (!date_str || strlen(date_str) != 10) return 0;
    if (date_str[4] != '-' || date_str[7] != '-') return 0;
    for (int i = 0; i < 10; ++i) {
        if (i != 4 && i != 7 && !isdigit((unsigned char)date_str[i])) return 0;
    }
    if (sscanf(date_str, "%4d-%2d-%2d", &y, &m, &d) != 3) return 0;
    if (y < 1970 || y > 2100 || m < 1 || m > 12 || d < 1) return 0;

    switch (m) {
        case 4: case 6: case 9: case 11:
            max_day = 30;
            break;
        case 2:
            if ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0)) max_day = 29;
            else max_day = 28;
            break;
        default:
            max_day = 31;
            break;
    }
    return (d <= max_day);
}

void get_today_date_str(char out[MAX_DATE_LEN]) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    snprintf(out, MAX_DATE_LEN, "%04d-%02d-%02d", t->tm_year + 1900, t->tm_mon + 1, t->tm_mday);
}

void get_current_month_str(char out[MAX_MONTH_LEN]) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    snprintf(out, MAX_MONTH_LEN, "%04d-%02d", t->tm_year + 1900, t->tm_mon + 1);
}

/* ============================================================================
 * 課堂技術二: 讀寫檔 (FILE*) 與 while 迴圈 (CSV 匯入/匯出 + 預算設定檔)
 * ============================================================================ */
static void write_csv_escaped(FILE *fp, const char *s) {
    int need_quote = 0;
    const char *p;
    if (!s) return;
    for (p = s; *p; p++) {
        if (*p == ',' || *p == '"' || *p == '\n' || *p == '\r') {
            need_quote = 1;
            break;
        }
    }
    if (!need_quote) {
        fputs(s, fp);
        return;
    }
    fputc('"', fp);
    for (p = s; *p; p++) {
        if (*p == '"') fputc('"', fp);
        fputc(*p, fp);
    }
    fputc('"', fp);
}

int export_transactions_csv(const char *filepath_utf8, const TransactionList *list) {
    FILE *fp = open_file_utf8(filepath_utf8, "wb");
    size_t i;
    if (!fp) return 0;

    /* 寫入 UTF-8 BOM，讓 Excel 開啟中文不亂碼 */
    fprintf(fp, "\xEF\xBB\xBF");
    fprintf(fp, "日期,類型,分類,金額(TWD),幣別,原金額,備註\r\n");

    if (list && list->items) {
        for (i = 0; i < list->count; i++) {
            const Transaction *tx = &list->items[i];
            fprintf(fp, "%s,%s,%s,%.2f,%s,%.2f,",
                    tx->date,
                    tx_type_to_zh(tx->type),
                    category_to_zh(tx->category),
                    tx->amount_twd,
                    tx->currency[0] ? tx->currency : "TWD",
                    tx->original_amount);
            write_csv_escaped(fp, tx->note);
            fprintf(fp, "\r\n");
        }
    }

    int failed = ferror(fp);
    return fclose(fp) == 0 && !failed;
}

static void trim_crlf(char *s) {
    size_t len;
    if (!s) return;
    len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}

/* 解析一行簡易 CSV，支援雙引號欄位 */
static int split_csv_line(char *line, char *fields[], int max_fields) {
    int count = 0;
    char *p = line;

    while (count < max_fields) {
        fields[count++] = p;
        if (*p == '"') {
            char *dst = p;
            int closed = 0;
            p++; /* skip opening quote */
            fields[count - 1] = dst;
            while (*p) {
                if (*p == '"') {
                    if (*(p + 1) == '"') {
                        *dst++ = '"';
                        p += 2;
                    } else {
                        closed = 1;
                        p++;
                        break;
                    }
                } else {
                    *dst++ = *p++;
                }
            }
            if (!closed || (*p && *p != ',')) return -1;
            *dst = '\0';
            if (*p == ',') {
                p++;
                continue;
            } else {
                break;
            }
        } else {
            while (*p && *p != ',') {
                if (*p == '"') return -1;
                p++;
            }
            if (*p == ',') {
                *p = '\0';
                p++;
            } else {
                break;
            }
        }
    }
    return count;
}

/* 只接受完整的非負十進位數，防止 12abc 或 NaN 混入帳目。 */
int parse_money(const char *s, double *amount) {
    char *end;
    if (!s || !amount || !*s || strspn(s, "0123456789.") != strlen(s)) return 0;
    *amount = strtod(s, &end);
    return end != s && !*end && isfinite(*amount);
}

static int parse_csv_tx(char **fields, int n, const ExchangeRates *rates, Transaction *tx) {
    if ((n != 4 && n != 6 && n != 7) || !is_valid_date_str(fields[0])) return 0;
    strcpy(tx->date, fields[0]);
    if (!strcmp(fields[1], "收入") || !strcmp(fields[1], "INCOME")) tx->type = TX_INCOME;
    else if (!strcmp(fields[1], "支出") || !strcmp(fields[1], "EXPENSE")) tx->type = TX_EXPENSE;
    else return 0;

    tx->category = zh_to_category(fields[2]);
    if (strcmp(category_to_zh(tx->category), fields[2])) return 0;
    if (!parse_money(fields[3], &tx->amount_twd)) return 0;
    if (n == 4 || (!fields[4][0] && !fields[5][0])) {
        strcpy(tx->currency, "TWD");
        tx->original_amount = tx->amount_twd;
    } else {
        const char *code = fields[4];
        if (strcmp(code, "TWD") && strcmp(code, "USD") && strcmp(code, "JPY") &&
            strcmp(code, "EUR") && strcmp(code, "KRW")) return 0;
        strcpy(tx->currency, code);
        if (!parse_money(fields[5], &tx->original_amount) || tx->original_amount <= 0) return 0;
        if (tx->amount_twd == 0)
            tx->amount_twd = convert_to_twd(tx->original_amount, code, rates);
    }
    if (n == 7) {
        if (strlen(fields[6]) >= sizeof(tx->note)) return 0;
        strcpy(tx->note, fields[6]);
    }
    return tx->amount_twd > 0 && isfinite(tx->amount_twd);
}

int import_transactions_csv(const char *filepath_utf8, TransactionList *out_list, const ExchangeRates *rates, int *out_skipped) {
    FILE *fp = open_file_utf8(filepath_utf8, "rb");
    char line[512];
    int line_no = 0;
    int imported = 0;
    int skipped = 0;

    if (!fp || !out_list) {
        if (fp) fclose(fp);
        return -1;
    }

    /* 使用 while 迴圈逐行讀取 CSV */
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        char *cursor = line;
        char *fields[8];
        int nfields;
        Transaction tx = {0};

        line_no++;
        if (!strchr(line, '\n') && !feof(fp)) {
            int ch;
            while ((ch = fgetc(fp)) != EOF && ch != '\n') {}
            skipped++;
            continue;
        }
        trim_crlf(cursor);
        if (line_no == 1 &&
            (unsigned char)cursor[0] == 0xEF &&
            (unsigned char)cursor[1] == 0xBB &&
            (unsigned char)cursor[2] == 0xBF) {
            cursor += 3; /* 跳過 UTF-8 BOM */
        }
        if (cursor[0] == '\0') continue;

        /* 跳過標題列 */
        if (line_no == 1 && strncmp(cursor, "日期,", strlen("日期,")) == 0) continue;

        nfields = split_csv_line(cursor, fields, 8);
        if (!parse_csv_tx(fields, nfields, rates, &tx)) {
            skipped++;
            continue;
        }
        if (!tx_list_push(out_list, &tx)) {
            fclose(fp);
            return -1;
        }
        imported++;
    }

    int failed = ferror(fp);
    if (fclose(fp) != 0 || failed) return -1;
    if (out_skipped) *out_skipped = skipped;
    return imported;
}

int save_budget_config(const char *filepath, double monthly_budget) {
    FILE *fp = open_file_utf8(filepath, "wb");
    if (!fp) return 0;
    int written = fprintf(fp, "monthly_budget=%.2f\n", monthly_budget);
    return fclose(fp) == 0 && written > 0;
}

int load_budget_config(const char *filepath, double *out_monthly_budget) {
    FILE *fp = open_file_utf8(filepath, "rb");
    char line[128];
    if (!fp || !out_monthly_budget) {
        if (fp) fclose(fp);
        return 0;
    }
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        double val = 0.0;
        if (sscanf(line, "monthly_budget=%lf", &val) == 1 && val >= 0.0) {
            *out_monthly_budget = val;
            fclose(fp);
            return 1;
        }
    }
    fclose(fp);
    return 0;
}
