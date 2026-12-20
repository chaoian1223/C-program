#include "charts.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* 現代淺色配色表 */
#define CLR_BG          RGB(243, 245, 249)
#define CLR_CARD        RGB(255, 255, 255)
#define CLR_BORDER      RGB(220, 226, 236)
#define CLR_TEXT_DARK   RGB(30, 41, 59)
#define CLR_TEXT_MUTED  RGB(100, 116, 139)
#define CLR_INCOME      RGB(16, 185, 129)
#define CLR_EXPENSE     RGB(239, 68, 68)
#define CLR_BLUE        RGB(37, 99, 235)
#define CLR_AMBER       RGB(245, 158, 11)
#define CLR_GRID        RGB(232, 236, 242)
#define CLR_BAR_BG      RGB(226, 232, 240)

static const COLORREF PIE_PALETTE[CAT_COUNT] = {
    RGB(239, 68, 68),   /* 飲食 - 紅 */
    RGB(59, 130, 246),  /* 交通 - 藍 */
    RGB(168, 85, 247),  /* 娛樂 - 紫 */
    RGB(245, 158, 11),  /* 購物 - 橘黃 */
    RGB(16, 185, 129),  /* 醫療 - 綠 */
    RGB(6, 182, 212),   /* 教育 - 青 */
    RGB(99, 102, 241),  /* 居住 - 靛藍 */
    RGB(20, 184, 166),  /* 薪資 */
    RGB(236, 72, 153),  /* 獎金 */
    RGB(132, 204, 22),  /* 投資 */
    RGB(148, 163, 184)  /* 其他 - 灰 */
};

void charts_utf8_to_wide(const char *utf8, wchar_t *out_w, int out_cch) {
    if (!out_w || out_cch <= 0) return;
    if (!utf8 || utf8[0] == '\0') {
        out_w[0] = L'\0';
        return;
    }
    if (MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out_w, out_cch) <= 0) {
        out_w[0] = L'\0';
    }
}

static HFONT make_font(int height, int weight) {
    return CreateFontW(
        height, 0, 0, 0, weight, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
        L"Microsoft JhengHei UI"
    );
}

static void format_money_w(double val, wchar_t *out, int out_cch) {
    long long rounded = (long long)(val >= 0.0 ? (val + 0.5) : (val - 0.5));
    wchar_t raw[64];
    wchar_t tmp[64];
    int len, i, j = 0, neg = 0;

    if (rounded < 0) {
        neg = 1;
        rounded = -rounded;
    }
    swprintf(raw, 64, L"%lld", rounded);
    len = (int)wcslen(raw);

    for (i = 0; i < len; i++) {
        if (i > 0 && ((len - i) % 3 == 0)) {
            tmp[j++] = L',';
        }
        tmp[j++] = raw[i];
    }
    tmp[j] = L'\0';

    if (neg) {
        swprintf(out, out_cch, L"-$%ls", tmp);
    } else {
        swprintf(out, out_cch, L"$%ls", tmp);
    }
}

static void draw_round_card(HDC hdc, const RECT *r, COLORREF fill, COLORREF border, int radius) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HBRUSH old_br = (HBRUSH)SelectObject(hdc, br);
    HPEN old_pen = (HPEN)SelectObject(hdc, pen);

    RoundRect(hdc, r->left, r->top, r->right, r->bottom, radius, radius);

    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pen);
    DeleteObject(br);
    DeleteObject(pen);
}

static void draw_color_accent_strip(HDC hdc, const RECT *card, COLORREF color) {
    RECT strip = { card->left + 1, card->top + 10, card->left + 6, card->bottom - 10 };
    HBRUSH br = CreateSolidBrush(color);
    FillRect(hdc, &strip, br);
    DeleteObject(br);
}

