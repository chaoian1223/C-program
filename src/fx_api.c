#include "fx_api.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <curl/curl.h>
#include "cJSON.h"

#define FX_API_URL "https://open.er-api.com/v6/latest/TWD"

/* 動態接收 HTTP 回應內容的緩衝區 */
typedef struct {
    char  *data;
    size_t size;
} MemoryBuffer;

static size_t fx_curl_write_cb(void *contents, size_t size, size_t nmemb, void *userp) {
    size_t total = size * nmemb;
    MemoryBuffer *mem = (MemoryBuffer *)userp;
    char *ptr = (char *)realloc(mem->data, mem->size + total + 1);
    if (!ptr) {
        return 0; /* 記憶體不足，通知 libcurl 中止 */
    }
    mem->data = ptr;
    memcpy(&(mem->data[mem->size]), contents, total);
    mem->size += total;
    mem->data[mem->size] = '\0';
    return total;
}

static void set_err(char *err_buf, size_t err_buf_size, const char *msg) {
    if (err_buf && err_buf_size > 0) {
        strncpy(err_buf, msg ? msg : "未知錯誤", err_buf_size - 1);
        err_buf[err_buf_size - 1] = '\0';
    }
}

/* 尋找與執行檔同目錄的 curl-ca-bundle.crt 以進行 HTTPS 憑證驗證 */
static int find_ca_bundle_path(char *out_path, size_t out_size) {
    char exe_path[MAX_PATH];
    char *slash;
    DWORD attr;

    if (GetModuleFileNameA(NULL, exe_path, MAX_PATH) > 0) {
        slash = strrchr(exe_path, '\\');
        if (slash) {
            *(slash + 1) = '\0';
            snprintf(out_path, out_size, "%scurl-ca-bundle.crt", exe_path);
            attr = GetFileAttributesA(out_path);
            if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
                return 1;
            }
        }
    }

    snprintf(out_path, out_size, "third_party\\curl\\curl-ca-bundle.crt");
    attr = GetFileAttributesA(out_path);
    if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
        return 1;
    }

    return 0;
}

/* 從 cJSON 物件中取出某幣別並換算為「1 外幣 = ? TWD」 */
static int parse_inverse_rate(const cJSON *rates_obj, const char *code, double *out_to_twd) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(rates_obj, code);
    if (!cJSON_IsNumber(item) || item->valuedouble <= 0.0) {
        return 0;
    }
    *out_to_twd = 1.0 / item->valuedouble;
    return 1;
}

int fx_fetch_latest_rates(ExchangeRates *out_rates, char *err_buf, size_t err_buf_size) {
    CURL *curl = NULL;
    CURLcode res;
    long http_code = 0;
    MemoryBuffer chunk = {0};
    char ca_path[MAX_PATH];
    cJSON *root = NULL;
    const cJSON *result_item = NULL;
    const cJSON *rates_obj = NULL;
    ExchangeRates temp;
    time_t now;
    struct tm *t;

    if (!out_rates) {
        set_err(err_buf, err_buf_size, "無效的輸出參數");
        return 0;
    }

    curl_global_init(CURL_GLOBAL_DEFAULT);
    curl = curl_easy_init();
    if (!curl) {
        set_err(err_buf, err_buf_size, "libcurl 初始化失敗");
        curl_global_cleanup();
        return 0;
    }

    /* 設定 HTTPS 請求選項 */
    curl_easy_setopt(curl, CURLOPT_URL, FX_API_URL);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, fx_curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&chunk);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "PersonalFinanceWin32/1.0");
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

    if (find_ca_bundle_path(ca_path, sizeof(ca_path))) {
        curl_easy_setopt(curl, CURLOPT_CAINFO, ca_path);
    }

    res = curl_easy_perform(curl);
    if (res != CURLE_OK) {
        char msg[256];
        snprintf(msg, sizeof(msg), "連線失敗: %s", curl_easy_strerror(res));
        set_err(err_buf, err_buf_size, msg);
        curl_easy_cleanup(curl);
        free(chunk.data);
        curl_global_cleanup();
        return 0;
    }

    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    curl_easy_cleanup(curl);
    curl_global_cleanup();

    if (http_code != 200 || !chunk.data) {
        char msg[128];
        snprintf(msg, sizeof(msg), "匯率伺服器回應異常 (HTTP %ld)", http_code);
        set_err(err_buf, err_buf_size, msg);
        free(chunk.data);
        return 0;
    }

    /* 使用 cJSON 解析 API 回傳的 JSON 資料 */
    root = cJSON_Parse(chunk.data);
    free(chunk.data);
    if (!root) {
        set_err(err_buf, err_buf_size, "JSON 解析失敗");
        return 0;
    }

    result_item = cJSON_GetObjectItemCaseSensitive(root, "result");
    if (!cJSON_IsString(result_item) || strcmp(result_item->valuestring, "success") != 0) {
        set_err(err_buf, err_buf_size, "匯率 API 回傳失敗狀態");
        cJSON_Delete(root);
        return 0;
    }

    rates_obj = cJSON_GetObjectItemCaseSensitive(root, "rates");
    if (!cJSON_IsObject(rates_obj)) {
        set_err(err_buf, err_buf_size, "JSON 缺少 rates 欄位");
        cJSON_Delete(root);
        return 0;
    }

    fx_rates_init_default(&temp);
    if (!parse_inverse_rate(rates_obj, "USD", &temp.usd_to_twd) ||
        !parse_inverse_rate(rates_obj, "JPY", &temp.jpy_to_twd) ||
        !parse_inverse_rate(rates_obj, "EUR", &temp.eur_to_twd) ||
        !parse_inverse_rate(rates_obj, "KRW", &temp.krw_to_twd)) {
        set_err(err_buf, err_buf_size, "匯率欄位資料不完整");
        cJSON_Delete(root);
        return 0;
    }

    cJSON_Delete(root);

    now = time(NULL);
    t = localtime(&now);
    snprintf(temp.updated_at, sizeof(temp.updated_at), "%04d-%02d-%02d %02d:%02d:%02d",
             t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
             t->tm_hour, t->tm_min, t->tm_sec);
    temp.is_online = 1;

    *out_rates = temp;
    set_err(err_buf, err_buf_size, "");
    return 1;
}
