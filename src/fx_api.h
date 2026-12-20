#ifndef FX_API_H
#define FX_API_H

#include "finance_lib.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 使用 libcurl + cJSON 從免費公開 API (https://open.er-api.com/v6/latest/TWD)
 * 抓取最新即時匯率 (USD/JPY/EUR/KRW 對 TWD)。
 * 成功回傳 1，失敗回傳 0 並將錯誤原因寫入 err_buf (UTF-8)。
 */
int fx_fetch_latest_rates(ExchangeRates *out_rates, char *err_buf, size_t err_buf_size);

#ifdef __cplusplus
}
#endif

#endif /* FX_API_H */
