#include "db.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int exec_sql(FinanceDB *db, const char *sql) {
    return db && db->conn && sqlite3_exec(db->conn, sql, NULL, NULL, NULL) == SQLITE_OK;
}

static int init_schema(FinanceDB *db) {
    return exec_sql(db,
        "CREATE TABLE IF NOT EXISTS transactions ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT, date TEXT NOT NULL,"
        "type INTEGER NOT NULL, category INTEGER NOT NULL, amount_twd REAL NOT NULL,"
        "currency TEXT NOT NULL DEFAULT 'TWD', original_amount REAL NOT NULL, note TEXT DEFAULT '');"
        "CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY, value TEXT NOT NULL);"
        "CREATE INDEX IF NOT EXISTS idx_tx_date ON transactions(date);");
}

int db_open(FinanceDB *db, const char *db_path_utf8) {
    if (!db || !db_path_utf8) return 0;
    db->conn = NULL;
    if (sqlite3_open(db_path_utf8, &db->conn) != SQLITE_OK || !init_schema(db)) {
        if (db->conn) sqlite3_close(db->conn);
        db->conn = NULL;
        return 0;
    }
    return 1;
}

void db_close(FinanceDB *db) {
    if (db && db->conn && sqlite3_close(db->conn) == SQLITE_OK) db->conn = NULL;
}

static int valid_tx(const Transaction *tx) {
    return tx && memchr(tx->date, '\0', sizeof(tx->date)) &&
        memchr(tx->currency, '\0', sizeof(tx->currency)) &&
        memchr(tx->note, '\0', sizeof(tx->note)) && is_valid_date_str(tx->date) &&
        (tx->type == TX_EXPENSE || tx->type == TX_INCOME) &&
        tx->category >= 0 && tx->category < CAT_COUNT &&
        isfinite(tx->amount_twd) && tx->amount_twd > 0 &&
        isfinite(tx->original_amount) && tx->original_amount > 0 &&
        (!tx->currency[0] || strcmp(tx->currency, "TWD") == 0 ||
         strcmp(tx->currency, "USD") == 0 || strcmp(tx->currency, "JPY") == 0 ||
         strcmp(tx->currency, "EUR") == 0 || strcmp(tx->currency, "KRW") == 0);
}

static int bind_tx(sqlite3_stmt *stmt, const Transaction *tx) {
    return sqlite3_bind_text(stmt, 1, tx->date, -1, SQLITE_TRANSIENT) == SQLITE_OK &&
        sqlite3_bind_int(stmt, 2, tx->type) == SQLITE_OK &&
        sqlite3_bind_int(stmt, 3, tx->category) == SQLITE_OK &&
        sqlite3_bind_double(stmt, 4, tx->amount_twd) == SQLITE_OK &&
        sqlite3_bind_text(stmt, 5, tx->currency[0] ? tx->currency : "TWD", -1, SQLITE_TRANSIENT) == SQLITE_OK &&
        sqlite3_bind_double(stmt, 6, tx->original_amount) == SQLITE_OK &&
        sqlite3_bind_text(stmt, 7, tx->note, -1, SQLITE_TRANSIENT) == SQLITE_OK;
}

int db_insert_tx(FinanceDB *db, const Transaction *tx, int *out_new_id) {
    const char *sql = "INSERT INTO transactions (date,type,category,amount_twd,currency,original_amount,note) VALUES (?,?,?,?,?,?,?);";
    sqlite3_stmt *stmt = NULL;
    int ok = 0;
    if (!db || !db->conn || !valid_tx(tx)) return 0;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    if (bind_tx(stmt, tx) && sqlite3_step(stmt) == SQLITE_DONE) {
        sqlite3_int64 id = sqlite3_last_insert_rowid(db->conn);
        ok = 1;
        if (out_new_id) *out_new_id = id <= INT_MAX && id > 0 ? (int)id : 0;
    }
    sqlite3_finalize(stmt);
    return ok;
}

