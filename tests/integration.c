#include "db.h"
#include "fx_api.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(c) do { ++checks; if (!(c)) {printf("FAIL line %d: %s\n",__LINE__,#c); ++errors;} } while(0)
int main(int argc, char **argv) {
    FinanceDB db = {0};
    TransactionList rows = {0}, restored = {0};
    Transaction tx = {0,"2024-02-29",TX_EXPENSE,CAT_FOOD,32,"USD",1,"餐點,\"雙人\""};
    FilterCriteria filter = {"2024-02",TX_EXPENSE,"飲食"};
    ExchangeRates rates = {0}, cached = {0};
    FinanceSummary summary;
    CategoryStat categories[CAT_COUNT];
    MonthlyStat months[RECENT_MONTHS];
    int checks=0,errors=0,skipped=0,n=0;
    char err[256]={0};
    double budget=0, income=0, expense=0, percent=0;
    size_t i;
    FILE *fp;
    fx_rates_init_default(&rates);
    if (!db_open(&db,":memory:")) return 2;
    CHECK(!is_valid_date_str("2026-12-1x"));
    CHECK(!is_valid_date_str("2100-02-29"));
    CHECK(db_set_budget(&db,500.25) && db_get_budget(&db,&budget) && budget==500.25);
    CHECK(!db_set_budget(&db,NAN) && !db_set_budget(&db,-1));
    CHECK(db_save_fx_rates(&db,&rates) && db_load_fx_rates(&db,&cached) && cached.usd_to_twd==32);
    CHECK(db_insert_tx(&db,&tx,&tx.id) && tx.id>0);
    tx.original_amount=2; tx.amount_twd=64;
    CHECK(db_update_tx(&db,&tx));
    CHECK(db_query_tx(&db,&filter,&rows) && rows.count==1 && rows.items[0].amount_twd==64);
    calc_summary(&rows,64,&summary);
    CHECK(!summary.is_over_budget && summary.budget_usage_pct==100);
    calc_recent_months(&rows,"2024-02",months);
    CHECK(!strcmp(months[0].month,"2023-09") && months[5].expense==64);
    CHECK(export_transactions_csv("rows.csv",&rows));
    CHECK(import_transactions_csv("rows.csv",&restored,&rates,&skipped)==1 && !skipped &&
          restored.count==1 && !strcmp(restored.items[0].note,tx.note));
    CHECK(db_delete_tx(&db,tx.id) && !db_delete_tx(&db,tx.id));
    tx.amount_twd=NAN;
    CHECK(!db_insert_tx(&db,&tx,NULL));
    CHECK(sqlite3_exec(db.conn,"CREATE TRIGGER stop_seed BEFORE INSERT ON transactions WHEN (SELECT COUNT(*) FROM transactions)=3 BEGIN SELECT RAISE(ABORT,'test'); END",0,0,0)==SQLITE_OK);
    CHECK(!db_seed_demo_data(&db,&rates) && db_count_all_tx(&db)==0);
    CHECK(sqlite3_exec(db.conn,"DROP TRIGGER stop_seed",0,0,0)==SQLITE_OK);
    CHECK(db_seed_demo_data(&db,&rates) && db_query_tx(&db,NULL,&rows) && rows.count==37);
    tx_quicksort_recursive(rows.items,0,(int)rows.count-1,SORT_BY_AMOUNT,1);
    for (i=0;i<rows.count;++i) {
        if (i) CHECK(rows.items[i].amount_twd>=rows.items[i-1].amount_twd);
        if (rows.items[i].type==TX_INCOME) income+=rows.items[i].amount_twd;
        else expense+=rows.items[i].amount_twd;
    }
    calc_summary(&rows,1,&summary);
    CHECK(fabs(summary.balance-(income-expense))<0.001 && summary.is_over_budget);
    calc_expense_categories(&rows,categories,&n);
    for (i=0;i<(size_t)n;++i) percent+=categories[i].percentage;
    CHECK(fabs(percent-100)<0.001);
    printf("Demo default rates: %zu rows, income %.2f expense %.2f balance %.2f\n",rows.count,income,expense,summary.balance);
    tx_list_clear(&restored);
    CHECK(export_transactions_csv("rows.csv",&rows));
    CHECK(import_transactions_csv("rows.csv",&restored,&rates,&skipped)==37 && !skipped && restored.count==rows.count);
    for (i=0;i<restored.count && i<rows.count;++i) CHECK(fabs(restored.items[i].amount_twd-rows.items[i].amount_twd)<0.0051 && !strcmp(restored.items[i].note,rows.items[i].note));
    fp=fopen("invalid.csv","wb");
    if(!fp) return 2;
    fputs("2026-01-01,收入,薪資,12abc\n2026-02-29,收入,薪資,10\n2026-01-01,支出,飲食,nan\n"
          "2026-01-01,?,飲食,100\n2026-01-01,支出,飲食,3,XYZ,1\n2026-01-01,支出,飲食,3,TWD,3,\"oops\n"
          "2026-01-01,支出,飲食,0,USD,2,餐點\n",fp);
    fclose(fp);
    tx_list_clear(&restored);
    CHECK(import_transactions_csv("invalid.csv",&restored,&rates,&skipped)==1 && skipped==6 && restored.count==1 && restored.items[0].amount_twd==64);
    if (argc>1 && !strcmp(argv[1],"--online")) {
        CHECK(fx_fetch_latest_rates(&rates,err,sizeof(err)) && rates.is_online);
        if (rates.is_online) printf("HTTPS USD %.5f JPY %.5f EUR %.5f KRW %.5f\n",rates.usd_to_twd,rates.jpy_to_twd,rates.eur_to_twd,rates.krw_to_twd);
        else puts(err);
    }
    tx_list_free(&rows); tx_list_free(&restored); db_close(&db);
    printf("%d checks, %d failures\n",checks,errors);
    return errors!=0;
}