static void draw_kpi_cards(
    HDC hdc,
    const RECT *row,
    const FinanceSummary *summary,
    const char *scope_label_utf8
) {
    int gap = 12;
    int total_w = row->right - row->left;
    int card_w = (total_w - gap * 3) / 4;
    int i;
    HFONT f_title = make_font(-13, FW_SEMIBOLD);
    HFONT f_val   = make_font(-24, FW_BOLD);
    HFONT f_sub   = make_font(-12, FW_NORMAL);
    HFONT old_font = (HFONT)SelectObject(hdc, f_title);
    wchar_t scope_w[64];
    wchar_t titles[4][96];
    wchar_t val_str[64];
    wchar_t sub_str[96];
    COLORREF accents[4];

    charts_utf8_to_wide(scope_label_utf8 ? scope_label_utf8 : "目前檢視", scope_w, 64);
    swprintf(titles[0], 96, L"%ls總收入", scope_w);
    swprintf(titles[1], 96, L"%ls總支出", scope_w);
    swprintf(titles[2], 96, L"%ls結餘", scope_w);
    swprintf(titles[3], 96, L"預算使用率");

    accents[0] = CLR_INCOME;
    accents[1] = CLR_EXPENSE;
    accents[2] = (summary->balance >= 0.0) ? CLR_BLUE : CLR_EXPENSE;
    if (summary->budget_limit <= 0.0) accents[3] = CLR_BLUE;
    else if (summary->is_over_budget) accents[3] = CLR_EXPENSE;
    else if (summary->budget_usage_pct >= 75.0) accents[3] = CLR_AMBER;
    else accents[3] = CLR_INCOME;

    SetBkMode(hdc, TRANSPARENT);

    for (i = 0; i < 4; i++) {
        RECT c;
        RECT rt, rv, rs;
        c.left = row->left + i * (card_w + gap);
        c.top = row->top;
        c.right = (i == 3) ? row->right : (c.left + card_w);
        c.bottom = row->bottom;

        draw_round_card(hdc, &c, CLR_CARD, CLR_BORDER, 10);
        draw_color_accent_strip(hdc, &c, accents[i]);

        rt.left = c.left + 18; rt.top = c.top + 10; rt.right = c.right - 12; rt.bottom = c.top + 30;
        rv.left = c.left + 18; rv.top = c.top + 30; rv.right = c.right - 12; rv.bottom = c.top + 62;
        rs.left = c.left + 18; rs.top = c.top + 62; rs.right = c.right - 12; rs.bottom = c.bottom - 6;

        SelectObject(hdc, f_title);
        SetTextColor(hdc, CLR_TEXT_MUTED);
        DrawTextW(hdc, titles[i], -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        if (i == 0) {
            format_money_w(summary->total_income, val_str, 64);
            SelectObject(hdc, f_val);
            SetTextColor(hdc, CLR_INCOME);
            DrawTextW(hdc, val_str, -1, &rv, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            SelectObject(hdc, f_sub);
            SetTextColor(hdc, CLR_TEXT_MUTED);
            DrawTextW(hdc, L"已換算為新台幣 (TWD)", -1, &rs, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        } else if (i == 1) {
            format_money_w(summary->total_expense, val_str, 64);
            SelectObject(hdc, f_val);
            SetTextColor(hdc, CLR_EXPENSE);
            DrawTextW(hdc, val_str, -1, &rv, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            SelectObject(hdc, f_sub);
            SetTextColor(hdc, CLR_TEXT_MUTED);
            DrawTextW(hdc, L"含外幣即時匯率換算", -1, &rs, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        } else if (i == 2) {
            format_money_w(summary->balance, val_str, 64);
            SelectObject(hdc, f_val);
            SetTextColor(hdc, accents[2]);
            DrawTextW(hdc, val_str, -1, &rv, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            SelectObject(hdc, f_sub);
            SetTextColor(hdc, CLR_TEXT_MUTED);
            if (summary->total_income > 0.0) {
                double save_rate = (summary->balance / summary->total_income) * 100.0;
                swprintf(sub_str, 96, L"儲蓄率：%.1f%%", save_rate);
            } else {
                swprintf(sub_str, 96, L"收入減去支出");
            }
            DrawTextW(hdc, sub_str, -1, &rs, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        } else {
            /* 預算進度條卡片 */
            wchar_t limit_w[48];
            int bar_y = c.top + 56;
            int bar_h = 8;
            int bar_left = c.left + 18;
            int bar_right = c.right - 16;
            RECT bar_bg = { bar_left, bar_y, bar_right, bar_y + bar_h };
            HBRUSH bg_br = CreateSolidBrush(CLR_BAR_BG);
            double ratio = (summary->budget_limit > 0.0) ? (summary->total_expense / summary->budget_limit) : 0.0;
            if (ratio < 0.0) ratio = 0.0;
            if (ratio > 1.0) ratio = 1.0;

            if (summary->budget_limit > 0.0) {
                swprintf(val_str, 64, L"%.1f%%", summary->budget_usage_pct);
            } else {
                swprintf(val_str, 64, L"未設定");
            }
            SelectObject(hdc, f_val);
            SetTextColor(hdc, accents[3]);
            rv.bottom = c.top + 55;
            DrawTextW(hdc, val_str, -1, &rv, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            FillRect(hdc, &bar_bg, bg_br);
            DeleteObject(bg_br);

            if (ratio > 0.0) {
                RECT bar_fill = {
                    bar_left, bar_y,
                    bar_left + (int)((bar_right - bar_left) * ratio),
                    bar_y + bar_h
                };
                HBRUSH fg_br = CreateSolidBrush(accents[3]);
                FillRect(hdc, &bar_fill, fg_br);
                DeleteObject(fg_br);
            }

            format_money_w(summary->budget_limit, limit_w, 48);
            if (summary->is_over_budget) {
                swprintf(sub_str, 96, L"超支警示！預算上限 %ls", limit_w);
                SetTextColor(hdc, CLR_EXPENSE);
            } else {
                swprintf(sub_str, 96, L"月預算上限：%ls", limit_w);
                SetTextColor(hdc, CLR_TEXT_MUTED);
            }
            rs.top = bar_y + bar_h + 2;
            SelectObject(hdc, f_sub);
            DrawTextW(hdc, sub_str, -1, &rs, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    }

    SelectObject(hdc, old_font);
    DeleteObject(f_title);
    DeleteObject(f_val);
    DeleteObject(f_sub);
}

/* 將所有分類放入可用高度，資料少時維持寬鬆間距。 */
static int chart_legend_row_height(int available_height, int rows) {
    int height = rows > 0 ? available_height / rows : 0;
    return height > 24 ? 24 : height;
}

/* 本圖以 5000 的倍數為上限、分成 4 格；刻度最多有兩位小數。 */
static void chart_format_axis_tick(double value, wchar_t *out, int out_cch) {
    if (value < 1000.0) {
        swprintf(out, out_cch, L"%.0f", value);
    } else {
        double thousands = value / 1000.0;
        if (fabs(thousands - floor(thousands + 0.5)) < 0.000001) {
            swprintf(out, out_cch, L"%.0fk", thousands);
        } else {
            swprintf(out, out_cch, L"%.2fk", thousands);
        }
    }
}

static void draw_donut_chart_panel(
    HDC hdc,
    const RECT *panel,
    const CategoryStat cat_stats[CAT_COUNT],
    int nonzero_count,
    double total_expense
) {
    HFONT f_head = make_font(-14, FW_BOLD);
    HFONT f_leg  = make_font(-12, FW_NORMAL);
    HFONT f_ctr  = make_font(-13, FW_SEMIBOLD);
    HFONT f_ctr_big = make_font(-16, FW_BOLD);
    HFONT old_font;
    RECT rt;
    int avail_h, diameter, cx, cy, r_outer, r_inner;
    int legend_x, legend_y, legend_row_h;
    int i, shown = 0, rows = 0, swatch_top;

    draw_round_card(hdc, panel, CLR_CARD, CLR_BORDER, 10);
    SetBkMode(hdc, TRANSPARENT);

    old_font = (HFONT)SelectObject(hdc, f_head);
    SetTextColor(hdc, CLR_TEXT_DARK);
    rt.left = panel->left + 16; rt.top = panel->top + 10; rt.right = panel->right - 16; rt.bottom = panel->top + 32;
    DrawTextW(hdc, L"支出分類佔比（甜甜圈圖）", -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (nonzero_count <= 0 || total_expense <= 0.0) {
        RECT empty_r = { panel->left + 20, panel->top + 40, panel->right - 20, panel->bottom - 20 };
        SelectObject(hdc, f_leg);
        SetTextColor(hdc, CLR_TEXT_MUTED);
        DrawTextW(hdc, L"目前篩選條件下尚無支出紀錄", -1, &empty_r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, old_font);
        DeleteObject(f_head);
        DeleteObject(f_leg);
        DeleteObject(f_ctr);
        DeleteObject(f_ctr_big);
        return;
    }

    avail_h = (panel->bottom - panel->top) - 52;
    diameter = avail_h - 8;
    if (diameter > (panel->right - panel->left) * 46 / 100) {
        diameter = (panel->right - panel->left) * 46 / 100;
    }
    if (diameter < 80) diameter = 80;

    r_outer = diameter / 2;
    r_inner = r_outer * 58 / 100;
    cx = panel->left + 24 + r_outer;
    cy = panel->top + 42 + avail_h / 2;

    /* 繪製扇形 */
    {
        double start_deg = 90.0; /* 從 12 點鐘方向開始順時針繪製 */
        for (i = 0; i < CAT_COUNT; i++) {
            if (cat_stats[i].amount <= 0.0) continue;
            {
                double sweep_deg = (cat_stats[i].amount / total_expense) * 360.0;
                double end_deg = start_deg - sweep_deg;
                /* 若僅單一分類佔 100%，改用 Ellipse 繪製完整圓環 */
                HBRUSH br = CreateSolidBrush(PIE_PALETTE[cat_stats[i].category % CAT_COUNT]);
                HPEN pen = CreatePen(PS_SOLID, 1, CLR_CARD);
                HBRUSH old_br = (HBRUSH)SelectObject(hdc, br);
                HPEN old_pen = (HPEN)SelectObject(hdc, pen);

                if (sweep_deg >= 359.9) {
                    Ellipse(hdc, cx - r_outer, cy - r_outer, cx + r_outer, cy + r_outer);
                } else {
                    double rad_start = start_deg * M_PI / 180.0;
                    double rad_end   = end_deg * M_PI / 180.0;
                    int x1 = cx + (int)(cos(rad_start) * r_outer);
                    int y1 = cy - (int)(sin(rad_start) * r_outer);
                    int x2 = cx + (int)(cos(rad_end) * r_outer);
                    int y2 = cy - (int)(sin(rad_end) * r_outer);
                    /* Win32 Pie 預設逆時針，所以傳入 (end -> start) 即呈現順時針 */
                    Pie(hdc, cx - r_outer, cy - r_outer, cx + r_outer, cy + r_outer, x2, y2, x1, y1);
                }

                SelectObject(hdc, old_br);
                SelectObject(hdc, old_pen);
                DeleteObject(br);
                DeleteObject(pen);

                start_deg = end_deg;
            }
        }
    }

    /* 挖空中心圓形成甜甜圈圖 */
    {
        HBRUSH hole_br = CreateSolidBrush(CLR_CARD);
        HPEN hole_pen = CreatePen(PS_SOLID, 1, CLR_CARD);
        HBRUSH old_br = (HBRUSH)SelectObject(hdc, hole_br);
        HPEN old_pen = (HPEN)SelectObject(hdc, hole_pen);
        Ellipse(hdc, cx - r_inner, cy - r_inner, cx + r_inner, cy + r_inner);
        SelectObject(hdc, old_br);
        SelectObject(hdc, old_pen);
        DeleteObject(hole_br);
        DeleteObject(hole_pen);
    }

    /* 中心總支出文字 */
    {
        RECT c1 = { cx - r_inner, cy - 20, cx + r_inner, cy };
        RECT c2 = { cx - r_inner, cy, cx + r_inner, cy + 22 };
        wchar_t money[48];
        format_money_w(total_expense, money, 48);

        SelectObject(hdc, f_ctr);
        SetTextColor(hdc, CLR_TEXT_MUTED);
        DrawTextW(hdc, L"總支出", -1, &c1, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        SelectObject(hdc, f_ctr_big);
        SetTextColor(hdc, CLR_TEXT_DARK);
        DrawTextW(hdc, money, -1, &c2, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    /* 圖例與圓環使用同一組分類，不遺漏第八項以後的資料。 */
    legend_x = cx + r_outer + 24;
    legend_y = panel->top + 46;
    for (i = 0; i < CAT_COUNT; i++) {
        if (cat_stats[i].amount > 0.0) rows++;
    }
    legend_row_h = chart_legend_row_height(panel->bottom - legend_y - 12, rows);
    swatch_top = (legend_row_h - 8) / 2;
    SelectObject(hdc, f_leg);

    for (i = 0; i < CAT_COUNT && legend_row_h >= 12; i++) {
        if (cat_stats[i].amount <= 0.0) continue;
        {
            int row_top = legend_y + shown * legend_row_h;
            RECT sw = { legend_x, row_top + swatch_top, legend_x + 12, row_top + swatch_top + 8 };
            HBRUSH br = CreateSolidBrush(PIE_PALETTE[cat_stats[i].category % CAT_COUNT]);
            wchar_t cat_w[32];
            wchar_t money_w[48];
            wchar_t line_w[96];
            RECT lr = { legend_x + 18, legend_y + shown * legend_row_h, panel->right - 14, legend_y + (shown + 1) * legend_row_h };

            FillRect(hdc, &sw, br);
            DeleteObject(br);

            charts_utf8_to_wide(category_to_zh(cat_stats[i].category), cat_w, 32);
            format_money_w(cat_stats[i].amount, money_w, 48);
            swprintf(line_w, 96, L"%ls  %.1f%%  (%ls)", cat_w, cat_stats[i].percentage, money_w);

            SetTextColor(hdc, CLR_TEXT_DARK);
            DrawTextW(hdc, line_w, -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            shown++;
        }
    }

    SelectObject(hdc, old_font);
    DeleteObject(f_head);
    DeleteObject(f_leg);
    DeleteObject(f_ctr);
    DeleteObject(f_ctr_big);
}

static void draw_bar_chart_panel(
    HDC hdc,
    const RECT *panel,
    const MonthlyStat months[RECENT_MONTHS]
) {
    HFONT f_head = make_font(-14, FW_BOLD);
    HFONT f_axis = make_font(-11, FW_NORMAL);
    HFONT old_font;
    RECT rt;
    int plot_left, plot_right, plot_top, plot_bottom, plot_w, plot_h;
    double max_val = 1000.0;
    int i;
    int steps = 4;

    draw_round_card(hdc, panel, CLR_CARD, CLR_BORDER, 10);
    SetBkMode(hdc, TRANSPARENT);

    old_font = (HFONT)SelectObject(hdc, f_head);
    SetTextColor(hdc, CLR_TEXT_DARK);
    rt.left = panel->left + 16; rt.top = panel->top + 10; rt.right = panel->right - 160; rt.bottom = panel->top + 32;
    DrawTextW(hdc, L"近 6 個月收支趨勢（雙長條圖）", -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* 右上角圖例 */
    {
        RECT s_in = { panel->right - 140, panel->top + 15, panel->right - 128, panel->top + 27 };
        RECT t_in = { panel->right - 123, panel->top + 10, panel->right - 85, panel->top + 32 };
        RECT s_ex = { panel->right - 78, panel->top + 15, panel->right - 66, panel->top + 27 };
        RECT t_ex = { panel->right - 61, panel->top + 10, panel->right - 18, panel->top + 32 };
        HBRUSH b_in = CreateSolidBrush(CLR_INCOME);
        HBRUSH b_ex = CreateSolidBrush(CLR_EXPENSE);

        FillRect(hdc, &s_in, b_in);
        FillRect(hdc, &s_ex, b_ex);
        DeleteObject(b_in);
        DeleteObject(b_ex);

        SelectObject(hdc, f_axis);
        SetTextColor(hdc, CLR_TEXT_MUTED);
        DrawTextW(hdc, L"收入", -1, &t_in, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextW(hdc, L"支出", -1, &t_ex, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    for (i = 0; i < RECENT_MONTHS; i++) {
        if (months[i].income > max_val) max_val = months[i].income;
        if (months[i].expense > max_val) max_val = months[i].expense;
    }
    /* 向上取整至 5000 的倍數，讓 Y 軸刻度整齊美觀 */
    max_val = ceil(max_val / 5000.0) * 5000.0;
    if (max_val < 5000.0) max_val = 5000.0;

    plot_left   = panel->left + 58;
    plot_right  = panel->right - 20;
    plot_top    = panel->top + 44;
    plot_bottom = panel->bottom - 34;
    plot_w = plot_right - plot_left;
    plot_h = plot_bottom - plot_top;

    /* 繪製水平參考線與 Y 軸刻度 */
    {
        HPEN grid_pen = CreatePen(PS_SOLID, 1, CLR_GRID);
        HPEN old_pen = (HPEN)SelectObject(hdc, grid_pen);
        SelectObject(hdc, f_axis);
        SetTextColor(hdc, CLR_TEXT_MUTED);

        for (i = 0; i <= steps; i++) {
            int y = plot_bottom - (plot_h * i / steps);
            double tick_val = max_val * i / steps;
            wchar_t tick_w[32];
            RECT tr = { panel->left + 6, y - 9, plot_left - 8, y + 9 };

            MoveToEx(hdc, plot_left, y, NULL);
            LineTo(hdc, plot_right, y);

            chart_format_axis_tick(tick_val, tick_w, 32);
            DrawTextW(hdc, tick_w, -1, &tr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }

        SelectObject(hdc, old_pen);
        DeleteObject(grid_pen);
    }

    /* 繪製每月收入/支出雙長條 */
    if (plot_w > 0 && plot_h > 0) {
        int group_w = plot_w / RECENT_MONTHS;
        int bar_w = group_w * 28 / 100;
        int inner_gap = 4;
        HBRUSH b_in = CreateSolidBrush(CLR_INCOME);
        HBRUSH b_ex = CreateSolidBrush(CLR_EXPENSE);

        if (bar_w < 8) bar_w = 8;
        if (bar_w > 26) bar_w = 26;

        SelectObject(hdc, f_axis);

        for (i = 0; i < RECENT_MONTHS; i++) {
            int center_x = plot_left + i * group_w + group_w / 2;
            int h_in = (int)((months[i].income / max_val) * plot_h);
            int h_ex = (int)((months[i].expense / max_val) * plot_h);
            RECT r_in = { center_x - bar_w - inner_gap / 2, plot_bottom - h_in, center_x - inner_gap / 2, plot_bottom };
            RECT r_ex = { center_x + inner_gap / 2, plot_bottom - h_ex, center_x + inner_gap / 2 + bar_w, plot_bottom };
            RECT lbl_r = { plot_left + i * group_w, plot_bottom + 6, plot_left + (i + 1) * group_w, plot_bottom + 26 };
            wchar_t m_w[16];

            if (months[i].income > 0.0 && h_in < 2) r_in.top = plot_bottom - 2;
            if (months[i].expense > 0.0 && h_ex < 2) r_ex.top = plot_bottom - 2;

            if (months[i].income > 0.0) FillRect(hdc, &r_in, b_in);
            if (months[i].expense > 0.0) FillRect(hdc, &r_ex, b_ex);

            /* 月份標籤顯示 MM 月 (e.g. 2026-12 -> 12月) */
            charts_utf8_to_wide(months[i].month + 5, m_w, 16);
            wcscat(m_w, L"月");
            SetTextColor(hdc, CLR_TEXT_MUTED);
            DrawTextW(hdc, m_w, -1, &lbl_r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        DeleteObject(b_in);
        DeleteObject(b_ex);
    }

    SelectObject(hdc, old_font);
    DeleteObject(f_head);
    DeleteObject(f_axis);
}

void charts_draw_dashboard(
    HDC hdc,
    const RECT *area,
    const FinanceSummary *summary,
    const CategoryStat cat_stats[CAT_COUNT],
    int nonzero_cat_count,
    const MonthlyStat months[RECENT_MONTHS],
    const char *summary_scope_label_utf8
) {
    int w = area->right - area->left;
    int h = area->bottom - area->top;
    HDC mem_dc;
    HBITMAP mem_bmp, old_bmp;
    HBRUSH bg_br;
    RECT local = { 0, 0, w, h };
    RECT kpi_row, donut_rect, bar_rect;
    int left_w;

    if (w <= 0 || h <= 0) return;

    /* 雙緩衝 (Double Buffering) 避免視窗重繪閃爍 */
    mem_dc = CreateCompatibleDC(hdc);
    mem_bmp = CreateCompatibleBitmap(hdc, w, h);
    old_bmp = (HBITMAP)SelectObject(mem_dc, mem_bmp);

    bg_br = CreateSolidBrush(CLR_BG);
    FillRect(mem_dc, &local, bg_br);
    DeleteObject(bg_br);

    /* KPI 卡片列 */
    kpi_row.left = 0;
    kpi_row.top = 0;
    kpi_row.right = w;
    kpi_row.bottom = 90;
    draw_kpi_cards(mem_dc, &kpi_row, summary, summary_scope_label_utf8);

    /* 中間圖表列 */
    left_w = w * 46 / 100;
    donut_rect.left = 0;
    donut_rect.top = kpi_row.bottom + 12;
    donut_rect.right = left_w - 6;
    donut_rect.bottom = h;

    bar_rect.left = left_w + 6;
    bar_rect.top = kpi_row.bottom + 12;
    bar_rect.right = w;
    bar_rect.bottom = h;

    draw_donut_chart_panel(mem_dc, &donut_rect, cat_stats, nonzero_cat_count, summary->total_expense);
    draw_bar_chart_panel(mem_dc, &bar_rect, months);

    BitBlt(hdc, area->left, area->top, w, h, mem_dc, 0, 0, SRCCOPY);

    SelectObject(mem_dc, old_bmp);
    DeleteObject(mem_bmp);
    DeleteDC(mem_dc);
}
