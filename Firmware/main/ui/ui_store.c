// Settings and LT1 tests of the user interface, NVS partition "nvs_ui" (see ui_store.h)
#include "ui_store.h"
#include <string.h>
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"

static const char *TAG = "ui_store";
#define PARTITION "nvs_ui"
#define NAMESPACE "ui"
#define VERSION   1             // Saved with every blob: a blob of another version is ignored

ui_store_t g_ui_store;

static bool s_ready = false;
static bool s_dirty = false;
static uint32_t s_changed_ms = 0, s_now_ms = 0;
static ui_store_t s_saved;      // What is in flash: only the parts that differ are written

static void defaults(ui_store_t *s)
{
    memset(s, 0, sizeof(*s));
    const int z[HR_ZONES] = {100, 118, 133, 150, 161};
    memcpy(s->zones, z, sizeof(z));
    s->iv = (iv_settings_t){600, 240, 240, 5, 150, 160};
    s->lt1 = (lt1_settings_t){150, 15, 240, 1.00f, 0.50f};
    vo2_defaults(&s->vo2);
}

// Blob = version byte + data
static void get_blob(nvs_handle_t h, const char *key, void *data, size_t size)
{
    static uint8_t buf[1 + sizeof(ui_store_t)];
    size_t len = sizeof(buf);
    if (nvs_get_blob(h, key, buf, &len) == ESP_OK && len == size + 1 && buf[0] == VERSION) memcpy(data, buf + 1, size);
}

static void set_blob(nvs_handle_t h, const char *key, const void *data, const void *saved, size_t size)
{
    if (memcmp(data, saved, size) == 0) return;
    static uint8_t buf[1 + sizeof(ui_store_t)];
    buf[0] = VERSION;
    memcpy(buf + 1, data, size);
    const esp_err_t err = nvs_set_blob(h, key, buf, size + 1);
    if (err != ESP_OK) ESP_LOGW(TAG, "nvs_set_blob %s: %s", key, esp_err_to_name(err));
}

void UiStore_load(void)
{
    defaults(&g_ui_store);
    // First boot with this partition: its flash holds what was there before (old partition table): erased
    esp_err_t err = nvs_flash_init_partition(PARTITION);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_ui: %s, erased", esp_err_to_name(err));
        nvs_flash_erase_partition(PARTITION);
        err = nvs_flash_init_partition(PARTITION);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_ui unusable: %s (nothing saved)", esp_err_to_name(err));
        s_saved = g_ui_store;
        return;
    }
    // Not formatted by us yet (no "fmt" key): its pages may be leftovers of the old partition table, erased once
    nvs_handle_t h;
    uint8_t fmt = 0;
    if (nvs_open_from_partition(PARTITION, NAMESPACE, NVS_READWRITE, &h) == ESP_OK) {
        nvs_get_u8(h, "fmt", &fmt);
        nvs_close(h);
    }
    if (fmt != 1) {
        ESP_LOGI(TAG, "nvs_ui: first use, erased");
        nvs_flash_deinit_partition(PARTITION);
        nvs_flash_erase_partition(PARTITION);
        if (nvs_flash_init_partition(PARTITION) != ESP_OK) { s_saved = g_ui_store; return; }
        if (nvs_open_from_partition(PARTITION, NAMESPACE, NVS_READWRITE, &h) == ESP_OK) {
            nvs_set_u8(h, "fmt", 1);
            nvs_commit(h);
            nvs_close(h);
        }
    }
    s_ready = true;
    if (nvs_open_from_partition(PARTITION, NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        ui_store_t *s = &g_ui_store;
        get_blob(h, "zones", s->zones, sizeof(s->zones));
        get_blob(h, "iv", &s->iv, sizeof(s->iv));
        get_blob(h, "lt1", &s->lt1, sizeof(s->lt1));
        get_blob(h, "vo2", &s->vo2, sizeof(s->vo2));
        get_blob(h, "hist_n", &s->history_count, sizeof(s->history_count));
        get_blob(h, "hist", s->history, sizeof(s->history));
        get_blob(h, "last", &s->last, sizeof(s->last));
        nvs_close(h);
        if (s->history_count > LT1_HISTORY) s->history_count = LT1_HISTORY;
        if (s->last.count > LT1_MAX_STAGES) s->last.count = 0;
    }
    s_saved = g_ui_store;
}

static void save(void)
{
    s_dirty = false;
    if (!s_ready) return;
    nvs_handle_t h;
    if (nvs_open_from_partition(PARTITION, NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return;
    const ui_store_t *s = &g_ui_store;
    set_blob(h, "zones", s->zones, s_saved.zones, sizeof(s->zones));
    set_blob(h, "iv", &s->iv, &s_saved.iv, sizeof(s->iv));
    set_blob(h, "lt1", &s->lt1, &s_saved.lt1, sizeof(s->lt1));
    set_blob(h, "vo2", &s->vo2, &s_saved.vo2, sizeof(s->vo2));
    set_blob(h, "hist_n", &s->history_count, &s_saved.history_count, sizeof(s->history_count));
    set_blob(h, "hist", s->history, s_saved.history, sizeof(s->history));
    set_blob(h, "last", &s->last, &s_saved.last, sizeof(s->last));
    if (nvs_commit(h) == ESP_OK) s_saved = g_ui_store;
    nvs_close(h);
}

void UiStore_changed(void)
{
    s_dirty = true;
    s_changed_ms = s_now_ms;
}

void UiStore_poll(uint32_t now_ms)
{
    s_now_ms = now_ms;
    if (s_dirty && now_ms - s_changed_ms >= UI_STORE_DELAY_MS) save();
}

void UiStore_flush(void)
{
    if (s_dirty) save();
}

void UiStore_addTest(const lt1_record_t *rec, const lt1_last_t *last)
{
    ui_store_t *s = &g_ui_store;
    memmove(&s->history[1], &s->history[0], sizeof(s->history[0]) * (LT1_HISTORY - 1));
    s->history[0] = *rec;
    if (s->history_count < LT1_HISTORY) s->history_count++;
    s->last = *last;
    save();
}