int db_update_tx(FinanceDB *db, const Transaction *tx) {
    const char *sql = "UPDATE transactions SET date=?,type=?,category=?,amount_twd=?,currency=?,original_amount=?,note=? WHERE id=?;";
    sqlite3_stmt *stmt = NULL;
    int ok = 0;
    if (!db || !db->conn || !valid_tx(tx) || tx->id <= 0) return 0;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    if (bind_tx(stmt, tx) && sqlite3_bind_int(stmt, 8, tx->id) == SQLITE_OK &&
        sqlite3_step(stmt) == SQLITE_DONE) ok = sqlite3_changes(db->conn) > 0;
    sqlite3_finalize(stmt);
    return ok;
}

int db_delete_tx(FinanceDB *db, int tx_id) {
    sqlite3_stmt *stmt = NULL;
    int ok = 0;
    if (!db || !db->conn || tx_id <= 0) return 0;
    if (sqlite3_prepare_v2(db->conn, "DELETE FROM transactions WHERE id=?;", -1, &stmt, NULL) != SQLITE_OK) return 0;
    if (sqlite3_bind_int(stmt, 1, tx_id) == SQLITE_OK && sqlite3_step(stmt) == SQLITE_DONE)
        ok = sqlite3_changes(db->conn) > 0;
    sqlite3_finalize(stmt);
    return ok;
}

static void copy_column(sqlite3_stmt *stmt, int col, char *dst, size_t size) {
    const unsigned char *value = sqlite3_column_text(stmt, col);
    if (!size) return;
    snprintf(dst, size, "%s", value ? (const char *)value : "");
}

static int valid_month(const char *s) {
    size_t i;
    if (!s || strlen(s) != 7 || s[4] != '-') return 0;
    for (i = 0; i < 7; ++i) if (i != 4 && (s[i] < '0' || s[i] > '9')) return 0;
    return s[5] <= '1' && ((s[5] == '0' && s[6] >= '1') || (s[5] == '1' && s[6] <= '2'));
}

int db_query_tx(FinanceDB *db, const FilterCriteria *filter, TransactionList *out_list) {
    char sql[256] = "SELECT id,date,type,category,amount_twd,currency,original_amount,note FROM transactions WHERE 1=1";
    sqlite3_stmt *stmt = NULL;
    int param = 1, rc;
    int has_month = filter && filter->month[0];
    int has_type = filter && filter->type_filter != -1;
    if (!db || !db->conn || !out_list) return 0;
    tx_list_clear(out_list);
    if (filter && (!memchr(filter->month, '\0', sizeof(filter->month)) ||
                   !memchr(filter->keyword, '\0', sizeof(filter->keyword)))) return 0;
    if (has_month && !valid_month(filter->month)) return 0;
    if (has_type && filter->type_filter != TX_EXPENSE && filter->type_filter != TX_INCOME) return 0;
    if (has_month) strcat(sql, " AND date >= ? AND date < ?");
    if (has_type) strcat(sql, " AND type = ?");
    strcat(sql, " ORDER BY date DESC,id DESC;");
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    if (has_month) {
        char upper[MAX_MONTH_LEN + 1];
        snprintf(upper, sizeof(upper), "%sz", filter->month);
        if (sqlite3_bind_text(stmt, param++, filter->month, -1, SQLITE_TRANSIENT) != SQLITE_OK ||
            sqlite3_bind_text(stmt, param++, upper, -1, SQLITE_TRANSIENT) != SQLITE_OK) goto fail;
    }
    if (has_type && sqlite3_bind_int(stmt, param, filter->type_filter) != SQLITE_OK) goto fail;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        Transaction tx;
        const char *cat;
        memset(&tx, 0, sizeof(tx));
        tx.id = sqlite3_column_int(stmt, 0);
        copy_column(stmt, 1, tx.date, sizeof(tx.date));
        tx.type = (TxType)sqlite3_column_int(stmt, 2);
        tx.category = (TxCategory)sqlite3_column_int(stmt, 3);
        tx.amount_twd = sqlite3_column_double(stmt, 4);
        copy_column(stmt, 5, tx.currency, sizeof(tx.currency));
        tx.original_amount = sqlite3_column_double(stmt, 6);
        copy_column(stmt, 7, tx.note, sizeof(tx.note));
        cat = category_to_zh(tx.category);
        if (filter && filter->keyword[0] && !strstr(tx.note, filter->keyword) &&
            !strstr(cat, filter->keyword) && !strstr(tx.currency, filter->keyword)) continue;
        if (!tx_list_push(out_list, &tx)) goto fail;
    }
    sqlite3_finalize(stmt);
    if (rc == SQLITE_DONE) return 1;
    tx_list_clear(out_list);
    return 0;
