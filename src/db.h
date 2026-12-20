#ifndef DB_H
#define DB_H

#include "finance_lib.h"
#include "sqlite3.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    sqlite3 *conn;
} FinanceDB;

/* 開啟/關閉資料庫與初始化資料表 */
int  db_open(FinanceDB *db, const char *db_path_utf8);
void db_close(FinanceDB *db);

/* 交易紀錄 CRUD (使用 SQLite Prepared Statement 防止 SQL Injection) */
int db_insert_tx(FinanceDB *db, const Transaction *tx, int *out_new_id);
int db_update_tx(FinanceDB *db, const Transaction *tx);
int db_delete_tx(FinanceDB *db, int tx_id);
int db_query_tx(FinanceDB *db, const FilterCriteria *filter, TransactionList *out_list);
/* 回傳筆數，失敗時回傳 -1。 */
int db_count_all_tx(FinanceDB *db);

/* 預算設定與匯率快取 */
int db_set_budget(FinanceDB *db, double monthly_budget);
int db_get_budget(FinanceDB *db, double *out_monthly_budget);
int db_save_fx_rates(FinanceDB *db, const ExchangeRates *rates);
int db_load_fx_rates(FinanceDB *db, ExchangeRates *out_rates);

/* 載入近 6 個月的展示用範例資料；失敗時不新增任何資料並回傳 0。 */
int db_seed_demo_data(FinanceDB *db, const ExchangeRates *rates);

#ifdef __cplusplus
}
#endif

#endif /* DB_H */
