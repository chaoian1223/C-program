/* MSVC x64 developer prompt, from repository root:
   cl /nologo /utf-8 /Isrc tests\savings_test.c src\finance_lib.c /Fe:savings_test.exe
*/
#include "finance_lib.h"
#include <float.h>
#include <math.h>
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { printf("FAIL line %d\n", __LINE__); return 1; } ++checks; } while (0)

int main(void) {
    int checks = 0;
    Transaction tx[2] = {0};
    TransactionList list = {0};
    FinanceSummary month;
    double pct = 0;
    list.items = tx;
    list.count = 2;
    tx[0].type = TX_INCOME;
    tx[0].amount_twd = 30000;
    tx[1].type = TX_EXPENSE;
    tx[1].amount_twd = 18000;
    calc_summary(&list, 0, &month);
    CHECK(savings_rate(&month, &pct) && fabs(pct - 40.0) < 1e-9);
    CHECK(!savings_rate(&month, NULL));
    CHECK(!savings_rate(NULL, &pct));
    tx[1].amount_twd = 33000;
    calc_summary(&list, 0, &month);
    CHECK(savings_rate(&month, &pct) && fabs(pct + 10.0) < 1e-9);
    tx[1].amount_twd = 30000;
    calc_summary(&list, 0, &month);
    CHECK(savings_rate(&month, &pct) && pct == 0);
    tx[1].amount_twd = 0;
    calc_summary(&list, 0, &month);
    CHECK(savings_rate(&month, &pct) && pct == 100);
    month.total_income = 0;
    CHECK(!savings_rate(&month, &pct) && pct == 100);
    month.total_income = -1;
    CHECK(!savings_rate(&month, &pct));
    month.total_income = NAN;
    CHECK(!savings_rate(&month, &pct));
    month.total_income = 1;
    month.balance = INFINITY;
    CHECK(!savings_rate(&month, &pct));
    month.balance = DBL_MAX;
    CHECK(!savings_rate(&month, &pct) && pct == 100);
    printf("%d savings checks passed\n", checks);
    return 0;
}