fail:
    sqlite3_finalize(stmt);
    tx_list_clear(out_list);
    return 0;
}

int db_count_all_tx(FinanceDB *db) {
    sqlite3_stmt *stmt = NULL;
    int count = -1;
    if (!db || !db->conn) return -1;
    if (sqlite3_prepare_v2(db->conn, "SELECT COUNT(*) FROM transactions;", -1, &stmt, NULL) != SQLITE_OK) return -1;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        sqlite3_int64 n = sqlite3_column_int64(stmt, 0);
        if (n >= 0 && n <= INT_MAX) count = (int)n;
    }
    sqlite3_finalize(stmt);
    return count;
}

static int db_set_setting(FinanceDB *db, const char *key, const char *value) {
    const char *sql = "INSERT INTO settings (key,value) VALUES (?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value;";
    sqlite3_stmt *stmt = NULL;
    int ok = 0;
    if (!db || !db->conn || !key || !value) return 0;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    if (sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT) == SQLITE_OK &&
        sqlite3_bind_text(stmt, 2, value, -1, SQLITE_TRANSIENT) == SQLITE_OK &&
        sqlite3_step(stmt) == SQLITE_DONE) ok = 1;
    sqlite3_finalize(stmt);
    return ok;
}

static int db_get_setting(FinanceDB *db, const char *key, char *out, size_t size) {
    sqlite3_stmt *stmt = NULL;
    int ok = 0;
    if (!db || !db->conn || !key || !out || !size) return 0;
    if (sqlite3_prepare_v2(db->conn, "SELECT value FROM settings WHERE key=?;", -1, &stmt, NULL) != SQLITE_OK) return 0;
    if (sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT) == SQLITE_OK && sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char *value = sqlite3_column_text(stmt, 0);
        if (value && strlen((const char *)value) < size) {
            memcpy(out, value, strlen((const char *)value) + 1);
            ok = 1;
        }
    }
    sqlite3_finalize(stmt);
    return ok;
}

static int parse_number(const char *s, double *out) {
    char *end;
    double value;
    if (!s || !out || !*s) return 0;
    value = strtod(s, &end);
    if (*end || end == s || !isfinite(value)) return 0;
    *out = value;
    return 1;
}

int db_set_budget(FinanceDB *db, double budget) {
    char buf[64];
    int n;
    if (!isfinite(budget) || budget < 0) return 0;
    n = snprintf(buf, sizeof(buf), "%.2f", budget);
    return n >= 0 && (size_t)n < sizeof(buf) && db_set_setting(db, "monthly_budget", buf);
}

int db_get_budget(FinanceDB *db, double *out) {
    char buf[64];
    double value;
    if (!out) return 0;
    *out = 30000.0;
    if (!db_get_setting(db, "monthly_budget", buf, sizeof(buf)) ||
        !parse_number(buf, &value) || value < 0) return 0;
    *out = value;
    return 1;
}

static void rollback_savepoint(FinanceDB *db, const char *rollback, const char *release) {
    exec_sql(db, rollback);
    exec_sql(db, release);
}

int db_save_fx_rates(FinanceDB *db, const ExchangeRates *rates) {
    const char *keys[] = {"fx_usd", "fx_jpy", "fx_eur", "fx_krw"};
    double values[4];
    size_t i;
    char buf[64];
    if (!db || !db->conn || !rates || !memchr(rates->updated_at, '\0', sizeof(rates->updated_at))) return 0;
    values[0] = rates->usd_to_twd; values[1] = rates->jpy_to_twd;
    values[2] = rates->eur_to_twd; values[3] = rates->krw_to_twd;
    for (i = 0; i < 4; ++i) if (!isfinite(values[i]) || values[i] <= 0) return 0;
    if (!exec_sql(db, "SAVEPOINT finance_fx;") ) return 0;
    for (i = 0; i < 4; ++i) {
        int n = snprintf(buf, sizeof(buf), "%.17g", values[i]);
        if (n < 0 || (size_t)n >= sizeof(buf) || !db_set_setting(db, keys[i], buf)) goto fail;
    }
    if (!db_set_setting(db, "fx_updated_at", rates->updated_at) ||
        !exec_sql(db, "RELEASE finance_fx;")) goto fail;
    return 1;
fail:
    rollback_savepoint(db, "ROLLBACK TO finance_fx;", "RELEASE finance_fx;");
    return 0;
}

