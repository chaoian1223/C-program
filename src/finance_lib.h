#ifndef FINANCE_LIB_H
#define FINANCE_LIB_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 常數定義 */
#define MAX_DATE_LEN      16
#define MAX_NOTE_LEN      128
#define MAX_CURRENCY_LEN  8
#define MAX_MONTH_LEN     8
#define RECENT_MONTHS     6

/* 收支類型 */
typedef enum {
    TX_EXPENSE = 0,
    TX_INCOME  = 1
} TxType;

/* 交易分類 (對應 switch 教學範例) */
typedef enum {
    CAT_FOOD = 0,       /* 飲食 */
    CAT_TRANSPORT,      /* 交通 */
    CAT_ENTERTAINMENT,  /* 娛樂 */
    CAT_SHOPPING,       /* 購物 */
    CAT_MEDICAL,        /* 醫療 */
    CAT_EDUCATION,      /* 教育 */
    CAT_HOUSING,        /* 居住 */
    CAT_SALARY,         /* 薪資 */
    CAT_BONUS,          /* 獎金 */
    CAT_INVESTMENT,     /* 投資 */
    CAT_OTHER,          /* 其他 */
    CAT_COUNT
} TxCategory;

/* 排序欄位 */
typedef enum {
    SORT_BY_DATE = 0,
    SORT_BY_AMOUNT
} SortField;

/* 單筆帳目結構體 */
typedef struct {
    int        id;
    char       date[MAX_DATE_LEN];        /* YYYY-MM-DD */
    TxType     type;                      /* TX_EXPENSE / TX_INCOME */
    TxCategory category;                  /* CAT_* */
    double     amount_twd;                /* 換算後台幣金額 */
    char       currency[MAX_CURRENCY_LEN];/* 原幣別 (TWD/USD/JPY/EUR/KRW) */
    double     original_amount;           /* 原幣別金額 */
    char       note[MAX_NOTE_LEN];        /* 備註 (UTF-8) */
} Transaction;

/* 動態陣列容器 (展示 array + struct + pointer) */
typedef struct {
    Transaction *items;
    size_t       count;
    size_t       capacity;
} TransactionList;

/* 篩選條件 */
typedef struct {
    char month[MAX_MONTH_LEN];   /* 空字串表示全部，否則 YYYY-MM */
    int  type_filter;            /* -1=全部, 0=支出, 1=收入 */
    char keyword[64];            /* 關鍵字比對備註或分類名稱 */
} FilterCriteria;

/* 收支彙總統計結果 */
typedef struct {
    double total_income;
    double total_expense;
    double balance;
    double budget_limit;
    double budget_usage_pct;     /* 0 ~ 100+ */
    int    is_over_budget;       /* 1 = 超支警示 */
} FinanceSummary;

/* 分類統計 */
typedef struct {
    TxCategory category;
    double     amount;
    double     percentage;
} CategoryStat;

/* 月度趨勢單月資料 */
typedef struct {
    char   month[MAX_MONTH_LEN]; /* YYYY-MM */
    double income;
    double expense;
} MonthlyStat;

/* 匯率表 (1 外幣 = ? TWD) */
typedef struct {
    double usd_to_twd;
    double jpy_to_twd;
    double eur_to_twd;
    double krw_to_twd;
    char   updated_at[32];       /* YYYY-MM-DD HH:MM:SS */
    int    is_online;            /* 1 = 最新線上抓取, 0 = 快取/預設 */
} ExchangeRates;

/* ===== 動態陣列操作 (array / pointer) ===== */
void tx_list_init(TransactionList *list);
void tx_list_clear(TransactionList *list);
void tx_list_free(TransactionList *list);
int  tx_list_push(TransactionList *list, const Transaction *tx);

/* ===== 分類與幣別轉換 (switch) ===== */
const char *category_to_zh(TxCategory cat);
TxCategory  zh_to_category(const char *zh);
const char *tx_type_to_zh(TxType type);
double      convert_to_twd(double original_amount, const char *currency, const ExchangeRates *rates);
void        fx_rates_init_default(ExchangeRates *rates);

/* ===== 排序與統計演算法 (遞迴 / 迴圈) ===== */
void   tx_quicksort_recursive(Transaction *arr, int low, int high, SortField field, int ascending);
double tx_sum_recursive(const Transaction *arr, int index, int count, TxType target_type);
/* 成功回傳 1 並寫入百分比。無正收入或無效參數時回傳 0，保留輸出。 */
int    savings_rate(const FinanceSummary *summary, double *percent);
void   calc_summary(const TransactionList *list, double budget_limit, FinanceSummary *out);
void   calc_expense_categories(const TransactionList *list, CategoryStat out_stats[CAT_COUNT], int *out_nonzero_count);
void   calc_recent_months(const TransactionList *list, const char *anchor_month, MonthlyStat out_months[RECENT_MONTHS]);

/* ===== 日期驗證與輔助 ===== */
int  parse_money(const char *text, double *value);
int  is_valid_date_str(const char *date_str);
void get_today_date_str(char out[MAX_DATE_LEN]);
void get_current_month_str(char out[MAX_MONTH_LEN]);

/* ===== CSV 讀寫檔與設定檔 (FILE* + 迴圈) ===== */
int export_transactions_csv(const char *filepath_utf8, const TransactionList *list);
int import_transactions_csv(const char *filepath_utf8, TransactionList *out_list, const ExchangeRates *rates, int *out_skipped);
int save_budget_config(const char *filepath, double monthly_budget);
int load_budget_config(const char *filepath, double *out_monthly_budget);

#ifdef __cplusplus
}
#endif

#endif /* FINANCE_LIB_H */
