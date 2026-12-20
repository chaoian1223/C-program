#include "db.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int init_schema(FinanceDB *db) {
    const char *sql =
        "CREATE TABLE IF NOT EXISTS transactions ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  date TEXT NOT NULL,"
        "  type INTEGER NOT NULL,"
        "  category INTEGER NOT NULL,"
        "  amount_twd REAL NOT NULL,"
        "  currency TEXT NOT NULL DEFAULT 'TWD',"
        "  original_amount REAL NOT NULL,"
        "  note TEXT DEFAULT ''"
        ");"
        "CREATE TABLE IF NOT EXISTS settings ("
        "  key TEXT PRIMARY KEY,"
        "  value TEXT NOT NULL"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_tx_date ON transactions(date);";

    char *errmsg = NULL;
    int rc = sqlite3_exec(db->conn, sql, NULL, NULL, &errmsg);
    if (rc != SQLITE_OK) {
        sqlite3_free(errmsg);
        return 0;
    }
    return 1;
}

int db_open(FinanceDB *db, const char *db_path_utf8) {
    int rc;
    if (!db || !db_path_utf8) return 0;
    db->conn = NULL;

    rc = sqlite3_open(db_path_utf8, &db->conn);
    if (rc != SQLITE_OK) {
        if (db->conn) {
            sqlite3_close(db->conn);
            db->conn = NULL;
        }
        return 0;
    }

    if (!init_schema(db)) {
        sqlite3_close(db->conn);
        db->conn = NULL;
        return 0;
    }
    return 1;
}

void db_close(FinanceDB *db) {
    if (!db) return;
    if (db->conn) {
        sqlite3_close(db->conn);
        db->conn = NULL;
    }
}

int db_insert_tx(FinanceDB *db, const Transaction *tx, int *out_new_id) {
    const char *sql =
        "INSERT INTO transactions (date, type, category, amount_twd, currency, original_amount, note) "
        "VALUES (?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    int ok = 0;

    if (!db || !db->conn || !tx) return 0;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return 0;
    }

    sqlite3_bind_text(stmt, 1, tx->date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, (int)tx->type);
    sqlite3_bind_int(stmt, 3, (int)tx->category);
    sqlite3_bind_double(stmt, 4, tx->amount_twd);
    sqlite3_bind_text(stmt, 5, tx->currency[0] ? tx->currency : "TWD", -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 6, tx->original_amount);
    sqlite3_bind_text(stmt, 7, tx->note, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ok = 1;
        if (out_new_id) {
            *out_new_id = (int)sqlite3_last_insert_rowid(db->conn);
        }
    }

    sqlite3_finalize(stmt);
    return ok;
}

int db_update_tx(FinanceDB *db, const Transaction *tx) {
    const char *sql =
        "UPDATE transactions "
        "SET date = ?, type = ?, category = ?, amount_twd = ?, currency = ?, original_amount = ?, note = ? "
        "WHERE id = ?;";
    sqlite3_stmt *stmt = NULL;
    int ok = 0;

    if (!db || !db->conn || !tx || tx->id <= 0) return 0;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return 0;
    }

    sqlite3_bind_text(stmt, 1, tx->date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, (int)tx->type);
    sqlite3_bind_int(stmt, 3, (int)tx->category);
    sqlite3_bind_double(stmt, 4, tx->amount_twd);
    sqlite3_bind_text(stmt, 5, tx->currency[0] ? tx->currency : "TWD", -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 6, tx->original_amount);
    sqlite3_bind_text(stmt, 7, tx->note, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 8, tx->id);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ok = 1;
    }

    sqlite3_finalize(stmt);
    return ok;
}

int db_delete_tx(FinanceDB *db, int tx_id) {
    const char *sql = "DELETE FROM transactions WHERE id = ?;";
    sqlite3_stmt *stmt = NULL;
    int ok = 0;

    if (!db || !db->conn || tx_id <= 0) return 0;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return 0;
    }

    sqlite3_bind_int(stmt, 1, tx_id);
    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ok = 1;
    }

    sqlite3_finalize(stmt);
    return ok;
}

int db_query_tx(FinanceDB *db, const FilterCriteria *filter, TransactionList *out_list) {
    const char *sql =
        "SELECT id, date, type, category, amount_twd, currency, original_amount, note "
        "FROM transactions ORDER BY date DESC, id DESC;";
    sqlite3_stmt *stmt = NULL;

    if (!db || !db->conn || !out_list) return 0;
    tx_list_clear(out_list);

    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return 0;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        Transaction tx;
        const unsigned char *text_ptr;
        memset(&tx, 0, sizeof(tx));

        tx.id = sqlite3_column_int(stmt, 0);

        text_ptr = sqlite3_column_text(stmt, 1);
        if (text_ptr) strncpy(tx.date, (const char *)text_ptr, MAX_DATE_LEN - 1);

        tx.type = (TxType)sqlite3_column_int(stmt, 2);
        tx.category = (TxCategory)sqlite3_column_int(stmt, 3);
        tx.amount_twd = sqlite3_column_double(stmt, 4);

        text_ptr = sqlite3_column_text(stmt, 5);
        if (text_ptr) strncpy(tx.currency, (const char *)text_ptr, MAX_CURRENCY_LEN - 1);
        else strncpy(tx.currency, "TWD", MAX_CURRENCY_LEN - 1);

        tx.original_amount = sqlite3_column_double(stmt, 6);

        text_ptr = sqlite3_column_text(stmt, 7);
        if (text_ptr) strncpy(tx.note, (const char *)text_ptr, MAX_NOTE_LEN - 1);

        /* 套用篩選條件 */
        if (filter) {
            if (filter->month[0] != '\0' && strncmp(tx.date, filter->month, 7) != 0) {
                continue;
            }
            if (filter->type_filter != -1 && (int)tx.type != filter->type_filter) {
                continue;
            }
            if (filter->keyword[0] != '\0') {
                const char *cat_name = category_to_zh(tx.category);
                if (!strstr(tx.note, filter->keyword) &&
                    !strstr(cat_name, filter->keyword) &&
                    !strstr(tx.currency, filter->keyword)) {
                    continue;
                }
            }
        }

        if (!tx_list_push(out_list, &tx)) {
            sqlite3_finalize(stmt);
            return 0;
        }
    }

    sqlite3_finalize(stmt);
    return 1;
}