int db_load_fx_rates(FinanceDB *db, ExchangeRates *out) {
    const char *keys[] = {"fx_usd", "fx_jpy", "fx_eur", "fx_krw"};
    double *values[4];
    ExchangeRates rates;
    char buf[64];
    size_t i;
    if (!out) return 0;
    fx_rates_init_default(out);
    rates = *out;
    values[0] = &rates.usd_to_twd; values[1] = &rates.jpy_to_twd;
    values[2] = &rates.eur_to_twd; values[3] = &rates.krw_to_twd;
    for (i = 0; i < 4; ++i) {
        if (!db_get_setting(db, keys[i], buf, sizeof(buf)) ||
            !parse_number(buf, values[i]) || *values[i] <= 0) return 0;
    }
    if (db_get_setting(db, "fx_updated_at", buf, sizeof(buf)) && strlen(buf) < sizeof(rates.updated_at))
        strcpy(rates.updated_at, buf);
    rates.is_online = 0;
    *out = rates;
    return 1;
}

typedef struct {
    int         months_ago;
    int         day;
    TxType      type;
    TxCategory  cat;
    const char *currency;
    double      amount;
    const char *note;
} SeedItem;

static void make_offset_date(int months_ago, int day, char out[MAX_DATE_LEN]) {
    char cur[MAX_MONTH_LEN];
    int y = 2026, m = 12;
    get_current_month_str(cur);
    sscanf(cur, "%d-%d", &y, &m);

    m -= months_ago;
    while (m <= 0) {
        m += 12;
        y--;
    }
    if (day > 28) day = 28;
    snprintf(out, MAX_DATE_LEN, "%04d-%02d-%02d", y, m, day);
}

