#ifndef CHARTS_H
#define CHARTS_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "finance_lib.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 繪製整個儀表板視覺化區域 (使用雙緩衝防閃爍):
 * - 4 張 KPI 摘要卡片 (收入 / 支出 / 結餘 / 預算進度條)
 * - 支出分類甜甜圈圖 (Donut Chart) + 圖例
 * - 近 6 個月收支趨勢雙長條圖 (Grouped Bar Chart)
 */
void charts_draw_dashboard(
    HDC hdc,
    const RECT *area,
    const FinanceSummary *summary,
    const CategoryStat cat_stats[CAT_COUNT],
    int nonzero_cat_count,
    const MonthlyStat months[RECENT_MONTHS],
    const char *summary_scope_label_utf8
);

/* 輔助: UTF-8 <-> UTF-16 字串轉換 */
void charts_utf8_to_wide(const char *utf8, wchar_t *out_w, int out_cch);

#ifdef __cplusplus
}
#endif

#endif /* CHARTS_H */