int db_count_all_tx(FinanceDB *db) {
    const char *sql = "SELECT COUNT(*) FROM transactions;";
    sqlite3_stmt *stmt = NULL;
    int count = 0;

    if (!db || !db->conn) return 0;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return 0;
    }
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        count = sqlite3_column_int(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return count;
}

static int db_set_setting(FinanceDB *db, const char *key, const char *value) {
    const char *sql =
        "INSERT INTO settings (key, value) VALUES (?, ?) "
        "ON CONFLICT(key) DO UPDATE SET value = excluded.value;";
    sqlite3_stmt *stmt = NULL;
    int ok = 0;

    if (!db || !db->conn || !key || !value) return 0;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return 0;
    }
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, value, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ok = 1;
    }
    sqlite3_finalize(stmt);
    return ok;
}

static int db_get_setting(FinanceDB *db, const char *key, char *out_buf, size_t out_size) {
    const char *sql = "SELECT value FROM settings WHERE key = ?;";
    sqlite3_stmt *stmt = NULL;
    int found = 0;

    if (!db || !db->conn || !key || !out_buf || out_size == 0) return 0;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return 0;
    }
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char *val = sqlite3_column_text(stmt, 0);
        if (val) {
            strncpy(out_buf, (const char *)val, out_size - 1);
            out_buf[out_size - 1] = '\0';
            found = 1;
        }
    }
    sqlite3_finalize(stmt);
    return found;
}

int db_set_budget(FinanceDB *db, double monthly_budget) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%.2f", monthly_budget);
    return db_set_setting(db, "monthly_budget", buf);
}

int db_get_budget(FinanceDB *db, double *out_monthly_budget) {
    char buf[64];
    if (!out_monthly_budget) return 0;
    if (!db_get_setting(db, "monthly_budget", buf, sizeof(buf))) {
        *out_monthly_budget = 30000.0; /* 預設每月預算 30,000 元 */
        return 0;
    }
    *out_monthly_budget = atof(buf);
    return 1;
}

int db_save_fx_rates(FinanceDB *db, const ExchangeRates *rates) {
    char buf[64];
    if (!rates) return 0;
    snprintf(buf, sizeof(buf), "%.6f", rates->usd_to_twd);
    db_set_setting(db, "fx_usd", buf);
    snprintf(buf, sizeof(buf), "%.6f", rates->jpy_to_twd);
    db_set_setting(db, "fx_jpy", buf);
    snprintf(buf, sizeof(buf), "%.6f", rates->eur_to_twd);
    db_set_setting(db, "fx_eur", buf);
    snprintf(buf, sizeof(buf), "%.6f", rates->krw_to_twd);
    db_set_setting(db, "fx_krw", buf);
    db_set_setting(db, "fx_updated_at", rates->updated_at);
    return 1;
}

int db_load_fx_rates(FinanceDB *db, ExchangeRates *out_rates) {
    char buf[64];
    if (!out_rates) return 0;
    fx_rates_init_default(out_rates);

    if (!db_get_setting(db, "fx_usd", buf, sizeof(buf))) return 0;
    out_rates->usd_to_twd = atof(buf);
    if (db_get_setting(db, "fx_jpy", buf, sizeof(buf))) out_rates->jpy_to_twd = atof(buf);
    if (db_get_setting(db, "fx_eur", buf, sizeof(buf))) out_rates->eur_to_twd = atof(buf);
    if (db_get_setting(db, "fx_krw", buf, sizeof(buf))) out_rates->krw_to_twd = atof(buf);
    if (db_get_setting(db, "fx_updated_at", buf, sizeof(buf))) {
        strncpy(out_rates->updated_at, buf, sizeof(out_rates->updated_at) - 1);
    }
    out_rates->is_online = 0; /* 從本地快取讀取 */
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
    if (!db || !db->conn) return 0;

    sqlite3_exec(db->conn, "BEGIN TRANSACTION;", NULL, NULL, NULL);
    for (i = 0; i < sizeof(seeds) / sizeof(seeds[0]); i++) {
        Transaction tx;
        memset(&tx, 0, sizeof(tx));
        make_offset_date(seeds[i].months_ago, seeds[i].day, tx.date);
        tx.type = seeds[i].type;
        tx.category = seeds[i].cat;
        strncpy(tx.currency, seeds[i].currency, MAX_CURRENCY_LEN - 1);
        tx.original_amount = seeds[i].amount;
        tx.amount_twd = convert_to_twd(tx.original_amount, tx.currency, rates);
        strncpy(tx.note, seeds[i].note, MAX_NOTE_LEN - 1);

        if (db_insert_tx(db, &tx, NULL)) {
            inserted++;
        }
    }
    sqlite3_exec(db->conn, "COMMIT;", NULL, NULL, NULL);

    return inserted;
}