int db_seed_demo_data(FinanceDB *db, const ExchangeRates *rates) {
    static const SeedItem seeds[] = {
        /* 5 個月前 */
        {5,  5, TX_INCOME,  CAT_SALARY,        "TWD", 42000, "月薪入帳"},
        {5,  8, TX_EXPENSE, CAT_HOUSING,       "TWD", 12000, "房租與管理費"},
        {5, 12, TX_EXPENSE, CAT_FOOD,          "TWD",  6800, "日常餐飲與外食"},
        {5, 18, TX_EXPENSE, CAT_TRANSPORT,     "TWD",  1800, "捷運月票與加油"},
        {5, 22, TX_EXPENSE, CAT_ENTERTAINMENT, "TWD",  2400, "電影與聚餐"},

        /* 4 個月前 */
        {4,  5, TX_INCOME,  CAT_SALARY,        "TWD", 42000, "月薪入帳"},
        {4, 10, TX_EXPENSE, CAT_HOUSING,       "TWD", 12000, "房租與管理費"},
        {4, 15, TX_EXPENSE, CAT_FOOD,          "TWD",  7500, "超市採買與外食"},
        {4, 19, TX_EXPENSE, CAT_SHOPPING,      "USD",    85, "Amazon 書籍與滑鼠"},
        {4, 24, TX_EXPENSE, CAT_MEDICAL,       "TWD",  1200, "牙醫健檢掛號"},

        /* 3 個月前 */
        {3,  5, TX_INCOME,  CAT_SALARY,        "TWD", 43000, "月薪入帳"},
        {3,  9, TX_INCOME,  CAT_INVESTMENT,    "TWD",  3200, "ETF 季度配息"},
        {3, 10, TX_EXPENSE, CAT_HOUSING,       "TWD", 12000, "房租與管理費"},
        {3, 14, TX_EXPENSE, CAT_EDUCATION,     "TWD",  4500, "線上程式課程"},
        {3, 21, TX_EXPENSE, CAT_FOOD,          "TWD",  7100, "三餐與咖啡"},
        {3, 26, TX_EXPENSE, CAT_TRANSPORT,     "TWD",  2100, "高鐵返鄉車票"},

        /* 2 個月前 */
        {2,  5, TX_INCOME,  CAT_SALARY,        "TWD", 43000, "月薪入帳"},
        {2,  8, TX_EXPENSE, CAT_HOUSING,       "TWD", 12000, "房租與管理費"},
        {2, 13, TX_EXPENSE, CAT_FOOD,          "TWD",  8200, "日常餐飲"},
        {2, 18, TX_EXPENSE, CAT_ENTERTAINMENT, "JPY", 14500, "日本代購動漫周邊"},
        {2, 23, TX_EXPENSE, CAT_SHOPPING,      "TWD",  3900, "換季衣物"},
        {2, 27, TX_EXPENSE, CAT_TRANSPORT,     "TWD",  1600, "通勤交通費"},

        /* 1 個月前 */
        {1,  5, TX_INCOME,  CAT_SALARY,        "TWD", 43000, "月薪入帳"},
        {1, 15, TX_INCOME,  CAT_BONUS,         "TWD",  8000, "專案績效獎金"},
        {1,  8, TX_EXPENSE, CAT_HOUSING,       "TWD", 12000, "房租與管理費"},
        {1, 12, TX_EXPENSE, CAT_FOOD,          "TWD",  7400, "外食與聚會"},
        {1, 19, TX_EXPENSE, CAT_SHOPPING,      "TWD",  5200, "雙11耳機配件"},
        {1, 24, TX_EXPENSE, CAT_EDUCATION,     "TWD",  1800, "原文技術書籍"},

        /* 當月 */
        {0,  3, TX_INCOME,  CAT_SALARY,        "TWD", 45000, "本月薪資入帳"},
        {0,  6, TX_INCOME,  CAT_INVESTMENT,    "TWD",  2800, "高股息配息"},
        {0,  5, TX_EXPENSE, CAT_HOUSING,       "TWD", 12000, "房租與管理費"},
        {0,  8, TX_EXPENSE, CAT_FOOD,          "TWD",  4850, "便當、早餐與手搖飲"},
        {0, 10, TX_EXPENSE, CAT_TRANSPORT,     "TWD",  1280, "TPASS 交通月票"},
        {0, 12, TX_EXPENSE, CAT_ENTERTAINMENT, "USD",    18, "雲端影音與音樂訂閱"},
        {0, 15, TX_EXPENSE, CAT_SHOPPING,      "JPY", 12000, "日幣網購鍵帽"},
        {0, 17, TX_EXPENSE, CAT_MEDICAL,       "TWD",   650, "診所看診與藥費"},
        {0, 19, TX_EXPENSE, CAT_EDUCATION,     "TWD",  1600, "專題列印與參考書"}
    };

    size_t i;
    int inserted = 0;
    if (!db || !db->conn || !exec_sql(db, "SAVEPOINT finance_seed;")) return 0;
    for (i = 0; i < sizeof(seeds) / sizeof(seeds[0]); ++i) {
        Transaction tx;
        memset(&tx, 0, sizeof(tx));
        make_offset_date(seeds[i].months_ago, seeds[i].day, tx.date);
        tx.type = seeds[i].type;
        tx.category = seeds[i].cat;
        snprintf(tx.currency, sizeof(tx.currency), "%s", seeds[i].currency);
        tx.original_amount = seeds[i].amount;
        tx.amount_twd = convert_to_twd(tx.original_amount, tx.currency, rates);
        snprintf(tx.note, sizeof(tx.note), "%s", seeds[i].note);
        if (!db_insert_tx(db, &tx, NULL)) goto fail;
        ++inserted;
    }
    if (!exec_sql(db, "RELEASE finance_seed;")) goto fail;
    return inserted;
fail:
    rollback_savepoint(db, "ROLLBACK TO finance_seed;", "RELEASE finance_seed;");
    return 0;
}