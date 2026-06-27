#include "app_display.h"

#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "bsp/esp-bsp.h"
#include "bsp/display.h"
#include "esp_heap_caps.h"
#include "esp_lvgl_port.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "appl.h"
#include "app_alarm_clock.h"
#include "app_config.h"
#include "app_net.h"
#include "app_ota.h"
#include "app_sdcard.h"
#include "app_state.h"
#ifndef APP_ENABLE_FLASH_BACKGROUND
#define APP_ENABLE_FLASH_BACKGROUND                  0
#endif
#if APP_ENABLE_FLASH_BACKGROUND
#include "img_bg_pic.h"
#endif
#include "ui.h"
#include "ui/vars.h"
#include "ui/screens.h"
#include "ui/images.h"

#define APP_DISPLAY_HISTORY_OBJ_UNUSED               ((lv_obj_t *)NULL)

static const char    *TAG                               = "AppDisplay";               // [-] logovaci tag modulu
static const uint32_t TAB_BAR_AUTO_HIDE_MS              = 5000UL;                     // [ms] doba do skryti horniho tab menu
static const uint32_t TAB_RETURN_OPEN_GUARD_MS          = 1000UL;                     // [ms] ochrana po otevreni tabu proti okamzitemu navratu
static const uint32_t PAGE_RETURN_OPEN_GUARD_MS         = 3000UL;                     // [ms] ochrana po otevreni page proti okamzitemu navratu
static const uint32_t MEM_INFO_UPDATE_MS                = 1000UL;                     // [ms] perioda obnovy vypisu pameti na System page
static const uint32_t LOG_VIEWER_UPDATE_MS              = 500UL;                      // [ms] perioda obnovy log viewer page
static const lv_opa_t MAIN_SIDE_PANEL_DIM_OPA           = 120;                        // [-] kryti Main panelu pri bocnim menu
static const lv_opa_t MAIN_AUX_WAKE_IDLE_OPA            = MAIN_SIDE_PANEL_DIM_OPA;    // [-] stejne kryti AUX/Temp panelu po idle jako pri bocnim menu
static const int32_t  UI_THEME_RESERVED                 = 0;                          // [-] rezerva, zatim bez akce
static const int32_t  UI_THEME_LIGHT                    = 1;                          // [-] EEZ theme Light
static const int32_t  UI_THEME_DARK                     = 2;                          // [-] EEZ theme Dark
static const uint32_t TOUCH_READ_ERROR_RESET_THRESHOLD  = 8U;                         // [-] pocet po sobe jdoucich chyb pred resetem touch
static const uint32_t TOUCH_RESET_RETRY_MS              = 3000UL;                     // [ms] minimalni odstup recovery resetu touch
static const int8_t   WIFI_RSSI_OFF                     = -127;                       // [dBm] hodnota pro vypnutou/neplatnou WiFi
static const int8_t   WIFI_RSSI_FULL_DBM                = -60;                        // [dBm] hranice plneho WiFi signalu
static const int8_t   WIFI_RSSI_2BAR_DBM                = -72;                        // [dBm] hranice pro dve carky WiFi
static const int8_t   WIFI_RSSI_1BAR_DBM                = -85;                        // [dBm] hranice pro jednu carku WiFi
static const int16_t  TAB_BAR_PULL_EDGE_PX              = 60;                         // [px] pasmo pro trigger stazeni horniho menu
static const int16_t  TAB_BAR_PULL_SHOW_PX              = 24;                         // [px] minimalni tah pro zobrazeni horniho menu
static const int16_t  MAIN_EDGE_MENU_SCREEN_W_PX        = 480;                        // [px] sirka obrazovky pro vypocet krajnich panelu
static const int16_t  MAIN_EDGE_MENU_EDGE_PX            = 32;                         // [px] aktivni pasmo u kraje pro bocni menu
static const int16_t  MAIN_EDGE_MENU_SWIPE_PX           = 42;                         // [px] minimalni delka swipu pro vysunuti bocniho menu
static const int16_t  MAIN_EDGE_MENU_SWIPE_DOMINANCE_PX = 12;                         // [px] kolik musi vodorovny tah prevazit svisly
static const int16_t  PAGE_HOME_SWIPE_START_Y_PX        = 440;                        // [px] spodni pasmo startu swipu zpet na Main
static const int16_t  PAGE_HOME_SWIPE_END_Y_PX          = 380;                        // [px] horni hranice tahu pro swipe zpet na Main
static const int16_t  PAGE_HOME_SWIPE_DOMINANCE_PX      = 30;                         // [px] kolik musi svisly tah prevazit vodorovny
// Graph page removed: old history nav-block swipe exclusion is no longer used.
static const uint32_t PAGE_HOME_FAST_SWIPE_TIME_MS      = 800UL;                      // [ms] maximalni cas rychleho swipu zpet na Main
static const int16_t  THERMO_EDIT_SWIPE_START_Y_PX      = 450;                        // [px] spodni pasmo startu swipu pro ukonceni editace
static const int16_t  THERMO_EDIT_SWIPE_END_Y_PX        = PAGE_HOME_SWIPE_END_Y_PX;    // [px] horni hranice tahu pro ukonceni editace
static const int16_t  THERMO_EDIT_SWIPE_DOMINANCE_PX    = PAGE_HOME_SWIPE_DOMINANCE_PX;// [px] dominance tahu pro ukonceni editace
static const uint32_t THERMO_EDIT_FAST_SWIPE_TIME_MS    = PAGE_HOME_FAST_SWIPE_TIME_MS;// [ms] maximalni cas swipu pro ukonceni editace
static const int16_t  MAIN_EDGE_MENU_VISIBLE_X          = 410;                        // [px] X pozice viditelneho praveho menu
static const int16_t  MAIN_EDGE_MENU_HIDDEN_X           = 480;                        // [px] X pozice schovaneho praveho menu
static const int16_t  MAIN_LEFT_EDGE_MENU_VISIBLE_X     = 0;                          // [px] X pozice viditelneho leveho menu
static const int16_t  MAIN_LEFT_EDGE_MENU_HIDDEN_X      = -70;                        // [px] X pozice schovaneho leveho menu
static const int16_t  MAIN_EDGE_MENU_ANIM_STEP_PX       = 5;                          // [px] krok animace bocnich menu
static const uint32_t MAIN_EDGE_MENU_HOLD_MS            = 5000UL;                     // [ms] jak dlouho zustane bocni menu vysunute
static const int16_t  MAIN_LIGHT_TOP_MENU_VISIBLE_Y     = 0;                          // [px] Y pozice vysunuteho horniho menu
static const int16_t  MAIN_LIGHT_TOP_MENU_HIDDEN_Y      = -90;                        // [px] Y pozice schovaneho horniho menu
static const int16_t  MAIN_LIGHT_TOP_MENU_EDGE_Y_PX     = 10;                         // [px] horni hrana pro start swipu
static const int16_t  MAIN_LIGHT_TOP_MENU_SHOW_Y_PX     = 100;                        // [px] minimalni Y pro potvrzeni swipu dolu
static const int16_t  MAIN_LIGHT_TOP_MENU_DOMINANCE_PX  = 30;                         // [px] kolik musi svisly tah prevazit vodorovny
static const int16_t  HISTORY_TAB_SWIPE_PX              = 55;                         // [px] minimalni swipe pro historicke grafy
static const int16_t  HISTORY_TAB_SWIPE_DOMINANCE_PX    = 18;                         // [px] dominance tahu pro prepinani historie
static const uint32_t HISTORY_FAST_SWIPE_TIME_MS        = 260UL;                      // [ms] limit rychleho swipu v historii

static const int16_t  TEMP_HISTORY_MIN_X10              = 150;                        // [0.1 C] dolni rozsah grafu teploty
static const int16_t  TEMP_HISTORY_MAX_X10              = 300;                        // [0.1 C] horni rozsah grafu teploty
static const int16_t  RH_HISTORY_MIN_X10                = 200;                        // [0.1 %RH] dolni rozsah grafu vlhkosti
static const int16_t  RH_HISTORY_MAX_X10                = 800;                        // [0.1 %RH] horni rozsah grafu vlhkosti
static const int16_t  CO2_HISTORY_MIN_PPM               = 400;                        // [ppm] dolni rozsah grafu CO2
static const int16_t  CO2_HISTORY_MAX_PPM               = 4000;                       // [ppm] horni rozsah grafu CO2
static const int16_t  HISTORY_CURSOR_RIGHT_PAD_PX       = 10;                         // [px] odsazeni kurzoru od praveho okraje grafu

static const lv_coord_t CONFIG_CAROUSEL_ITEM_W_PX       = 64;                         // [px] zakladni sirka ikony v karuselu
static const lv_coord_t CONFIG_CAROUSEL_COLUMN_PAD_PX   = 16;                         // [px] mezera mezi ikonami v karuselu
static const uint16_t CONFIG_CAROUSEL_ACTIVE_ZOOM       = 256;                        // [%] LVGL zoom 256 == 100 %
static const uint16_t CONFIG_CAROUSEL_INACTIVE_ZOOM     = 192;                        // [%] 75 % velikost neaktivni ikony
static const lv_opa_t CONFIG_CAROUSEL_INACTIVE_OPA      = LV_OPA_60;                  // [-] ztmaveni neaktivni ikony
static const uint32_t WEATHER_MQTT_MAX_AGE_MS           = 15UL * 60UL * 1000UL;       // [ms] maximalni stari pocasi z MQTT
static const uint32_t WEATHER_DEMO_STEP_MS              = 2000UL;                     // [ms] perioda kroku demo pocasi
 // kroky jasu displeje
static const uint8_t DISPLAY_BRIGHTNESS_LEVEL_TO_PERCENT[] = {  9U, 13U, 16U, 20U, 31U, 43U, 54U, 66U, 77U, 89U, 100U };

#define HISTORY_POINTS                          470U
#define HISTORY_WINDOW_SEC                      (24UL * 60UL * 60UL)
#define HISTORY_SAMPLE_SEC                      ((HISTORY_WINDOW_SEC + HISTORY_POINTS - 1UL) / HISTORY_POINTS)
#define HISTORY_SAMPLE_MS                       (HISTORY_SAMPLE_SEC * 1000UL)
#define HISTORY_CACHE_GROW_SAMPLES              1024U
#define HISTORY_CACHE_MAX_DAYS                  90U
#define HISTORY_CACHE_MAX_SAMPLES               (HISTORY_CACHE_MAX_DAYS * HISTORY_POINTS)
#define HISTORY_CSV_PATH                        "/sdcard/sensors.csv"
#define HISTORY_LOAD_WAIT_MS                    10000UL
#define HISTORY_LOAD_POLL_MS                    200UL
#define HISTORY_LOAD_TASK_STACK_BYTES           4096U
#define HISTORY_LOAD_TASK_STACK_WORDS           ((HISTORY_LOAD_TASK_STACK_BYTES + sizeof(StackType_t) - 1U) / sizeof(StackType_t))
#define DISPLAY_BG_SD_DIR                       "/sdcard/img"
#define DISPLAY_BG_LVGL_DIR                     "S:/img"
#define DISPLAY_BG_DEFAULT_FILE                 "pic.jpg"
#define DISPLAY_BG_DEFAULT_OPACITY                 100U
#define DISPLAY_BG_DEFAULT_START_DELAY_MS            0UL
#define DISPLAY_BG_DEFAULT_FADE_MS                2000UL   // nabeh pozadni pic.jpg na poyadni Mian tabu
#define DISPLAY_BG_DEFAULT_FADE_STEP_MS            100UL
#define DISPLAY_BG_LOAD_STACK_WORDS                8192U

enum {
    DISP_RETURN_REASON_NONE             = 0,
    DISP_RETURN_REASON_OPEN_GRAPHS      = 1,
    DISP_RETURN_REASON_OPEN_SYSTEM      = 2,
    DISP_RETURN_REASON_OPEN_CONFIG      = 3,
    DISP_RETURN_REASON_OPEN_LOG         = 4,
    DISP_RETURN_REASON_OPEN_AUX_IO      = 5,
    DISP_RETURN_REASON_EXPLICIT_HOME    = 6,
    DISP_RETURN_REASON_AUTO_PAGE        = 7,
    DISP_RETURN_REASON_AUTO_TAB         = 8,
    DISP_RETURN_REASON_BOTTOM_SWIPE     = 9,
};
// arc pro set temp
#define THERMO_ARC_BG_COLOR                     0x4f5660
#define THERMO_ARC_BG_OPA                             70
#define THERMO_ARC_MAIN_COLOR                   0x4f5660   // 0xb8c1cc
#define THERMO_ARC_MAIN_OPA                            0

typedef struct {
    time_t ts;
    int16_t temp_x10;
    int16_t rh_x10;
    uint16_t co2_ppm;
} AppDisplayHistorySample;

static bool s_led1_state;
static bool s_brightness_runtime_ready;
static lv_obj_t *s_main_tabview;
static lv_obj_t *s_main_tab_btns;
static bool s_main_panel_mode;
static bool s_tabview_page_visible;
static bool s_main_tab_swipe_locked;
static bool s_main_tab_content_scrollable_saved;
static bool s_tab_bar_visible = true;
static bool s_tab_bar_show_request;
static bool s_tab_bar_tracking;
static int16_t s_tab_bar_pull_start_y;
static uint32_t s_tab_bar_last_activity_ms;
static uint32_t s_tabview_open_guard_until_ms;
static bool s_main_edge_menu_tracking;
static int16_t s_main_edge_menu_start_x;
static int16_t s_main_edge_menu_start_y;
static int16_t s_main_edge_menu_x = MAIN_EDGE_MENU_HIDDEN_X;
static int16_t s_main_edge_menu_target_x = MAIN_EDGE_MENU_HIDDEN_X;
static uint32_t s_main_edge_menu_hide_after_ms;
static bool s_main_left_edge_menu_tracking;
static int16_t s_main_left_edge_menu_start_x;
static int16_t s_main_left_edge_menu_start_y;
static int16_t s_main_left_edge_menu_x = MAIN_LEFT_EDGE_MENU_HIDDEN_X;
static int16_t s_main_left_edge_menu_target_x = MAIN_LEFT_EDGE_MENU_HIDDEN_X;
static uint32_t s_main_left_edge_menu_hide_after_ms;
static bool s_main_light_top_menu_tracking;
static int16_t s_main_light_top_menu_start_x;
static int16_t s_main_light_top_menu_start_y;
static int16_t s_main_light_top_menu_y = MAIN_LIGHT_TOP_MENU_HIDDEN_Y;
static int16_t s_main_light_top_menu_target_y = MAIN_LIGHT_TOP_MENU_HIDDEN_Y;
static uint32_t s_main_light_top_menu_hide_after_ms;
static bool s_main_aux_panels_dimmed;
static bool s_main_aux_panels_wake_subdued;
static bool s_main_aux_wake_touch_pending;
static uint32_t s_touch_activity_guard_until_ms;
static bool s_touch_pressed_prev;
static portMUX_TYPE s_touch_recovery_lock = portMUX_INITIALIZER_UNLOCKED;
static uint32_t s_touch_read_error_count;
static bool s_touch_reset_requested;
static uint32_t s_touch_last_reset_attempt_ms;
static uint32_t s_mem_info_last_update_ms;
static uint32_t s_log_viewer_last_update_ms;
static int32_t s_ui_theme_last = -1;
static char *s_log_viewer_text;
static size_t s_log_viewer_text_capacity;
static lv_obj_t *s_fw_update_progress_bar;
static lv_obj_t *s_fw_update_progress_label;
static bool s_page_home_swipe_tracking;
static int16_t s_page_home_swipe_start_x;
static int16_t s_page_home_swipe_start_y;
static uint32_t s_page_home_swipe_start_ms;
static bool s_thermo_edit_swipe_tracking;
static int16_t s_thermo_edit_swipe_start_x;
static int16_t s_thermo_edit_swipe_start_y;
static uint32_t s_thermo_edit_swipe_start_ms;
static bool s_history_cursor_tracking;
static bool s_history_cursor_active;
static bool s_history_cursor_swipe_done;
static lv_point_t s_history_cursor_press_point;
static uint32_t s_history_cursor_press_ms;
static lv_chart_series_t *s_temp24_series;
static lv_chart_series_t *s_rh24_series;
static lv_chart_series_t *s_co224_series;
static uint32_t s_history_last_sample_ms;
static time_t s_history_last_sample_ts;
static AppDisplayHistorySample s_history_samples[HISTORY_POINTS];
static AppDisplayHistorySample s_history_load_samples[HISTORY_POINTS];
static lv_point_t s_history_noon_top_points[2];
static lv_point_t s_history_noon_mid_points[2];
static lv_point_t s_history_noon_bot_points[2];
static uint16_t s_history_sample_count;
static uint16_t s_history_sample_wr;
static portMUX_TYPE s_history_load_lock = portMUX_INITIALIZER_UNLOCKED;
static bool s_history_load_started;
static bool s_history_reload_pending;
static TaskHandle_t s_history_load_task;
static StaticTask_t s_history_load_tcb;
static StackType_t *s_history_load_stack;
static bool s_history_loaded_from_sd;
static time_t s_history_window_end_ts;
static AppDisplayHistorySample *s_history_cache_samples;
static uint32_t s_history_cache_count;
static uint32_t s_history_cache_capacity;
static bool s_history_cache_loaded;
static lv_point_t s_history_cursor_temp_points[2];
static lv_point_t s_history_cursor_rh_points[2];
static lv_point_t s_history_cursor_co2_points[2];
static char s_weather_location_text[96];
static bool s_weather_widget_enabled;
static bool s_weather_demo_active;
static uint8_t s_weather_demo_idx;
static uint32_t s_weather_demo_last_ms;
static bool s_alarm_clock_checkbox_cb_added;
static lv_obj_t *s_background_img;
static char s_background_img_src[96];
static lv_img_dsc_t s_background_img_dsc;
static uint8_t *s_background_img_pixels;
#if APP_ENABLE_FLASH_BACKGROUND
static bool s_background_default_load_started;
#endif
static bool s_config_carousel_initialized;
static int32_t s_config_carousel_index;
static char s_main_light_thermostat_name[APP_CONFIG_DEVICE_NAME_LEN] = APP_CONFIG_DEVICE_NAME_DEFAULT;
static bool s_main_light_actual_temp_valid;
static int16_t s_main_light_actual_temp_x10;

static const lv_img_dsc_t *const s_weather_demo_icons[] = {
    &img_img_weat_shower,
    &img_clear_day,
    &img_clear_night,
    &img_cloudy,
    &img_fog,
    &img_hail,
    &img_partly_cloudy_day,
    &img_partly_cloudy_night,
    &img_rain,
    &img_rain_snow,
    &img_rain_snow_showers_day,
    &img_rain_snow_showers_night,
    &img_showers_day,
    &img_showers_night,
    &img_sleet,
    &img_snow,
    &img_snow_showers_day,
    &img_snow_showers_night,
    &img_thunder,
    &img_thunder_rain,
    &img_thunder_showers_day,
    &img_thunder_showers_night,
    &img_wind,
};

static void AppDisplayShowObj(lv_obj_t *obj, bool show);
static uint32_t AppDisplayNowMs(void);
static void AppDisplayArmTabReturnGuard(uint32_t guard_ms);
static void AppDisplayBrightnessStartFade(uint8_t target, uint32_t now_ms, uint32_t duration_ms);
static void AppDisplayBrightnessSetHw(uint8_t brightness);
static void AppDisplayShowHistoryCursorLabels(bool show);
static void AppDisplayUpdateHistoryStatsLabelsLocked(void);
static void AppDisplayUpdateHistoryWindowLabelLocked(void);
static void AppDisplayHistoryCacheUpsertLatest(const AppDisplayHistorySample *sample);
static const char *AppDisplayHistoryCsvPath(void);
static void AppDisplayLogHeapBrief(const char *phase);
static void AppDisplayUpdateAuxOutLocked(void);
static void AppDisplayRefreshLogViewerLocked(bool scroll_to_bottom);
static time_t AppDisplayHistoryLatestWindowEnd(void);
static bool AppDisplayHistoryLoadWindowEnding(AppDisplayHistorySample *samples, uint16_t *count, uint16_t *wr, time_t window_end_ts);
static void AppDisplayHistoryApplyLoadedLocked(const AppDisplayHistorySample *samples, uint16_t count, uint16_t wr);
static void AppDisplayHistoryReloadCurrentWindowLocked(void);
static void AppDisplayUpdateHistoryNoonLinesLocked(void);
static void AppDisplayUpdateHistoryNavButtonsLocked(void);
static void AppDisplayClearHistoryChartValuesLocked(void);
static void AppDisplayRefreshHistoryChartsLocked(void);
static void AppDisplayRedrawHistoryChartsLocked(void);
static void AppDisplayInitFwUpdateProgressLocked(void);
static void AppDisplayUpdateReturnDebugState(uint32_t now_ms);
static void AppDisplayMainAuxPanelsSetDimLocked(bool dimmed);
static void AppDisplayMainAuxPanelsUpdateDimState(void);
static void AppDisplayMainAuxPanelsSetWakeSubduedLocked(bool subdued);
static void AppDisplayUpdateMainLightDateLocked(void);
static void AppDisplayUpdateMainLightThermoLocked(void);
static void AppDisplayMainLightTopMenuHideNowLocked(void);

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayImageNameIsSafe(const char *name)
{
    if (name == NULL || name[0] == '\0') {
        return false;
    }

    if (strstr(name, "..") != NULL) {
        return false;
    }

    for (const char *p = name; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\' || *p == ':' || (unsigned char)*p < 32U) {
            return false;
        }
    }

    return true;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static lv_obj_t *AppDisplayGetMainTabPage(void)
{
    lv_obj_t *content;

    if (objects.main_panel != NULL) {
        return objects.main_panel;
    }

    if (s_main_tabview == NULL) {
        return NULL;
    }

    content = lv_tabview_get_content(s_main_tabview);
    if (content == NULL || lv_obj_get_child_cnt(content) == 0U) {
        return NULL;
    }

    return lv_obj_get_child(content, 0);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayFreeBackgroundImageLocked(void)
{
    if (s_background_img_pixels != NULL) {
        heap_caps_free(s_background_img_pixels);
        s_background_img_pixels = NULL;
    }

    memset(&s_background_img_dsc, 0, sizeof(s_background_img_dsc));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayDeleteBackgroundImageLocked(void)
{
    if (s_background_img != NULL) {
        lv_obj_del(s_background_img);
        s_background_img = NULL;
    }

    AppDisplayFreeBackgroundImageLocked();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static esp_err_t AppDisplayDecodeBackgroundImageLocked(const char *lvgl_src)
{
    lv_img_header_t img_header;
    lv_img_decoder_dsc_t dec_dsc;
    uint32_t line_bytes;
    size_t data_size;
    uint8_t *pixels;

    if (lv_img_decoder_get_info(lvgl_src, &img_header) != LV_RES_OK) {
        ESP_LOGW(TAG, "Background image decoder failed: %s", lvgl_src);
        return ESP_ERR_INVALID_ARG;
    }

    if (img_header.w == 0U || img_header.h == 0U) {
        ESP_LOGW(TAG, "Background image has invalid size: %s %ux%u",
                 lvgl_src,
                 (unsigned)img_header.w,
                 (unsigned)img_header.h);
        return ESP_ERR_INVALID_SIZE;
    }

    line_bytes = (uint32_t)img_header.w * sizeof(lv_color_t);
    data_size = (size_t)line_bytes * img_header.h;

    pixels = heap_caps_malloc(data_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (pixels == NULL) {
        pixels = heap_caps_malloc(data_size, MALLOC_CAP_8BIT);
    }
    if (pixels == NULL) {
        ESP_LOGW(TAG, "Background image pixel buffer alloc failed: %u bytes", (unsigned)data_size);
        return ESP_ERR_NO_MEM;
    }

    memset(&dec_dsc, 0, sizeof(dec_dsc));
    if (lv_img_decoder_open(&dec_dsc, lvgl_src, lv_color_black(), 0) != LV_RES_OK) {
        heap_caps_free(pixels);
        ESP_LOGW(TAG, "Background image open failed: %s", lvgl_src);
        return ESP_FAIL;
    }

    for (lv_coord_t y = 0; y < (lv_coord_t)img_header.h; y++) {
        if (lv_img_decoder_read_line(&dec_dsc,
                                     0,
                                     y,
                                     (lv_coord_t)img_header.w,
                                     pixels + ((size_t)y * line_bytes)) != LV_RES_OK) {
            lv_img_decoder_close(&dec_dsc);
            heap_caps_free(pixels);
            ESP_LOGW(TAG, "Background image line decode failed: %s y=%d", lvgl_src, (int)y);
            return ESP_FAIL;
        }
    }

    lv_img_decoder_close(&dec_dsc);

    AppDisplayFreeBackgroundImageLocked();

    s_background_img_pixels = pixels;
    s_background_img_dsc.header.always_zero = 0;
    s_background_img_dsc.header.w = img_header.w;
    s_background_img_dsc.header.h = img_header.h;
    s_background_img_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    s_background_img_dsc.data_size = (uint32_t)data_size;
    s_background_img_dsc.data = s_background_img_pixels;

    ESP_LOGI(TAG, "Background image decoded to RAM: %s %ux%u %u B",
             lvgl_src,
             (unsigned)img_header.w,
             (unsigned)img_header.h,
             (unsigned)data_size);

    return ESP_OK;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayApplyBackgroundImageLocked(const void *src, uint8_t opacity)
{
    lv_obj_t *parent = AppDisplayGetMainTabPage();
    lv_coord_t pad_left;
    lv_coord_t pad_top;

    if (parent == NULL) {
        parent = objects.main;
    }

    if (parent == NULL) {
        return;
    }

    if (s_background_img == NULL) {
        s_background_img = lv_img_create(parent);
        lv_obj_clear_flag(s_background_img,
                          LV_OBJ_FLAG_CLICKABLE |
                          LV_OBJ_FLAG_SCROLLABLE |
                          LV_OBJ_FLAG_SCROLL_CHAIN_HOR |
                          LV_OBJ_FLAG_SCROLL_CHAIN_VER |
                          LV_OBJ_FLAG_SCROLL_ELASTIC |
                          LV_OBJ_FLAG_SCROLL_MOMENTUM);
    }

    lv_img_set_src(s_background_img, src);
    pad_left = lv_obj_get_style_pad_left(parent, LV_PART_MAIN);
    pad_top = lv_obj_get_style_pad_top(parent, LV_PART_MAIN);
    lv_obj_set_pos(s_background_img, -pad_left, -pad_top);
    lv_obj_set_style_img_opa(s_background_img, opacity, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(s_background_img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_background(s_background_img);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
#if APP_ENABLE_FLASH_BACKGROUND
static void AppDisplaySetBackgroundOpacityLocked(uint8_t opacity)
{
    if (s_background_img == NULL) {
        return;
    }

    lv_obj_set_style_img_opa(s_background_img, opacity, LV_PART_MAIN | LV_STATE_DEFAULT);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayFadeBackgroundOpacity(uint8_t target_opacity)
{
    uint32_t elapsed_ms = 0U;

    while (elapsed_ms < DISPLAY_BG_DEFAULT_FADE_MS) {
        uint8_t opacity = (uint8_t)(((uint32_t)target_opacity * elapsed_ms) / DISPLAY_BG_DEFAULT_FADE_MS);

        if (lvgl_port_lock(100)) {
            AppDisplaySetBackgroundOpacityLocked(opacity);
            lvgl_port_unlock();
        }

        vTaskDelay(pdMS_TO_TICKS(DISPLAY_BG_DEFAULT_FADE_STEP_MS));
        elapsed_ms += DISPLAY_BG_DEFAULT_FADE_STEP_MS;
    }

    if (lvgl_port_lock(100)) {
        AppDisplaySetBackgroundOpacityLocked(target_opacity);
        lvgl_port_unlock();
    }
}
#endif

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayAlarmClockCheckboxCb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED || objects.alarm_clock_checkbox_on == NULL) {
        return;
    }

    AppAlarmClockSetEnabled(lv_obj_has_state(objects.alarm_clock_checkbox_on, LV_STATE_CHECKED));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayAttachAlarmClockCheckboxCb(void)
{
    if (s_alarm_clock_checkbox_cb_added || objects.alarm_clock_checkbox_on == NULL) {
        return;
    }

    lv_obj_add_event_cb(objects.alarm_clock_checkbox_on, AppDisplayAlarmClockCheckboxCb, LV_EVENT_VALUE_CHANGED, NULL);
    s_alarm_clock_checkbox_cb_added = true;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayFormatAlarmClockTime(char *buf, size_t size, uint16_t minute_of_day)
{
    if (buf == NULL || size == 0U) {
        return;
    }

    minute_of_day %= APP_ALARM_CLOCK_MINUTES_PER_DAY;
    snprintf(buf, size, "%u:%02u",
             (unsigned)(minute_of_day / 60U),
             (unsigned)(minute_of_day % 60U));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayApplyAlarmClockPanel(bool show)
{
    AppAlarmClockState state = AppAlarmClockGetState();
    char text[16];

    AppDisplayAttachAlarmClockCheckboxCb();
    AppDisplayFormatAlarmClockTime(text, sizeof(text), state.minute_of_day);

    if (objects.alarm_clock_set_label != NULL) {
        lv_label_set_text(objects.alarm_clock_set_label, text);
    }

    if (objects.alarm_clock_checkbox_on != NULL) {
        if (state.enabled) {
            lv_obj_add_state(objects.alarm_clock_checkbox_on, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(objects.alarm_clock_checkbox_on, LV_STATE_CHECKED);
        }
    }

    if (objects.alarm_clock_panel != NULL) {
        AppDisplayShowObj(objects.alarm_clock_panel, show);
        if (show) {
            lv_obj_move_foreground(objects.alarm_clock_panel);
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayAlarmClockPanelIsVisibleLocked(void)
{
    return objects.alarm_clock_panel != NULL &&
           !lv_obj_has_flag(objects.alarm_clock_panel, LV_OBJ_FLAG_HIDDEN);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayCloseAlarmClockPanelOnIdle(void)
{
    AppAlarmClockState state = AppAlarmClockGetState();
    bool visible = false;

    if (state.ringing) {
        return;
    }

    if (lvgl_port_lock(0)) {
        visible = AppDisplayAlarmClockPanelIsVisibleLocked();
        lvgl_port_unlock();
    }

    if (!visible) {
        return;
    }

    AppAlarmClockStopRinging();
    (void)AppAlarmClockSave();

    if (lvgl_port_lock(100)) {
        AppDisplayApplyAlarmClockPanel(false);
        lvgl_port_unlock();
    }

    ESP_LOGI(TAG, "Alarm clock panel closed on display idle dim");
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static lv_obj_t *AppDisplayGetWeatherIconObj(void)
{
    uint32_t child_cnt;

    if (objects.cont_weather == NULL) {
        return NULL;
    }

    child_cnt = lv_obj_get_child_cnt(objects.cont_weather);
    for (uint32_t i = 0U; i < child_cnt; i++) {
        lv_obj_t *child = lv_obj_get_child(objects.cont_weather, i);

        if (child != NULL && lv_obj_check_type(child, &lv_img_class)) {
            return child;
        }
    }

    return NULL;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static const lv_img_dsc_t *AppDisplayGetWeatherIcon(MqttWeatherCond cond)
{
    switch (cond) {
    case MQTT_WCOND_CLEAR_NIGHT:
        return &img_clear_night;

    case MQTT_WCOND_CLOUDY:
        return &img_cloudy;

    case MQTT_WCOND_FOG:
        return &img_fog;

    case MQTT_WCOND_HAIL:
        return &img_hail;

    case MQTT_WCOND_LIGHTNING:
        return &img_thunder;

    case MQTT_WCOND_LIGHTNING_RAINY:
        return &img_thunder_rain;

    case MQTT_WCOND_PARTLYCLOUDY:
        return &img_partly_cloudy_day;

    case MQTT_WCOND_POURING:
        return &img_showers_day;

    case MQTT_WCOND_RAINY:
        return &img_rain;

    case MQTT_WCOND_SNOWY:
        return &img_snow;

    case MQTT_WCOND_SNOWY_RAINY:
        return &img_rain_snow;

    case MQTT_WCOND_SUNNY:
        return &img_clear_day;

    case MQTT_WCOND_WINDY:
    case MQTT_WCOND_WINDY_VARIANT:
        return &img_wind;

    case MQTT_WCOND_EXCEPTIONAL:
        return &img_thunder_showers_day;

    case MQTT_WCOND_UNKNOWN:
    default:
        return &img_img_weat_shower;
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayFormatX10(char *buf, size_t size, int32_t value_x10, const char *unit)
{
    int32_t value_abs;

    if (buf == NULL || size == 0U) {
        return;
    }

    value_abs = value_x10 < 0 ? -value_x10 : value_x10;
    snprintf(buf, size, "%s%ld.%ld %s",
             value_x10 < 0 ? "-" : "",
             (long)(value_abs / 10),
             (long)(value_abs % 10),
             unit);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetWeatherPressureTrendIcon(bool valid, MqttPressureTrend trend)
{
    lv_obj_t *active = NULL;

    if (valid) {
        switch (trend) {
        case MQTT_PRESS_TREND_DOWN:
            active = objects.weat_p_trend_down;
            break;
        case MQTT_PRESS_TREND_UP:
            active = objects.weat_p_trend_up;
            break;
        case MQTT_PRESS_TREND_FLAT:
        default:
            active = objects.weat_p_trend_flat;
            break;
        }
    }

    AppDisplayShowObj(objects.weat_p_trend_down, objects.weat_p_trend_down == active);
    AppDisplayShowObj(objects.weat_p_trend_flat, objects.weat_p_trend_flat == active);
    AppDisplayShowObj(objects.weat_p_trend_up, objects.weat_p_trend_up == active);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateWeatherPanelLocked(void)
{
    if (!s_weather_widget_enabled) {
        AppDisplayShowObj(objects.cont_weather, false);
        AppDisplaySetWeatherPressureTrendIcon(false, MQTT_PRESS_TREND_FLAT);
        return;
    }

    bool temp_valid = VsVarIsValid(VAR_MQTT_RX + MQTT_RX_TEMPOUT, WEATHER_MQTT_MAX_AGE_MS);
    bool press_valid = VsVarIsValid(VAR_MQTT_RX + MQTT_RX_POUT, WEATHER_MQTT_MAX_AGE_MS);
    bool show = !AppUiThermoIsEditing() && ((temp_valid && press_valid) || s_weather_demo_active);
    bool cond_valid = VsVarIsValid(VAR_MQTT_RX + MQTT_RX_WCOND, WEATHER_MQTT_MAX_AGE_MS);
    bool wind_valid = VsVarIsValid(VAR_MQTT_RX + MQTT_RX_WIND_SPEED, WEATHER_MQTT_MAX_AGE_MS);
    bool precip_valid = VsVarIsValid(VAR_MQTT_RX + MQTT_RX_PRECIP, WEATHER_MQTT_MAX_AGE_MS);
    bool press_trend_valid = VsVarIsValid(VAR_MQTT_RX + MQTT_RX_PRESS_TREND, WEATHER_MQTT_MAX_AGE_MS);
    char text[32];
    lv_obj_t *weather_icon;
    MqttWeatherCond cond = MQTT_WCOND_UNKNOWN;
    uint32_t now_ms;

    AppDisplayShowObj(objects.cont_weather, show);
    if (!show) {
        AppDisplaySetWeatherPressureTrendIcon(false, MQTT_PRESS_TREND_FLAT);
        return;
    }
    if (objects.weather_location != NULL && s_weather_location_text[0] != '\0') {
        lv_label_set_text(objects.weather_location, s_weather_location_text);
    }

    if (s_weather_demo_active) {
        AppDisplaySetWeatherPressureTrendIcon(false, MQTT_PRESS_TREND_FLAT);
        now_ms = AppDisplayNowMs();
        if ((uint32_t)(now_ms - s_weather_demo_last_ms) >= WEATHER_DEMO_STEP_MS) {
            s_weather_demo_last_ms = now_ms;
            s_weather_demo_idx++;
            if (s_weather_demo_idx >= (sizeof(s_weather_demo_icons) / sizeof(s_weather_demo_icons[0]))) {
                s_weather_demo_idx = 0U;
            }
        }

        if (objects.weather_temp != NULL) {
            snprintf(text, sizeof(text), "icon %u/%u",
                     (unsigned)(s_weather_demo_idx + 1U),
                     (unsigned)(sizeof(s_weather_demo_icons) / sizeof(s_weather_demo_icons[0])));
            lv_label_set_text(objects.weather_temp, text);
        }

        if (objects.weather_press != NULL) {
            lv_label_set_text(objects.weather_press, "demo");
        }
        if (objects.weather_wind != NULL) {
            lv_label_set_text(objects.weather_wind, "wind");
        }
        if (objects.weather_precip != NULL) {
            lv_label_set_text(objects.weather_precip, "rain");
        }

        weather_icon = AppDisplayGetWeatherIconObj();
        if (weather_icon != NULL) {
            lv_img_set_src(weather_icon, s_weather_demo_icons[s_weather_demo_idx]);
        }

        return;
    }

    if (objects.weather_temp != NULL) {
        AppDisplayFormatX10(text, sizeof(text),
                            VsVarGet(VAR_MQTT_RX + MQTT_RX_TEMPOUT),
                            "\xC2\xB0""C");
        lv_label_set_text(objects.weather_temp, text);
    }

    if (objects.weather_press != NULL) {
        AppDisplayFormatX10(text, sizeof(text),
                            VsVarGet(VAR_MQTT_RX + MQTT_RX_POUT),
                            "hPa");
        lv_label_set_text(objects.weather_press, text);
    }

    AppDisplaySetWeatherPressureTrendIcon(press_trend_valid,
                                          (MqttPressureTrend)VsVarGet(VAR_MQTT_RX + MQTT_RX_PRESS_TREND));

    if (objects.weather_wind != NULL) {
        if (wind_valid) {
            AppDisplayFormatX10(text, sizeof(text),
                                VsVarGet(VAR_MQTT_RX + MQTT_RX_WIND_SPEED),
                                "km/h");
            lv_label_set_text(objects.weather_wind, text);
        } else {
            lv_label_set_text(objects.weather_wind, "-");
        }
    }

    if (objects.weather_precip != NULL) {
        if (precip_valid) {
            AppDisplayFormatX10(text, sizeof(text),
                                VsVarGet(VAR_MQTT_RX + MQTT_RX_PRECIP),
                                "mm");
            lv_label_set_text(objects.weather_precip, text);
        } else {
            lv_label_set_text(objects.weather_precip, "-");
        }
    }

    if (cond_valid) {
        cond = (MqttWeatherCond)VsVarGet(VAR_MQTT_RX + MQTT_RX_WCOND);
    }

    weather_icon = AppDisplayGetWeatherIconObj();
    if (weather_icon != NULL) {
        lv_img_set_src(weather_icon, AppDisplayGetWeatherIcon(cond));
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateFwProgressLocked(void)
{
    AppOtaProgress progress = {0};
    char text[48];
    uint32_t percent = 0U;
    uint32_t written_kb;
    uint32_t total_kb;

    if (s_fw_update_progress_bar == NULL || s_fw_update_progress_label == NULL) {
        return;
    }

    AppOtaGetProgress(&progress);
    if (progress.total > 0U) {
        percent = (uint32_t)(((uint64_t)progress.written * 100ULL) / (uint64_t)progress.total);
        if (percent > 100U) {
            percent = 100U;
        }
    }

    lv_bar_set_value(s_fw_update_progress_bar, (int32_t)percent, LV_ANIM_OFF);

    if (!AppOtaIsUpdateInProgress()) {
        lv_label_set_text_static(s_fw_update_progress_label, "Starting...");
        return;
    }

    if (!progress.active || progress.total == 0U) {
        lv_label_set_text_static(s_fw_update_progress_label, "Preparing update...");
        return;
    }

    written_kb = (progress.written + 1023U) / 1024U;
    total_kb = (progress.total + 1023U) / 1024U;
    snprintf(text, sizeof(text), "%lu %%  %lu/%lu kB",
             (unsigned long)percent,
             (unsigned long)written_kb,
             (unsigned long)total_kb);
    lv_label_set_text(s_fw_update_progress_label, text);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateFwInfoLocked(void)
{
    static char s_last_text[160];
    static bool s_last_available;
    static bool s_last_in_progress;
    char text[160];
    bool available = AppOtaIsUpdateAvailable();
    bool in_progress = AppOtaIsUpdateInProgress();

    AppOtaFormatUiInfo(text, sizeof(text));

    if (objects.label_new_fw_info != NULL && strcmp(text, s_last_text) != 0) {
        lv_label_set_text(objects.label_new_fw_info, text);
        snprintf(s_last_text, sizeof(s_last_text), "%s", text);
    }

    if (available != s_last_available || in_progress != s_last_in_progress) {
        AppDisplayShowObj(objects.led_new_fw, available);
        AppDisplayShowObj(objects.but_start_fw_update, available || in_progress);
        if (available && objects.but_start_fw_update != NULL) {
            lv_obj_move_foreground(objects.but_start_fw_update);
        }
        AppDisplayShowObj(objects.fw_update_running_modal, in_progress);
        if (in_progress && objects.fw_update_running_modal != NULL) {
            lv_obj_move_foreground(objects.fw_update_running_modal);
        }
        s_last_available = available;
        s_last_in_progress = in_progress;
    }

    AppDisplayUpdateFwProgressLocked();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetWifiIconObj(lv_obj_t *active)
{
    AppDisplayShowObj(objects.wifi_rssi_img_full, objects.wifi_rssi_img_full == active);
    AppDisplayShowObj(objects.wifi_rssi_img_2bar, objects.wifi_rssi_img_2bar == active);
    AppDisplayShowObj(objects.wifi_rssi_img_1bar, objects.wifi_rssi_img_1bar == active);
    AppDisplayShowObj(objects.wifi_rssi_img_off, objects.wifi_rssi_img_off == active);
    AppDisplayShowObj(objects.wifi_rssi_img_question, objects.wifi_rssi_img_question == active);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetWifiRssiIcon(int8_t rssi)
{
    lv_obj_t *active = objects.wifi_rssi_img_off;

    if (rssi > WIFI_RSSI_OFF) {
        if (rssi >= WIFI_RSSI_FULL_DBM) {
            active = objects.wifi_rssi_img_full;
        } else if (rssi >= WIFI_RSSI_2BAR_DBM) {
            active = objects.wifi_rssi_img_2bar;
        } else if (rssi >= WIFI_RSSI_1BAR_DBM) {
            active = objects.wifi_rssi_img_1bar;
        } else {
            active = objects.wifi_rssi_img_off;
        }
    }

    AppDisplaySetWifiIconObj(active);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static uint32_t AppDisplayNowMs(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000ULL);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static uint8_t AppDisplayClampBrightness(int brightness)
{
    if (brightness < 0) {
        return 0;
    }

    if (brightness > 100) {
        return 100;
    }

    return (uint8_t)brightness;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static uint32_t AppDisplayClampIdleTimeoutMs(uint32_t idle_timeout_ms)
{
    if (idle_timeout_ms < 5000UL) {
        return 5000UL;
    }

    if (idle_timeout_ms > 60000UL) {
        return 60000UL;
    }

    return idle_timeout_ms;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayArmTabReturnGuard(uint32_t guard_ms)
{
    uint32_t now_ms = AppDisplayNowMs();

    if (guard_ms == 0U) {
        guard_ms = TAB_RETURN_OPEN_GUARD_MS;
    }

    s_tabview_open_guard_until_ms = now_ms + guard_ms;
    g_app.display.tab_last_activity_ms = now_ms;
    g_app.display.tab_return_left_ms = g_app.display.tab_return_timeout_ms;
    g_app.display.tab_guard_left_ms = guard_ms;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static uint32_t AppDisplayMsLeft(uint32_t now_ms, uint32_t target_ms)
{
    if ((int32_t)(target_ms - now_ms) <= 0) {
        return 0U;
    }

    return target_ms - now_ms;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateReturnDebugState(uint32_t now_ms)
{
    uint32_t elapsed_ms = 0U;
    uint32_t left_ms = 0U;
    bool return_active = false;
    int32_t screen_id = eez_flow_get_current_screen();
    bool main_light_screen = screen_id == SCREEN_ID_MAIN_LIGHT;
    bool legacy_main_screen = screen_id == SCREEN_ID_MAIN;

    g_app.display.screen_id = screen_id;
    g_app.display.page_visible = (!main_light_screen && !legacy_main_screen) ||
                                 (legacy_main_screen && s_main_panel_mode && s_tabview_page_visible);
    g_app.display.tab_guard_left_ms = AppDisplayMsLeft(now_ms, s_tabview_open_guard_until_ms);

    if (g_app.display.tab_return_timeout_ms > 0U) {
        if (!main_light_screen && !legacy_main_screen) {
            return_active = true;
        } else if (legacy_main_screen && s_main_panel_mode && s_tabview_page_visible) {
            return_active = true;
        } else if (legacy_main_screen && !s_main_panel_mode && s_main_tabview != NULL &&
                   lv_tabview_get_tab_act(s_main_tabview) != 0U) {
            return_active = true;
        }
    }

    if (return_active && g_app.display.tab_last_activity_ms != 0U) {
        elapsed_ms = now_ms - g_app.display.tab_last_activity_ms;
        left_ms = elapsed_ms >= g_app.display.tab_return_timeout_ms ?
                  0U : g_app.display.tab_return_timeout_ms - elapsed_ms;
    }

    g_app.display.tab_return_left_ms = left_ms;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainEdgeMenuSetTarget(bool visible, uint32_t now_ms)
{
    if (objects.main_r_menu_panel == NULL) {
        return;
    }

    if (visible) {
        g_app.display.last_touch_ms = now_ms;
        g_app.display.idle_ms = 0U;
        s_main_edge_menu_target_x = MAIN_EDGE_MENU_VISIBLE_X;
        s_main_edge_menu_hide_after_ms = now_ms + MAIN_EDGE_MENU_HOLD_MS;
    } else {
        s_main_edge_menu_target_x = MAIN_EDGE_MENU_HIDDEN_X;
        s_main_edge_menu_hide_after_ms = 0U;
    }
    AppDisplayMainAuxPanelsUpdateDimState();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainEdgeMenuHideNowLocked(void)
{
    if (objects.main_r_menu_panel == NULL) {
        return;
    }

    s_main_edge_menu_x = MAIN_EDGE_MENU_HIDDEN_X;
    s_main_edge_menu_target_x = MAIN_EDGE_MENU_HIDDEN_X;
    s_main_edge_menu_hide_after_ms = 0U;
    s_main_edge_menu_tracking = false;
    AppDisplayMainAuxPanelsUpdateDimState();
    lv_obj_set_x(objects.main_r_menu_panel, s_main_edge_menu_x);
    lv_obj_add_flag(objects.main_r_menu_panel, LV_OBJ_FLAG_HIDDEN);
    AppDisplayMainAuxPanelsSetDimLocked(s_main_aux_panels_dimmed);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayAuxOutSetOpacityLocked(lv_opa_t opa)
{
    if (objects.panel_aux_out != NULL) {
        lv_obj_set_style_opa(objects.panel_aux_out, opa, LV_PART_MAIN | LV_STATE_DEFAULT);
    }

    lv_obj_t *const switch_obj[] = {
        objects.aux_1_out_switch,
        objects.aux_2_out_switch,
        objects.aux_3_out_switch,
        objects.aux_4_out_switch,
    };

    for (size_t i = 0U; i < sizeof(switch_obj) / sizeof(switch_obj[0]); i++) {
        if (switch_obj[i] != NULL) {
            lv_obj_set_style_bg_img_opa(switch_obj[i], opa, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_img_opa(switch_obj[i], opa, LV_PART_MAIN | LV_STATE_CHECKED);
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayAuxOutRestoreOpacityLocked(void)
{
    AppDisplayAuxOutSetOpacityLocked(LV_OPA_COVER);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayTempAuxSetOpacityLocked(lv_opa_t left_opa, lv_opa_t right_opa)
{
    if (objects.temp_aux_l_container != NULL) {
        lv_obj_set_style_opa(objects.temp_aux_l_container, left_opa, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
    if (objects.temp_aux_r_container != NULL) {
        lv_obj_set_style_opa(objects.temp_aux_r_container, right_opa, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayTempAuxRestoreOpacityLocked(void)
{
    AppDisplayTempAuxSetOpacityLocked(LV_OPA_COVER, LV_OPA_COVER);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainAuxPanelsSetRestOpacityLocked(lv_opa_t opa)
{
    AppDisplayAuxOutSetOpacityLocked(opa);
    AppDisplayTempAuxSetOpacityLocked(opa, opa);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainAuxPanelsSetDimLocked(bool dimmed)
{
    if (dimmed) {
        AppDisplayMainAuxPanelsSetRestOpacityLocked(MAIN_SIDE_PANEL_DIM_OPA);
    } else if (s_main_aux_panels_wake_subdued) {
        AppDisplayMainAuxPanelsSetRestOpacityLocked(MAIN_AUX_WAKE_IDLE_OPA);
    } else {
        AppDisplayAuxOutRestoreOpacityLocked();
        AppDisplayTempAuxRestoreOpacityLocked();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainAuxPanelsUpdateDimState(void)
{
    s_main_aux_panels_dimmed =
        s_main_edge_menu_target_x == MAIN_EDGE_MENU_VISIBLE_X ||
        s_main_edge_menu_x != MAIN_EDGE_MENU_HIDDEN_X ||
        s_main_left_edge_menu_target_x == MAIN_LEFT_EDGE_MENU_VISIBLE_X ||
        s_main_left_edge_menu_x != MAIN_LEFT_EDGE_MENU_HIDDEN_X;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainAuxPanelsSetWakeSubduedLocked(bool subdued)
{
    if (s_main_aux_panels_wake_subdued == subdued) {
        return;
    }

    s_main_aux_panels_wake_subdued = subdued;
    AppDisplayMainAuxPanelsSetDimLocked(s_main_aux_panels_dimmed);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayPointInObjLocked(lv_obj_t *obj, uint16_t x, uint16_t y)
{
    lv_area_t area;

    if (obj == NULL || lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) {
        return false;
    }

    lv_obj_get_coords(obj, &area);
    return (int32_t)x >= area.x1 &&
           (int32_t)x <= area.x2 &&
           (int32_t)y >= area.y1 &&
           (int32_t)y <= area.y2;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayPointInMainAuxPanelsLocked(uint16_t x, uint16_t y)
{
    return AppDisplayPointInObjLocked(objects.panel_aux_out, x, y) ||
           AppDisplayPointInObjLocked(objects.temp_aux_l_container, x, y) ||
           AppDisplayPointInObjLocked(objects.temp_aux_r_container, x, y);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetAuxOutPanelVisible(bool visible)
{
    AppDisplayShowObj(objects.panel_aux_out, visible);
    AppDisplayShowObj(objects.temp_aux_l_container, visible);
    AppDisplayShowObj(objects.temp_aux_r_container, visible);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainLeftEdgeMenuSetTarget(bool visible, uint32_t now_ms)
{
    if (objects.main_l_menu_panel == NULL) {
        return;
    }

    if (visible) {
        g_app.display.last_touch_ms = now_ms;
        g_app.display.idle_ms = 0U;
        s_main_left_edge_menu_target_x = MAIN_LEFT_EDGE_MENU_VISIBLE_X;
        s_main_left_edge_menu_hide_after_ms = now_ms + MAIN_EDGE_MENU_HOLD_MS;
    } else {
        s_main_left_edge_menu_target_x = MAIN_LEFT_EDGE_MENU_HIDDEN_X;
        s_main_left_edge_menu_hide_after_ms = 0U;
    }
    AppDisplayMainAuxPanelsUpdateDimState();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainLeftEdgeMenuHideNowLocked(void)
{
    if (objects.main_l_menu_panel == NULL) {
        return;
    }

    s_main_left_edge_menu_x = MAIN_LEFT_EDGE_MENU_HIDDEN_X;
    s_main_left_edge_menu_target_x = MAIN_LEFT_EDGE_MENU_HIDDEN_X;
    s_main_left_edge_menu_hide_after_ms = 0U;
    s_main_left_edge_menu_tracking = false;
    AppDisplayMainAuxPanelsUpdateDimState();
    lv_obj_set_x(objects.main_l_menu_panel, s_main_left_edge_menu_x);
    lv_obj_add_flag(objects.main_l_menu_panel, LV_OBJ_FLAG_HIDDEN);
    AppDisplayMainAuxPanelsSetDimLocked(s_main_aux_panels_dimmed);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainEdgeMenusHideNowLocked(void)
{
    AppDisplayMainEdgeMenuHideNowLocked();
    AppDisplayMainLeftEdgeMenuHideNowLocked();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainLightTopMenuSetTarget(bool visible, uint32_t now_ms)
{
    if (objects.top_menu_panel == NULL) {
        return;
    }

    if (visible) {
        g_app.display.last_touch_ms = now_ms;
        g_app.display.idle_ms = 0U;
        s_main_light_top_menu_target_y = MAIN_LIGHT_TOP_MENU_VISIBLE_Y;
        s_main_light_top_menu_hide_after_ms = now_ms + MAIN_EDGE_MENU_HOLD_MS;
    } else {
        s_main_light_top_menu_target_y = MAIN_LIGHT_TOP_MENU_HIDDEN_Y;
        s_main_light_top_menu_hide_after_ms = 0U;
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainLightTopMenuHideNowLocked(void)
{
    if (objects.top_menu_panel == NULL) {
        return;
    }

    s_main_light_top_menu_y = MAIN_LIGHT_TOP_MENU_HIDDEN_Y;
    s_main_light_top_menu_target_y = MAIN_LIGHT_TOP_MENU_HIDDEN_Y;
    s_main_light_top_menu_hide_after_ms = 0U;
    s_main_light_top_menu_tracking = false;
    lv_obj_set_y(objects.top_menu_panel, s_main_light_top_menu_y);
    lv_obj_add_flag(objects.top_menu_panel, LV_OBJ_FLAG_HIDDEN);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainLightTopMenuInitLocked(void)
{
    AppDisplayMainLightTopMenuHideNowLocked();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainLightTopMenuOnTick(uint32_t now_ms)
{
    int16_t delta;

    if (objects.top_menu_panel == NULL) {
        return;
    }

    if (eez_flow_get_current_screen() != SCREEN_ID_MAIN_LIGHT) {
        return;
    }

    if (s_main_light_top_menu_hide_after_ms != 0U &&
        (int32_t)(now_ms - s_main_light_top_menu_hide_after_ms) >= 0) {
        AppDisplayMainLightTopMenuSetTarget(false, now_ms);
    }

    if (s_main_light_top_menu_y == s_main_light_top_menu_target_y) {
        return;
    }

    delta = s_main_light_top_menu_target_y - s_main_light_top_menu_y;
    if (delta > MAIN_EDGE_MENU_ANIM_STEP_PX) {
        delta = MAIN_EDGE_MENU_ANIM_STEP_PX;
    } else if (delta < -MAIN_EDGE_MENU_ANIM_STEP_PX) {
        delta = -MAIN_EDGE_MENU_ANIM_STEP_PX;
    }

    s_main_light_top_menu_y += delta;

    if (lvgl_port_lock(0)) {
        if (s_main_light_top_menu_target_y == MAIN_LIGHT_TOP_MENU_VISIBLE_Y) {
            lv_obj_clear_flag(objects.top_menu_panel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(objects.top_menu_panel);
        }
        lv_obj_set_y(objects.top_menu_panel, s_main_light_top_menu_y);
        if (s_main_light_top_menu_target_y == MAIN_LIGHT_TOP_MENU_HIDDEN_Y &&
            s_main_light_top_menu_y == MAIN_LIGHT_TOP_MENU_HIDDEN_Y) {
            lv_obj_add_flag(objects.top_menu_panel, LV_OBJ_FLAG_HIDDEN);
        }
        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainEdgeMenuInitLocked(void)
{
    if (objects.termo_icon_heat_on_11 != NULL) {
        lv_obj_add_flag(objects.termo_icon_heat_on_11, LV_OBJ_FLAG_CLICKABLE);
    }
    if (objects.termo_icon_heat_on_12 != NULL) {
        lv_obj_add_flag(objects.termo_icon_heat_on_12, LV_OBJ_FLAG_CLICKABLE);
    }
    if (objects.termo_icon_heat_on_9 != NULL) {
        lv_obj_add_flag(objects.termo_icon_heat_on_9, LV_OBJ_FLAG_CLICKABLE);
    }

    AppDisplayMainEdgeMenusHideNowLocked();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainEdgeMenuOnTick(uint32_t now_ms)
{
    int16_t delta;

    if (objects.main_r_menu_panel == NULL) {
        return;
    }

    if (s_main_edge_menu_hide_after_ms != 0U &&
        (int32_t)(now_ms - s_main_edge_menu_hide_after_ms) >= 0) {
        AppDisplayMainEdgeMenuSetTarget(false, now_ms);
    }

    if (s_main_edge_menu_x == s_main_edge_menu_target_x) {
        return;
    }

    delta = s_main_edge_menu_target_x - s_main_edge_menu_x;
    if (delta > MAIN_EDGE_MENU_ANIM_STEP_PX) {
        delta = MAIN_EDGE_MENU_ANIM_STEP_PX;
    } else if (delta < -MAIN_EDGE_MENU_ANIM_STEP_PX) {
        delta = -MAIN_EDGE_MENU_ANIM_STEP_PX;
    }

    s_main_edge_menu_x += delta;
    AppDisplayMainAuxPanelsUpdateDimState();

    if (lvgl_port_lock(0)) {
        if (s_main_edge_menu_target_x == MAIN_EDGE_MENU_VISIBLE_X) {
            lv_obj_clear_flag(objects.main_r_menu_panel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(objects.main_r_menu_panel);
        }
        lv_obj_set_x(objects.main_r_menu_panel, s_main_edge_menu_x);
        AppDisplayMainAuxPanelsSetDimLocked(s_main_aux_panels_dimmed);
        if (s_main_edge_menu_target_x == MAIN_EDGE_MENU_HIDDEN_X &&
            s_main_edge_menu_x == MAIN_EDGE_MENU_HIDDEN_X) {
            lv_obj_add_flag(objects.main_r_menu_panel, LV_OBJ_FLAG_HIDDEN);
            AppDisplayMainAuxPanelsSetDimLocked(s_main_aux_panels_dimmed);
        }
        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayMainLeftEdgeMenuOnTick(uint32_t now_ms)
{
    int16_t delta;

    if (objects.main_l_menu_panel == NULL) {
        return;
    }

    if (s_main_left_edge_menu_hide_after_ms != 0U &&
        (int32_t)(now_ms - s_main_left_edge_menu_hide_after_ms) >= 0) {
        AppDisplayMainLeftEdgeMenuSetTarget(false, now_ms);
    }

    if (s_main_left_edge_menu_x == s_main_left_edge_menu_target_x) {
        return;
    }

    delta = s_main_left_edge_menu_target_x - s_main_left_edge_menu_x;
    if (delta > MAIN_EDGE_MENU_ANIM_STEP_PX) {
        delta = MAIN_EDGE_MENU_ANIM_STEP_PX;
    } else if (delta < -MAIN_EDGE_MENU_ANIM_STEP_PX) {
        delta = -MAIN_EDGE_MENU_ANIM_STEP_PX;
    }

    s_main_left_edge_menu_x += delta;
    AppDisplayMainAuxPanelsUpdateDimState();

    if (lvgl_port_lock(0)) {
        if (s_main_left_edge_menu_target_x == MAIN_LEFT_EDGE_MENU_VISIBLE_X) {
            lv_obj_clear_flag(objects.main_l_menu_panel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(objects.main_l_menu_panel);
        }
        lv_obj_set_x(objects.main_l_menu_panel, s_main_left_edge_menu_x);
        AppDisplayMainAuxPanelsSetDimLocked(s_main_aux_panels_dimmed);
        if (s_main_left_edge_menu_target_x == MAIN_LEFT_EDGE_MENU_HIDDEN_X &&
            s_main_left_edge_menu_x == MAIN_LEFT_EDGE_MENU_HIDDEN_X) {
            lv_obj_add_flag(objects.main_l_menu_panel, LV_OBJ_FLAG_HIDDEN);
            AppDisplayMainAuxPanelsSetDimLocked(s_main_aux_panels_dimmed);
        }
        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayRegisterTouchActivity(uint32_t now_ms)
{
    if (!s_brightness_runtime_ready) {
        return;
    }

    g_app.display.last_touch_ms = now_ms;
    g_app.display.idle_ms = 0U;
    s_touch_activity_guard_until_ms = now_ms + 1000UL;

    int32_t screen_id = eez_flow_get_current_screen();

    if (screen_id != SCREEN_ID_MAIN && screen_id != SCREEN_ID_MAIN_LIGHT) {
        g_app.display.tab_last_activity_ms = now_ms;
    } else if (screen_id == SCREEN_ID_MAIN && s_main_panel_mode && s_tabview_page_visible) {
        g_app.display.tab_last_activity_ms = now_ms;
    } else if (screen_id == SCREEN_ID_MAIN && !s_main_panel_mode && s_main_tabview != NULL &&
               lv_tabview_get_tab_act(s_main_tabview) != 0U) {
        g_app.display.tab_last_activity_ms = now_ms;
    }

    bool wake_touch = g_app.display.dimmed ||
        (g_app.display.target_brightness != g_app.display.active_brightness &&
         (!g_app.display.fade_active ||
          g_app.display.fade_target_brightness != g_app.display.active_brightness));

    if (wake_touch) {
        s_main_aux_wake_touch_pending = true;
        g_app.display.dimmed = false;
        ESP_LOGI(TAG, "Display touch, restoring brightness to %u %%", g_app.display.active_brightness);
        AppDisplayBrightnessStartFade(g_app.display.active_brightness, now_ms, g_app.display.fade_wake_ms);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetTabBarVisible(bool visible)
{
    if (s_main_panel_mode && !s_tabview_page_visible) {
        s_tab_bar_visible = false;
        return;
    }

    if (s_main_tab_btns == NULL || s_tab_bar_visible == visible) {
        return;
    }

    s_tab_bar_visible = visible;

    if (visible) {
        lv_obj_clear_flag(s_main_tab_btns, LV_OBJ_FLAG_HIDDEN);
        s_tab_bar_last_activity_ms = AppDisplayNowMs();
    } else {
        lv_obj_add_flag(s_main_tab_btns, LV_OBJ_FLAG_HIDDEN);
        s_tab_bar_tracking = false;
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static uint32_t AppDisplayConfigCarouselItemCountLocked(void)
{
    if (objects.config_img_scroll_container == NULL) {
        return 0U;
    }

    return lv_obj_get_child_cnt(objects.config_img_scroll_container);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static int32_t AppDisplayConfigCarouselNormalizeIndexLocked(int32_t index)
{
    uint32_t count = AppDisplayConfigCarouselItemCountLocked();

    if (count == 0U) {
        return 0;
    }

    while (index < 0) {
        index += (int32_t)count;
    }

    while (index >= (int32_t)count) {
        index -= (int32_t)count;
    }

    return index;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static lv_coord_t AppDisplayConfigCarouselEdgePadLocked(lv_obj_t *container)
{
    lv_coord_t width;

    if (container == NULL) {
        return 0;
    }

    lv_obj_update_layout(container);
    width = lv_obj_get_width(container);
    if (width <= CONFIG_CAROUSEL_ITEM_W_PX) {
        return 0;
    }

    return (width - CONFIG_CAROUSEL_ITEM_W_PX) / 2;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayConfigCarouselApplyLocked(bool scroll_to_selected, lv_anim_enable_t anim)
{
    lv_obj_t *container = objects.config_img_scroll_container;
    uint32_t count;

    if (container == NULL) {
        return;
    }

    count = AppDisplayConfigCarouselItemCountLocked();
    if (count == 0U) {
        return;
    }

    s_config_carousel_index = AppDisplayConfigCarouselNormalizeIndexLocked(s_config_carousel_index);

    for (uint32_t i = 0U; i < count; ++i) {
        lv_obj_t *child = lv_obj_get_child(container, (int32_t)i);
        bool active = ((int32_t)i == s_config_carousel_index);

        if (child == NULL) {
            continue;
        }

        lv_obj_add_flag(child, LV_OBJ_FLAG_SNAPPABLE);
        lv_obj_clear_flag(child, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_img_opa(child, active ? LV_OPA_COVER : CONFIG_CAROUSEL_INACTIVE_OPA, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_img_set_pivot(child, 32, 32);
        lv_img_set_zoom(child, active ? CONFIG_CAROUSEL_ACTIVE_ZOOM : CONFIG_CAROUSEL_INACTIVE_ZOOM);
    }

    if (scroll_to_selected) {
        lv_obj_t *selected = lv_obj_get_child(container, s_config_carousel_index);
        if (selected != NULL) {
            lv_obj_update_layout(container);
            lv_obj_scroll_to_view(selected, anim);
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayConfigCarouselSelectNearestLocked(void)
{
    lv_obj_t *container = objects.config_img_scroll_container;
    lv_area_t cont_area;
    uint32_t count;
    int32_t best_index = -1;
    int32_t best_distance = INT32_MAX;

    if (container == NULL) {
        return;
    }

    count = AppDisplayConfigCarouselItemCountLocked();
    if (count == 0U) {
        return;
    }

    lv_obj_get_coords(container, &cont_area);
    int32_t cont_center = ((int32_t)cont_area.x1 + (int32_t)cont_area.x2) / 2;

    for (uint32_t i = 0U; i < count; ++i) {
        lv_obj_t *child = lv_obj_get_child(container, (int32_t)i);
        lv_area_t child_area;
        int32_t child_center;
        int32_t distance;

        if (child == NULL) {
            continue;
        }

        lv_obj_get_coords(child, &child_area);
        child_center = ((int32_t)child_area.x1 + (int32_t)child_area.x2) / 2;
        distance = child_center - cont_center;
        if (distance < 0) {
            distance = -distance;
        }

        if (distance < best_distance) {
            best_distance = distance;
            best_index = (int32_t)i;
        }
    }

    if (best_index >= 0) {
        s_config_carousel_index = best_index;
        AppDisplayConfigCarouselApplyLocked(false, LV_ANIM_OFF);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayConfigCarouselScrollEndCb(lv_event_t *e)
{
    (void)e;
    AppDisplayConfigCarouselSelectNearestLocked();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayInitConfigCarouselLocked(void)
{
    lv_obj_t *container = objects.config_img_scroll_container;
    lv_coord_t edge_pad;
    uint32_t count;

    if (container == NULL) {
        return;
    }

    count = AppDisplayConfigCarouselItemCountLocked();
    if (count == 0U) {
        return;
    }

    lv_obj_add_flag(container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(container,
                      LV_OBJ_FLAG_GESTURE_BUBBLE |
                      LV_OBJ_FLAG_SCROLL_CHAIN_HOR |
                      LV_OBJ_FLAG_SCROLL_CHAIN_VER |
                      LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(container, LV_DIR_HOR);
    lv_obj_set_scroll_snap_x(container, LV_SCROLL_SNAP_CENTER);
    lv_obj_set_scroll_snap_y(container, LV_SCROLL_SNAP_NONE);
    lv_obj_set_scrollbar_mode(container, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(container, LV_FLEX_FLOW_ROW);
    edge_pad = AppDisplayConfigCarouselEdgePadLocked(container);
    lv_obj_set_style_pad_left(container, edge_pad, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(container, edge_pad, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(container, CONFIG_CAROUSEL_COLUMN_PAD_PX, LV_PART_MAIN | LV_STATE_DEFAULT);

    if (!s_config_carousel_initialized) {
        s_config_carousel_index = (int32_t)(count / 2U);
        s_config_carousel_initialized = true;
        lv_obj_add_event_cb(container, AppDisplayConfigCarouselScrollEndCb, LV_EVENT_SCROLL_END, NULL);
    }

    AppDisplayConfigCarouselApplyLocked(true, LV_ANIM_OFF);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayPageFromIndex(int32_t index, AppDisplayPage *page)
{
    if (page == NULL) {
        return false;
    }

    switch (index) {
    case 0:
        *page = APP_DISPLAY_PAGE_MAIN_LIGHT;
        return true;
    case 1:
        *page = APP_DISPLAY_PAGE_SYSTEM;
        return true;
    case 2:
        return false;
    case 3:
        *page = APP_DISPLAY_PAGE_CONFIG;
        return true;
    case 4:
        *page = APP_DISPLAY_PAGE_SETTINGS;
        return true;
    case 5:
        *page = APP_DISPLAY_PAGE_LOG;
        return true;
    case 6:
        *page = APP_DISPLAY_PAGE_AUX_IO;
        return true;
    case 7:
        *page = APP_DISPLAY_PAGE_MAIN_LIGHT;
        return true;
    default:
        return false;
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayShowPageInternal(AppDisplayPage page)
{
    if (s_main_tabview == NULL) {
        return;
    }

    if (page == APP_DISPLAY_PAGE_HOME) {
        page = APP_DISPLAY_PAGE_MAIN_LIGHT;
    }

    if (page == APP_DISPLAY_PAGE_HISTORY) {
        ESP_LOGW(TAG, "Graph/History page is disabled in MainLight mode");
        page = APP_DISPLAY_PAGE_MAIN_LIGHT;
    }

    if (page == APP_DISPLAY_PAGE_SYSTEM) {
        g_app.display.return_reason = DISP_RETURN_REASON_OPEN_SYSTEM;
        AppDisplayArmTabReturnGuard(PAGE_RETURN_OPEN_GUARD_MS);
        s_tabview_page_visible = false;
        s_page_home_swipe_tracking = false;
        AppDisplayMainLightTopMenuHideNowLocked();
        AppDisplayMainEdgeMenusHideNowLocked();
        AppDisplaySetTabBarVisible(false);
        eez_flow_set_screen(SCREEN_ID_SYSTEM, LV_SCR_LOAD_ANIM_NONE, 0, 0);
        AppDisplayArmTabReturnGuard(PAGE_RETURN_OPEN_GUARD_MS);
        return;
    }

    if (page == APP_DISPLAY_PAGE_CONFIG) {
        g_app.display.return_reason = DISP_RETURN_REASON_OPEN_CONFIG;
        AppDisplayArmTabReturnGuard(PAGE_RETURN_OPEN_GUARD_MS);
        s_tabview_page_visible = false;
        s_page_home_swipe_tracking = false;
        AppDisplayMainLightTopMenuHideNowLocked();
        AppDisplayMainEdgeMenusHideNowLocked();
        AppDisplaySetTabBarVisible(false);
        eez_flow_set_screen(SCREEN_ID_CONFIG, LV_SCR_LOAD_ANIM_NONE, 0, 0);
        AppDisplayInitConfigCarouselLocked();
        AppDisplayArmTabReturnGuard(PAGE_RETURN_OPEN_GUARD_MS);
        return;
    }

    if (page == APP_DISPLAY_PAGE_LOG) {
        g_app.display.return_reason = DISP_RETURN_REASON_OPEN_LOG;
        AppDisplayArmTabReturnGuard(PAGE_RETURN_OPEN_GUARD_MS);
        s_tabview_page_visible = false;
        s_page_home_swipe_tracking = false;
        AppDisplayMainLightTopMenuHideNowLocked();
        AppDisplayMainEdgeMenusHideNowLocked();
        AppDisplaySetTabBarVisible(false);
        eez_flow_set_screen(SCREEN_ID_LOG, LV_SCR_LOAD_ANIM_NONE, 0, 0);
        AppDisplayRefreshLogViewerLocked(true);
        s_log_viewer_last_update_ms = AppDisplayNowMs();
        AppDisplayArmTabReturnGuard(PAGE_RETURN_OPEN_GUARD_MS);
        return;
    }

    if (page == APP_DISPLAY_PAGE_AUX_IO) {
        g_app.display.return_reason = DISP_RETURN_REASON_OPEN_AUX_IO;
        AppDisplayArmTabReturnGuard(PAGE_RETURN_OPEN_GUARD_MS);
        s_tabview_page_visible = false;
        s_page_home_swipe_tracking = false;
        AppDisplayMainLightTopMenuHideNowLocked();
        AppDisplayMainEdgeMenusHideNowLocked();
        AppDisplaySetTabBarVisible(false);
        eez_flow_set_screen(SCREEN_ID_AUX_IO, LV_SCR_LOAD_ANIM_NONE, 0, 0);
        AppDisplayArmTabReturnGuard(PAGE_RETURN_OPEN_GUARD_MS);
        return;
    }

    if (page == APP_DISPLAY_PAGE_MAIN_LIGHT) {
        if (g_app.display.return_reason == DISP_RETURN_REASON_NONE ||
            g_app.display.return_reason == DISP_RETURN_REASON_OPEN_GRAPHS ||
            g_app.display.return_reason == DISP_RETURN_REASON_OPEN_SYSTEM ||
            g_app.display.return_reason == DISP_RETURN_REASON_OPEN_CONFIG ||
            g_app.display.return_reason == DISP_RETURN_REASON_OPEN_LOG ||
            g_app.display.return_reason == DISP_RETURN_REASON_OPEN_AUX_IO) {
            g_app.display.return_reason = DISP_RETURN_REASON_EXPLICIT_HOME;
        }
        AppDisplayArmTabReturnGuard(PAGE_RETURN_OPEN_GUARD_MS);
        s_tabview_page_visible = false;
        s_page_home_swipe_tracking = false;
        AppDisplayMainEdgeMenusHideNowLocked();
        AppDisplaySetTabBarVisible(false);
        AppDisplayUpdateMainLightDateLocked();
        AppDisplayUpdateMainLightThermoLocked();
        eez_flow_set_screen(SCREEN_ID_MAIN_LIGHT, LV_SCR_LOAD_ANIM_NONE, 0, 0);
        AppDisplayMainLightTopMenuHideNowLocked();
        AppDisplayArmTabReturnGuard(PAGE_RETURN_OPEN_GUARD_MS);
        return;
    }

    if (eez_flow_get_current_screen() != SCREEN_ID_MAIN) {
        AppDisplayMainLightTopMenuHideNowLocked();
        eez_flow_set_screen(SCREEN_ID_MAIN, LV_SCR_LOAD_ANIM_NONE, 0, 0);
    }

    uint16_t tab_index = 0U;

    switch (page) {
    case APP_DISPLAY_PAGE_SETTINGS:
        tab_index = 3U;
        break;
    case APP_DISPLAY_PAGE_HOME:
    default:
        tab_index = 0U;
        break;
    }

    if (!s_main_panel_mode) {
        lv_tabview_set_act(s_main_tabview, tab_index, LV_ANIM_OFF);
        AppDisplaySetTabBarVisible(tab_index != 0U);
        g_app.display.tab_last_activity_ms = AppDisplayNowMs();
        return;
    }

    if (page == APP_DISPLAY_PAGE_HOME) {
        s_tabview_page_visible = false;
        AppDisplayMainEdgeMenusHideNowLocked();
        lv_obj_add_flag(s_main_tabview, LV_OBJ_FLAG_HIDDEN);
        if (s_main_tab_btns != NULL) {
            lv_obj_add_flag(s_main_tab_btns, LV_OBJ_FLAG_HIDDEN);
        }
        AppDisplayShowObj(objects.main_panel, true);
        lv_obj_move_foreground(objects.main_panel);
        s_tab_bar_visible = false;
        g_app.display.tab_last_activity_ms = AppDisplayNowMs();
        return;
    }

    s_tabview_page_visible = true;
    AppDisplayMainEdgeMenusHideNowLocked();
    AppDisplayShowObj(objects.main_panel, false);
    lv_obj_clear_flag(s_main_tabview, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_main_tabview);
    if (s_main_tab_btns != NULL) {
        lv_obj_clear_flag(s_main_tab_btns, LV_OBJ_FLAG_HIDDEN);
    }
    lv_tabview_set_act(s_main_tabview, tab_index, LV_ANIM_OFF);
    s_tab_bar_visible = true;
    s_tab_bar_last_activity_ms = AppDisplayNowMs();
    g_app.display.tab_last_activity_ms = s_tab_bar_last_activity_ms;
    AppDisplayArmTabReturnGuard(TAB_RETURN_OPEN_GUARD_MS);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayShowPage(AppDisplayPage page)
{
    AppDisplayShowPageInternal(page);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayRequestPageIndex(int32_t index)
{
    AppDisplayPage page;

    if (!AppDisplayPageFromIndex(index, &page)) {
        ESP_LOGW(TAG, "Ignored unknown page index: %ld", (long)index);
        return;
    }

    AppDisplayShowPageInternal(page);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayConfigCarouselShift(int32_t delta)
{
    if (delta == 0) {
        return;
    }

    s_config_carousel_index = AppDisplayConfigCarouselNormalizeIndexLocked(s_config_carousel_index + delta);
    AppDisplayConfigCarouselApplyLocked(true, LV_ANIM_ON);
    AppDisplayArmTabReturnGuard(PAGE_RETURN_OPEN_GUARD_MS);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayHoldTabReturn(uint32_t guard_ms)
{
    AppDisplayArmTabReturnGuard(guard_ms);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////////////////////////////////
static int16_t AppDisplayTempToX10(float temperature_c)
{
    return (int16_t)((temperature_c * 10.0f) + (temperature_c >= 0.0f ? 0.5f : -0.5f));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static int16_t AppDisplayRhToX10(float humidity_rh)
{
    return (int16_t)((humidity_rh * 10.0f) + (humidity_rh >= 0.0f ? 0.5f : -0.5f));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static int16_t AppDisplayClampS16(int32_t value, int16_t min, int16_t max)
{
    if (value < min) {
        return min;
    }

    if (value > max) {
        return max;
    }

    return value;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayTimeIsValid(time_t ts)
{
    struct tm timeinfo;

    if (ts <= 0) {
        return false;
    }

    localtime_r(&ts, &timeinfo);
    return (timeinfo.tm_year + 1900) >= 2024;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayClearHistoryStateLocked(void)
{
    AppDisplayClearHistoryChartValuesLocked();
    AppDisplayRefreshHistoryChartsLocked();
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, false);
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, false);
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, false);

    s_history_last_sample_ms = 0;
    s_history_last_sample_ts = 0;
    s_history_sample_count = 0;
    s_history_sample_wr = 0;
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, false);
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, false);
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, false);
    AppDisplayShowHistoryCursorLabels(false);
    AppDisplayUpdateHistoryStatsLabelsLocked();
    AppDisplayUpdateHistoryWindowLabelLocked();
    AppDisplayUpdateHistoryNavButtonsLocked();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayStoreHistorySampleAt(time_t ts, int16_t temp_x10, int16_t rh_x10, uint16_t co2_ppm)
{
    s_history_samples[s_history_sample_wr].ts = ts;
    s_history_samples[s_history_sample_wr].temp_x10 = temp_x10;
    s_history_samples[s_history_sample_wr].rh_x10 = rh_x10;
    s_history_samples[s_history_sample_wr].co2_ppm = co2_ppm;

    s_history_sample_wr = (uint16_t)((s_history_sample_wr + 1U) % HISTORY_POINTS);
    if (s_history_sample_count < HISTORY_POINTS) {
        s_history_sample_count++;
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetHistoryChartPointLocked(uint16_t point_idx,
                                                 int16_t raw_temp_x10,
                                                 int16_t raw_rh_x10,
                                                 uint16_t co2_ppm)
{
    if (point_idx >= HISTORY_POINTS) {
        return;
    }

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL && s_temp24_series != NULL) {
        int16_t temp_x10 = AppDisplayClampS16(raw_temp_x10,
                                              TEMP_HISTORY_MIN_X10,
                                              TEMP_HISTORY_MAX_X10);
        lv_chart_set_value_by_id(APP_DISPLAY_HISTORY_OBJ_UNUSED, s_temp24_series, point_idx, temp_x10);
    }

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL && s_rh24_series != NULL) {
        int16_t rh_x10 = AppDisplayClampS16(raw_rh_x10,
                                            RH_HISTORY_MIN_X10,
                                            RH_HISTORY_MAX_X10);
        lv_chart_set_value_by_id(APP_DISPLAY_HISTORY_OBJ_UNUSED, s_rh24_series, point_idx, rh_x10);
    }

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL && s_co224_series != NULL) {
        int16_t co2 = AppDisplayClampS16(co2_ppm, CO2_HISTORY_MIN_PPM, CO2_HISTORY_MAX_PPM);
        lv_chart_set_value_by_id(APP_DISPLAY_HISTORY_OBJ_UNUSED, s_co224_series, point_idx, co2);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayClearHistoryChartValuesLocked(void)
{
    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL && s_temp24_series != NULL) {
        lv_chart_set_all_value(APP_DISPLAY_HISTORY_OBJ_UNUSED, s_temp24_series, LV_CHART_POINT_NONE);
        lv_chart_set_x_start_point(APP_DISPLAY_HISTORY_OBJ_UNUSED, s_temp24_series, 0);
    }

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL && s_rh24_series != NULL) {
        lv_chart_set_all_value(APP_DISPLAY_HISTORY_OBJ_UNUSED, s_rh24_series, LV_CHART_POINT_NONE);
        lv_chart_set_x_start_point(APP_DISPLAY_HISTORY_OBJ_UNUSED, s_rh24_series, 0);
    }

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL && s_co224_series != NULL) {
        lv_chart_set_all_value(APP_DISPLAY_HISTORY_OBJ_UNUSED, s_co224_series, LV_CHART_POINT_NONE);
        lv_chart_set_x_start_point(APP_DISPLAY_HISTORY_OBJ_UNUSED, s_co224_series, 0);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayRefreshHistoryChartsLocked(void)
{
    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        lv_chart_refresh(APP_DISPLAY_HISTORY_OBJ_UNUSED);
    }
    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        lv_chart_refresh(APP_DISPLAY_HISTORY_OBJ_UNUSED);
    }
    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        lv_chart_refresh(APP_DISPLAY_HISTORY_OBJ_UNUSED);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetHistoryOverlayLine(lv_obj_t *line, lv_obj_t *chart, lv_point_t *points, int32_t x)
{
    lv_obj_t *container = APP_DISPLAY_HISTORY_OBJ_UNUSED;
    int32_t y;
    int32_t h;

    if (line == NULL || chart == NULL || container == NULL || points == NULL) {
        return;
    }

    y = lv_obj_get_y(chart) - lv_obj_get_y(container);
    h = lv_obj_get_height(chart);

    points[0].x = 0;
    points[0].y = 0;
    points[1].x = 0;
    points[1].y = h;

    lv_line_set_points(line, points, 2);
    lv_obj_set_pos(line, x, y);
    lv_obj_clear_flag(line, LV_OBJ_FLAG_HIDDEN);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayHistoryFindMidnightX(int32_t *x)
{
    uint16_t oldest;
    uint16_t blank_points;
    int32_t last_yday = -1;
    int32_t last_year = -1;
    struct tm timeinfo;

    if (x == NULL || s_history_sample_count < 2U || APP_DISPLAY_HISTORY_OBJ_UNUSED == NULL) {
        return false;
    }

    oldest = s_history_sample_count < HISTORY_POINTS ? 0U : s_history_sample_wr;
    blank_points = s_history_sample_count < HISTORY_POINTS ?
                   (uint16_t)(HISTORY_POINTS - s_history_sample_count) : 0U;

    for (uint16_t i = 0; i < s_history_sample_count; i++) {
        const AppDisplayHistorySample *sample = &s_history_samples[(oldest + i) % HISTORY_POINTS];
        int32_t year;

        if (!AppDisplayTimeIsValid(sample->ts)) {
            continue;
        }

        localtime_r(&sample->ts, &timeinfo);
        year = timeinfo.tm_year;

        if (last_yday >= 0 && (timeinfo.tm_yday != last_yday || year != last_year)) {
            uint16_t point_idx = (uint16_t)(blank_points + i);
            int32_t chart_w = lv_obj_get_width(APP_DISPLAY_HISTORY_OBJ_UNUSED);

            if (chart_w <= 1) {
                return false;
            }

            *x = ((int32_t)point_idx * (chart_w - 1)) / (int32_t)(HISTORY_POINTS - 1U);
            if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
                *x += lv_obj_get_x(APP_DISPLAY_HISTORY_OBJ_UNUSED) - lv_obj_get_x(APP_DISPLAY_HISTORY_OBJ_UNUSED);
            }
            return true;
        }

        last_yday = timeinfo.tm_yday;
        last_year = year;
    }

    return false;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateHistoryNoonLinesLocked(void)
{
    int32_t x = 0;

    if (!AppDisplayHistoryFindMidnightX(&x)) {
        AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, false);
        AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, false);
        AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, false);
        return;
    }

    AppDisplaySetHistoryOverlayLine(APP_DISPLAY_HISTORY_OBJ_UNUSED,
                                    APP_DISPLAY_HISTORY_OBJ_UNUSED,
                                    s_history_noon_top_points,
                                    x);
    AppDisplaySetHistoryOverlayLine(APP_DISPLAY_HISTORY_OBJ_UNUSED,
                                    APP_DISPLAY_HISTORY_OBJ_UNUSED,
                                    s_history_noon_mid_points,
                                    x);
    AppDisplaySetHistoryOverlayLine(APP_DISPLAY_HISTORY_OBJ_UNUSED,
                                    APP_DISPLAY_HISTORY_OBJ_UNUSED,
                                    s_history_noon_bot_points,
                                    x);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateHistoryNavButtonsLocked(void)
{
    bool has_older = false;
    bool has_newer = false;

    if (s_history_cache_loaded && s_history_cache_count > 0U && AppDisplayTimeIsValid(s_history_window_end_ts)) {
        time_t window_start_ts = s_history_window_end_ts - (time_t)HISTORY_WINDOW_SEC;

        has_older = s_history_cache_samples[0].ts < window_start_ts;
        has_newer = s_history_cache_samples[s_history_cache_count - 1U].ts >= s_history_window_end_ts;
    }

    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, has_older);
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, has_newer);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayRedrawHistoryChartsLocked(void)
{
    uint16_t oldest;
    uint16_t blank_points;

    AppDisplayClearHistoryChartValuesLocked();

    if (s_history_sample_count > 0U) {
        oldest = s_history_sample_count < HISTORY_POINTS ? 0U : s_history_sample_wr;
        blank_points = s_history_sample_count < HISTORY_POINTS ?
                       (uint16_t)(HISTORY_POINTS - s_history_sample_count) : 0U;

        for (uint16_t i = 0; i < s_history_sample_count; i++) {
            const AppDisplayHistorySample *sample = &s_history_samples[(oldest + i) % HISTORY_POINTS];
            uint16_t point_idx = (uint16_t)(blank_points + i);

            AppDisplaySetHistoryChartPointLocked(point_idx,
                                                 sample->temp_x10,
                                                 sample->rh_x10,
                                                 sample->co2_ppm);
        }
    }

    AppDisplayRefreshHistoryChartsLocked();
    AppDisplayUpdateHistoryNoonLinesLocked();
    AppDisplayUpdateHistoryNavButtonsLocked();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayStyleHistoryChart(lv_obj_t *chart)
{
    if (chart == NULL) {
        return;
    }

    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, HISTORY_POINTS);
    lv_chart_set_update_mode(chart, LV_CHART_UPDATE_MODE_CIRCULAR);
    lv_chart_set_div_line_count(chart, 4, 5);
    lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_Y, 0, 0, 0, 0, false, 0);
    lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_X, 0, 0, 0, 0, false, 0);

    lv_obj_set_style_bg_color(chart, lv_color_hex(0x050505), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(chart, lv_color_hex(0x404040), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_color(chart, lv_color_hex(0x303030), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(chart, lv_color_hex(0xa8a8a8), LV_PART_TICKS | LV_STATE_DEFAULT);
    lv_obj_set_style_size(chart, 0, LV_PART_INDICATOR | LV_STATE_DEFAULT);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayStyleHistoryLabel(lv_obj_t *label, const char *text, uint32_t color)
{
    if (label == NULL) {
        return;
    }

    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayStyleHistoryCursorLine(lv_obj_t *line, uint32_t color)
{
    if (line == NULL) {
        return;
    }

    lv_obj_set_style_line_color(line, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(line, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_opa(line, 128, LV_PART_MAIN | LV_STATE_DEFAULT);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayStyleHistoryCursorLabel(lv_obj_t *label, uint32_t color)
{
    if (label == NULL) {
        return;
    }

    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(label, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayInitSystemInfoLabels(void)
{
    char fw_text[160];

    if (objects.system_main_container != NULL) {
        lv_obj_set_size(objects.system_main_container, LV_PCT(100), LV_PCT(100));
        lv_obj_add_flag(objects.system_main_container, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(objects.system_main_container,
                          LV_OBJ_FLAG_GESTURE_BUBBLE |
                          LV_OBJ_FLAG_SCROLL_CHAIN_HOR |
                          LV_OBJ_FLAG_SCROLL_CHAIN_VER |
                          LV_OBJ_FLAG_SCROLL_ELASTIC |
                          LV_OBJ_FLAG_SCROLL_MOMENTUM |
                          LV_OBJ_FLAG_SCROLL_WITH_ARROW |
                          LV_OBJ_FLAG_SNAPPABLE);
        lv_obj_set_scroll_dir(objects.system_main_container, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(objects.system_main_container, LV_SCROLLBAR_MODE_AUTO);
    }

    if (objects.weather_location != NULL) {
        lv_label_set_long_mode(objects.weather_location, LV_LABEL_LONG_DOT);
    }

    if (objects.label_sdc != NULL) {
        lv_label_set_long_mode(objects.label_sdc, LV_LABEL_LONG_WRAP);
        lv_label_set_text(objects.label_sdc, "SD Card:\ninitializing...");
    }

    if (objects.label_mqtt != NULL) {
        lv_label_set_long_mode(objects.label_mqtt, LV_LABEL_LONG_WRAP);
        lv_label_set_text(objects.label_mqtt, "MQTT/HA:\noffline");
    }

    if (objects.label_new_fw_info != NULL) {
        lv_label_set_long_mode(objects.label_new_fw_info, LV_LABEL_LONG_WRAP);
        AppOtaFormatUiInfo(fw_text, sizeof(fw_text));
        lv_label_set_text(objects.label_new_fw_info, fw_text);
    }

    if (objects.label_thermo_info != NULL) {
        lv_label_set_long_mode(objects.label_thermo_info, LV_LABEL_LONG_WRAP);
        lv_label_set_text(objects.label_thermo_info, "Thermostat:\nwaiting for sensor data");
    }

    if (objects.label_mem_info != NULL) {
        lv_label_set_long_mode(objects.label_mem_info, LV_LABEL_LONG_WRAP);
        lv_label_set_text(objects.label_mem_info, "Memory:\nwaiting for heap data");
    }

    AppDisplayShowObj(objects.led_new_fw, false);
    AppDisplayShowObj(objects.but_start_fw_update, false);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayInitHistoryCursorLabels(void)
{
    AppDisplayStyleHistoryCursorLabel(APP_DISPLAY_HISTORY_OBJ_UNUSED, 0xd0d0d0);
    AppDisplayStyleHistoryCursorLabel(APP_DISPLAY_HISTORY_OBJ_UNUSED, 0x00ff2c);
    AppDisplayStyleHistoryCursorLabel(APP_DISPLAY_HISTORY_OBJ_UNUSED, 0x1ea7ff);
    AppDisplayStyleHistoryCursorLabel(APP_DISPLAY_HISTORY_OBJ_UNUSED, 0xffd000);

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        lv_label_set_text_static(APP_DISPLAY_HISTORY_OBJ_UNUSED, "Cursor time: --.--. ---- / --:--");
    }
    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        lv_label_set_text_static(APP_DISPLAY_HISTORY_OBJ_UNUSED, "-");
    }
    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        lv_label_set_text_static(APP_DISPLAY_HISTORY_OBJ_UNUSED, "-");
    }
    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        lv_label_set_text_static(APP_DISPLAY_HISTORY_OBJ_UNUSED, "-");
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayFormatHistoryX10(char *buf, size_t buf_size, int32_t value_x10)
{
    if (buf == NULL || buf_size == 0) {
        return;
    }

    snprintf(buf, buf_size, "%d.%d",
             (int)(value_x10 / 10),
             (int)(value_x10 >= 0 ? value_x10 % 10 : -(value_x10 % 10)));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetStatsLabels(lv_obj_t *min_label,
                                     lv_obj_t *avg_label,
                                     lv_obj_t *max_label,
                                     int32_t min_value,
                                     int32_t avg_value,
                                     int32_t max_value,
                                     bool x10,
                                     bool valid)
{
    char value_text[16];

    if (!valid) {
        if (min_label != NULL) {
            lv_label_set_text_static(min_label, "min = -");
        }
        if (avg_label != NULL) {
            lv_label_set_text_static(avg_label, "avg = -");
        }
        if (max_label != NULL) {
            lv_label_set_text_static(max_label, "max = -");
        }
        return;
    }

    if (min_label != NULL) {
        if (x10) {
            AppDisplayFormatHistoryX10(value_text, sizeof(value_text), min_value);
        } else {
            snprintf(value_text, sizeof(value_text), "%ld", (long)min_value);
        }
        lv_label_set_text_fmt(min_label, "min = %s", value_text);
    }

    if (avg_label != NULL) {
        if (x10) {
            AppDisplayFormatHistoryX10(value_text, sizeof(value_text), avg_value);
        } else {
            snprintf(value_text, sizeof(value_text), "%ld", (long)avg_value);
        }
        lv_label_set_text_fmt(avg_label, "avg = %s", value_text);
    }

    if (max_label != NULL) {
        if (x10) {
            AppDisplayFormatHistoryX10(value_text, sizeof(value_text), max_value);
        } else {
            snprintf(value_text, sizeof(value_text), "%ld", (long)max_value);
        }
        lv_label_set_text_fmt(max_label, "max = %s", value_text);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateHistoryStatsLabelsLocked(void)
{
    uint16_t oldest;
    int32_t temp_min = 0;
    int32_t temp_max = 0;
    int64_t temp_sum = 0;
    int32_t rh_min = 0;
    int32_t rh_max = 0;
    int64_t rh_sum = 0;
    int32_t co2_min = 0;
    int32_t co2_max = 0;
    int64_t co2_sum = 0;
    bool valid = s_history_sample_count > 0;

    if (valid) {
        oldest = s_history_sample_count < HISTORY_POINTS ? 0U : s_history_sample_wr;

        for (uint16_t i = 0; i < s_history_sample_count; i++) {
            const AppDisplayHistorySample *sample = &s_history_samples[(oldest + i) % HISTORY_POINTS];

            if (i == 0) {
                temp_min = temp_max = sample->temp_x10;
                rh_min = rh_max = sample->rh_x10;
                co2_min = co2_max = sample->co2_ppm;
            } else {
                if (sample->temp_x10 < temp_min) {
                    temp_min = sample->temp_x10;
                }
                if (sample->temp_x10 > temp_max) {
                    temp_max = sample->temp_x10;
                }
                if (sample->rh_x10 < rh_min) {
                    rh_min = sample->rh_x10;
                }
                if (sample->rh_x10 > rh_max) {
                    rh_max = sample->rh_x10;
                }
                if ((int32_t)sample->co2_ppm < co2_min) {
                    co2_min = sample->co2_ppm;
                }
                if ((int32_t)sample->co2_ppm > co2_max) {
                    co2_max = sample->co2_ppm;
                }
            }

            temp_sum += sample->temp_x10;
            rh_sum += sample->rh_x10;
            co2_sum += sample->co2_ppm;
        }
    }

    AppDisplaySetStatsLabels(APP_DISPLAY_HISTORY_OBJ_UNUSED,
                             APP_DISPLAY_HISTORY_OBJ_UNUSED,
                             APP_DISPLAY_HISTORY_OBJ_UNUSED,
                             temp_min,
                             valid ? (int32_t)(temp_sum / s_history_sample_count) : 0,
                             temp_max,
                             true,
                             valid);
    AppDisplaySetStatsLabels(APP_DISPLAY_HISTORY_OBJ_UNUSED,
                             APP_DISPLAY_HISTORY_OBJ_UNUSED,
                             APP_DISPLAY_HISTORY_OBJ_UNUSED,
                             rh_min,
                             valid ? (int32_t)(rh_sum / s_history_sample_count) : 0,
                             rh_max,
                             true,
                             valid);
    AppDisplaySetStatsLabels(APP_DISPLAY_HISTORY_OBJ_UNUSED,
                             APP_DISPLAY_HISTORY_OBJ_UNUSED,
                             APP_DISPLAY_HISTORY_OBJ_UNUSED,
                             co2_min,
                             valid ? (int32_t)(co2_sum / s_history_sample_count) : 0,
                             co2_max,
                             false,
                             valid);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateHistoryWindowLabelLocked(void)
{
    char text[48];
    uint16_t oldest;
    time_t label_ts = 0;
    struct tm timeinfo;

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED == NULL) {
        return;
    }

    if (s_history_sample_count > 0) {
        oldest = s_history_sample_count < HISTORY_POINTS ? 0U : s_history_sample_wr;
        label_ts = s_history_samples[oldest].ts;
    }

    if (label_ts > 0) {
        localtime_r(&label_ts, &timeinfo);
        if ((timeinfo.tm_year + 1900) >= 2024) {
            snprintf(text, sizeof(text), "%02d.%02d.%04d - %u samples",
                     timeinfo.tm_mday,
                     timeinfo.tm_mon + 1,
                     timeinfo.tm_year + 1900,
                     (unsigned)s_history_sample_count);
        } else {
            snprintf(text, sizeof(text), "--.--.---- - %u samples", (unsigned)s_history_sample_count);
        }
    } else {
        snprintf(text, sizeof(text), "--.--.---- - 0 samples");
    }

    lv_label_set_text(APP_DISPLAY_HISTORY_OBJ_UNUSED, text);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayInitHistoryCharts(void)
{
    AppDisplayStyleHistoryChart(APP_DISPLAY_HISTORY_OBJ_UNUSED);
    AppDisplayStyleHistoryChart(APP_DISPLAY_HISTORY_OBJ_UNUSED);
    AppDisplayStyleHistoryChart(APP_DISPLAY_HISTORY_OBJ_UNUSED);

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        lv_chart_set_range(APP_DISPLAY_HISTORY_OBJ_UNUSED, LV_CHART_AXIS_PRIMARY_Y, TEMP_HISTORY_MIN_X10, TEMP_HISTORY_MAX_X10);
        s_temp24_series = lv_chart_add_series(APP_DISPLAY_HISTORY_OBJ_UNUSED, lv_color_hex(0x00ff2c), LV_CHART_AXIS_PRIMARY_Y);
        lv_chart_set_all_value(APP_DISPLAY_HISTORY_OBJ_UNUSED, s_temp24_series, LV_CHART_POINT_NONE);
    }

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        lv_chart_set_range(APP_DISPLAY_HISTORY_OBJ_UNUSED, LV_CHART_AXIS_PRIMARY_Y, RH_HISTORY_MIN_X10, RH_HISTORY_MAX_X10);
        s_rh24_series = lv_chart_add_series(APP_DISPLAY_HISTORY_OBJ_UNUSED, lv_color_hex(0x1ea7ff), LV_CHART_AXIS_PRIMARY_Y);
        lv_chart_set_all_value(APP_DISPLAY_HISTORY_OBJ_UNUSED, s_rh24_series, LV_CHART_POINT_NONE);
    }

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        lv_chart_set_range(APP_DISPLAY_HISTORY_OBJ_UNUSED, LV_CHART_AXIS_PRIMARY_Y, CO2_HISTORY_MIN_PPM, CO2_HISTORY_MAX_PPM);
        s_co224_series = lv_chart_add_series(APP_DISPLAY_HISTORY_OBJ_UNUSED, lv_color_hex(0xffd000), LV_CHART_AXIS_PRIMARY_Y);
        lv_chart_set_all_value(APP_DISPLAY_HISTORY_OBJ_UNUSED, s_co224_series, LV_CHART_POINT_NONE);
    }

    AppDisplayStyleHistoryLabel(APP_DISPLAY_HISTORY_OBJ_UNUSED, "Temp [C]", 0x00ff2c);
    AppDisplayStyleHistoryLabel(APP_DISPLAY_HISTORY_OBJ_UNUSED, "RH [%]", 0x1ea7ff);
    AppDisplayStyleHistoryLabel(APP_DISPLAY_HISTORY_OBJ_UNUSED, "CO2 [ppm]", 0xffd000);
    AppDisplayStyleHistoryCursorLine(APP_DISPLAY_HISTORY_OBJ_UNUSED, 0xffffff);
    AppDisplayStyleHistoryCursorLine(APP_DISPLAY_HISTORY_OBJ_UNUSED, 0xffffff);
    AppDisplayStyleHistoryCursorLine(APP_DISPLAY_HISTORY_OBJ_UNUSED, 0xffffff);
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, false);
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, false);
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, false);
    AppDisplayInitHistoryCursorLabels();

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        lv_obj_add_flag(APP_DISPLAY_HISTORY_OBJ_UNUSED, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_move_foreground(APP_DISPLAY_HISTORY_OBJ_UNUSED);
    }

    AppDisplayClearHistoryStateLocked();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayStoreHistorySample(time_t ts, int16_t temp_x10, int16_t rh_x10, uint16_t co2_ppm)
{
    if (!AppDisplayTimeIsValid(ts)) {
        ts = time(NULL);
    }

    AppDisplayStoreHistorySampleAt(ts, temp_x10, rh_x10, co2_ppm);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayAddHistorySample(float temperature_c, float humidity_rh, uint16_t co2_ppm)
{
    int16_t raw_temp_x10;
    int16_t raw_rh_x10;
    time_t now_ts = time(NULL);
    uint32_t now_ms = AppDisplayNowMs();
    AppDisplayHistorySample sample;
    bool was_at_latest = true;
    uint16_t count;
    uint16_t wr;
    time_t window_end_ts;

    if (s_temp24_series == NULL && s_rh24_series == NULL && s_co224_series == NULL) {
        return;
    }

    if (AppDisplayTimeIsValid(now_ts)) {
        if (s_history_last_sample_ts != 0 &&
            (time_t)(now_ts - s_history_last_sample_ts) < (time_t)HISTORY_SAMPLE_SEC) {
            return;
        }
        s_history_last_sample_ts = now_ts;
    } else {
        if (s_history_last_sample_ms != 0 &&
            (uint32_t)(now_ms - s_history_last_sample_ms) < HISTORY_SAMPLE_MS) {
            return;
        }
    }

    s_history_last_sample_ms = now_ms;
    raw_temp_x10 = AppDisplayTempToX10(temperature_c);
    raw_rh_x10 = AppDisplayRhToX10(humidity_rh);
    sample.ts = AppDisplayTimeIsValid(now_ts) ? now_ts : time(NULL);
    sample.temp_x10 = raw_temp_x10;
    sample.rh_x10 = raw_rh_x10;
    sample.co2_ppm = co2_ppm;

    if (s_history_cache_loaded &&
        s_history_cache_count > 0U &&
        AppDisplayTimeIsValid(s_history_window_end_ts)) {
        was_at_latest = s_history_cache_samples[s_history_cache_count - 1U].ts < s_history_window_end_ts;
    }

    AppDisplayHistoryCacheUpsertLatest(&sample);

    if (s_history_cache_loaded) {
        if (!was_at_latest) {
            return;
        }

        window_end_ts = AppDisplayHistoryLatestWindowEnd();
        if (AppDisplayHistoryLoadWindowEnding(s_history_load_samples, &count, &wr, window_end_ts)) {
            s_history_window_end_ts = window_end_ts;
            AppDisplayHistoryApplyLoadedLocked(s_history_load_samples, count, wr);
            return;
        }
    }

    if (!was_at_latest) {
        return;
    }

    AppDisplayStoreHistorySample(now_ts, raw_temp_x10, raw_rh_x10, co2_ppm);
    AppDisplayRedrawHistoryChartsLocked();

    AppDisplayUpdateHistoryStatsLabelsLocked();
    AppDisplayUpdateHistoryWindowLabelLocked();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayParseHistoryCsvLine(const char *line, AppDisplayHistorySample *sample)
{
    int year;
    int mon;
    int day;
    int hour;
    int min;
    int sec;
    float temp_c;
    float rh_pct;
    unsigned co2_ppm = 0U;
    int parsed;
    struct tm timeinfo = {0};
    time_t ts;

    if (line == NULL || sample == NULL) {
        return false;
    }

    parsed = sscanf(line, "%d-%d-%d %d:%d:%d;%f;%f;%u",
                    &year, &mon, &day, &hour, &min, &sec,
                    &temp_c, &rh_pct, &co2_ppm);
    if (parsed != 8 && parsed != 9) {
        return false;
    }

    if (year < 2024 || mon < 1 || mon > 12 || day < 1 || day > 31 ||
        hour < 0 || hour > 23 || min < 0 || min > 59 || sec < 0 || sec > 59 ||
        co2_ppm > UINT16_MAX) {
        return false;
    }

    timeinfo.tm_year = year - 1900;
    timeinfo.tm_mon = mon - 1;
    timeinfo.tm_mday = day;
    timeinfo.tm_hour = hour;
    timeinfo.tm_min = min;
    timeinfo.tm_sec = sec;
    timeinfo.tm_isdst = -1;

    ts = mktime(&timeinfo);
    if (!AppDisplayTimeIsValid(ts)) {
        return false;
    }

    sample->ts = ts;
    sample->temp_x10 = AppDisplayTempToX10(temp_c);
    sample->rh_x10 = AppDisplayRhToX10(rh_pct);
    sample->co2_ppm = (uint16_t)co2_ppm;
    return true;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayHistoryLoadPushSample(AppDisplayHistorySample *samples,
                                            uint16_t *count,
                                            uint16_t *wr,
                                            const AppDisplayHistorySample *sample)
{
    samples[*wr] = *sample;
    *wr = (uint16_t)((*wr + 1U) % HISTORY_POINTS);
    if (*count < HISTORY_POINTS) {
        (*count)++;
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayHistoryCacheEnsureCapacity(uint32_t needed)
{
    uint32_t new_capacity;
    size_t bytes;
    void *new_samples;

    if (needed > HISTORY_CACHE_MAX_SAMPLES) {
        needed = HISTORY_CACHE_MAX_SAMPLES;
    }

    if (needed <= s_history_cache_capacity) {
        return true;
    }

    new_capacity = s_history_cache_capacity;
    if (new_capacity == 0U) {
        new_capacity = HISTORY_CACHE_GROW_SAMPLES;
    }
    while (new_capacity < needed) {
        new_capacity += HISTORY_CACHE_GROW_SAMPLES;
    }
    if (new_capacity > HISTORY_CACHE_MAX_SAMPLES) {
        new_capacity = HISTORY_CACHE_MAX_SAMPLES;
    }

    bytes = (size_t)new_capacity * sizeof(AppDisplayHistorySample);
    new_samples = heap_caps_realloc(s_history_cache_samples, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (new_samples == NULL) {
        ESP_LOGW(TAG, "History cache allocation failed: %u samples", (unsigned)new_capacity);
        return false;
    }

    s_history_cache_samples = (AppDisplayHistorySample *)new_samples;
    s_history_cache_capacity = new_capacity;
    return true;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayHistoryCacheDropOldest(uint32_t drop_count)
{
    if (drop_count == 0U || s_history_cache_count == 0U || s_history_cache_samples == NULL) {
        return;
    }

    if (drop_count >= s_history_cache_count) {
        s_history_cache_count = 0;
        return;
    }

    memmove(&s_history_cache_samples[0],
            &s_history_cache_samples[drop_count],
            (size_t)(s_history_cache_count - drop_count) * sizeof(AppDisplayHistorySample));
    s_history_cache_count -= drop_count;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayHistoryCacheAppend(const AppDisplayHistorySample *sample)
{
    if (sample == NULL) {
        return false;
    }

    if (s_history_cache_count >= HISTORY_CACHE_MAX_SAMPLES) {
        AppDisplayHistoryCacheDropOldest(HISTORY_CACHE_GROW_SAMPLES);
    }

    if (!AppDisplayHistoryCacheEnsureCapacity(s_history_cache_count + 1U)) {
        return false;
    }

    s_history_cache_samples[s_history_cache_count] = *sample;
    s_history_cache_count++;
    return true;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayHistoryCacheUpsertLatest(const AppDisplayHistorySample *sample)
{
    int64_t sample_bucket;
    int64_t last_bucket;

    if (!s_history_cache_loaded || sample == NULL || !AppDisplayTimeIsValid(sample->ts)) {
        return;
    }

    sample_bucket = (int64_t)(sample->ts / (time_t)HISTORY_SAMPLE_SEC);
    if (s_history_cache_count > 0U) {
        AppDisplayHistorySample *last = &s_history_cache_samples[s_history_cache_count - 1U];
        last_bucket = (int64_t)(last->ts / (time_t)HISTORY_SAMPLE_SEC);
        if (sample_bucket == last_bucket) {
            *last = *sample;
            return;
        }
        if (sample_bucket < last_bucket) {
            return;
        }
    }

    (void)AppDisplayHistoryCacheAppend(sample);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static const char *AppDisplayHistoryCsvPath(void)
{
    return HISTORY_CSV_PATH;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayLogHeapBrief(const char *phase)
{
    ESP_LOGI(TAG,
             "%s: internal free=%u largest=%u min=%u psram free=%u largest=%u",
             phase != NULL ? phase : "heap",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayHistoryRebuildCacheFromCsv(void)
{
    FILE *f;
    const char *csv_path = AppDisplayHistoryCsvPath();
    char line[128];
    AppDisplayHistorySample sample;
    AppDisplayHistorySample bucket_sample = {0};
    int64_t bucket_id = -1;
    uint32_t parsed_count = 0;

    s_history_cache_count = 0;
    s_history_cache_loaded = false;

    f = fopen(csv_path, "r");
    if (f == NULL) {
        ESP_LOGW(TAG, "History CSV open failed: %s", csv_path);
        return false;
    }

    while (fgets(line, sizeof(line), f) != NULL) {
        int64_t sample_bucket;

        if (!AppDisplayParseHistoryCsvLine(line, &sample)) {
            continue;
        }

        sample_bucket = (int64_t)(sample.ts / (time_t)HISTORY_SAMPLE_SEC);
        if (bucket_id < 0) {
            bucket_id = sample_bucket;
            bucket_sample = sample;
            continue;
        }

        if (sample_bucket == bucket_id) {
            bucket_sample = sample;
            continue;
        }

        if (sample_bucket > bucket_id) {
            if (!AppDisplayHistoryCacheAppend(&bucket_sample)) {
                fclose(f);
                return false;
            }
            parsed_count++;
            bucket_id = sample_bucket;
            bucket_sample = sample;
        }
    }

    if (bucket_id >= 0) {
        if (!AppDisplayHistoryCacheAppend(&bucket_sample)) {
            fclose(f);
            return false;
        }
        parsed_count++;
    }

    fclose(f);
    s_history_cache_loaded = true;
    ESP_LOGI(TAG,
             "History cache loaded: retained=%u/%u samples, parsed=%u from %s",
             (unsigned)s_history_cache_count,
             (unsigned)HISTORY_CACHE_MAX_SAMPLES,
             (unsigned)parsed_count,
             csv_path);
    return true;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static uint16_t AppDisplayHistoryReadCacheWindow(AppDisplayHistorySample *samples,
                                                 uint16_t *wr,
                                                 time_t window_end_ts)
{
    time_t window_start_ts;
    uint32_t lo = 0;
    uint32_t hi = s_history_cache_count;
    uint16_t count = 0;

    if (samples == NULL || wr == NULL || !s_history_cache_loaded || !AppDisplayTimeIsValid(window_end_ts)) {
        return 0;
    }

    *wr = 0;
    window_start_ts = window_end_ts - (time_t)HISTORY_WINDOW_SEC;

    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) / 2U);
        if (s_history_cache_samples[mid].ts < window_start_ts) {
            lo = mid + 1U;
        } else {
            hi = mid;
        }
    }

    for (uint32_t i = lo; i < s_history_cache_count; i++) {
        if (s_history_cache_samples[i].ts >= window_end_ts) {
            break;
        }

        AppDisplayHistoryLoadPushSample(samples, &count, wr, &s_history_cache_samples[i]);
    }

    return count;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static uint16_t AppDisplayHistoryReadCacheLatest(AppDisplayHistorySample *samples, uint16_t *wr)
{
    uint32_t start;
    uint16_t count = 0;

    if (samples == NULL || wr == NULL || !s_history_cache_loaded || s_history_cache_count == 0U) {
        return 0;
    }

    *wr = 0;
    start = s_history_cache_count > HISTORY_POINTS ? s_history_cache_count - HISTORY_POINTS : 0U;
    for (uint32_t i = start; i < s_history_cache_count; i++) {
        AppDisplayHistoryLoadPushSample(samples, &count, wr, &s_history_cache_samples[i]);
    }

    return count;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static uint32_t AppDisplayHistoryCacheLowerBound(time_t ts)
{
    uint32_t lo = 0;
    uint32_t hi = s_history_cache_count;

    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) / 2U);
        if (s_history_cache_samples[mid].ts < ts) {
            lo = mid + 1U;
        } else {
            hi = mid;
        }
    }

    return lo;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static time_t AppDisplayHistoryLatestWindowEnd(void)
{
    if (!s_history_cache_loaded || s_history_cache_count == 0U) {
        return 0;
    }

    return s_history_cache_samples[s_history_cache_count - 1U].ts + (time_t)1;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayHistoryLoadWindowEnding(AppDisplayHistorySample *samples,
                                              uint16_t *count,
                                              uint16_t *wr,
                                              time_t window_end_ts)
{
    if (count == NULL || wr == NULL || !AppDisplayTimeIsValid(window_end_ts)) {
        return false;
    }

    *count = AppDisplayHistoryReadCacheWindow(samples, wr, window_end_ts);
    return *count > 0U;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayHistoryFindOlderWindow(time_t current_window_end_ts, time_t *window_end_ts)
{
    time_t window_start_ts;
    uint32_t first_after_start;
    uint32_t previous_idx;

    if (window_end_ts == NULL ||
        !s_history_cache_loaded ||
        s_history_cache_count == 0U ||
        !AppDisplayTimeIsValid(current_window_end_ts)) {
        return false;
    }

    window_start_ts = current_window_end_ts - (time_t)HISTORY_WINDOW_SEC;
    first_after_start = AppDisplayHistoryCacheLowerBound(window_start_ts);
    if (first_after_start == 0U) {
        return false;
    }

    previous_idx = first_after_start - 1U;
    *window_end_ts = s_history_cache_samples[previous_idx].ts + (time_t)1;
    return AppDisplayTimeIsValid(*window_end_ts);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayHistoryFindNewerWindow(time_t current_window_end_ts, time_t *window_end_ts)
{
    uint32_t next_idx;

    if (window_end_ts == NULL ||
        !s_history_cache_loaded ||
        s_history_cache_count == 0U ||
        !AppDisplayTimeIsValid(current_window_end_ts)) {
        return false;
    }

    next_idx = AppDisplayHistoryCacheLowerBound(current_window_end_ts);
    if (next_idx >= s_history_cache_count) {
        return false;
    }

    *window_end_ts = s_history_cache_samples[next_idx].ts + (time_t)HISTORY_WINDOW_SEC;
    return AppDisplayTimeIsValid(*window_end_ts);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static uint16_t AppDisplayHistoryReadCsv(AppDisplayHistorySample *samples, uint16_t *wr)
{
    FILE *f;
    const char *csv_path = AppDisplayHistoryCsvPath();
    char line[128];
    AppDisplayHistorySample sample;
    AppDisplayHistorySample bucket_sample = {0};
    int64_t bucket_id = -1;
    uint16_t count = 0;

    if (samples == NULL || wr == NULL) {
        return 0;
    }

    *wr = 0;
    f = fopen(csv_path, "r");
    if (f == NULL) {
        ESP_LOGW(TAG, "History CSV open failed: %s", csv_path);
        return 0;
    }

    while (fgets(line, sizeof(line), f) != NULL) {
        int64_t sample_bucket;

        if (!AppDisplayParseHistoryCsvLine(line, &sample)) {
            continue;
        }

        sample_bucket = (int64_t)(sample.ts / (time_t)HISTORY_SAMPLE_SEC);
        if (bucket_id < 0) {
            bucket_id = sample_bucket;
            bucket_sample = sample;
            continue;
        }

        if (sample_bucket == bucket_id) {
            bucket_sample = sample;
            continue;
        }

        if (sample_bucket > bucket_id) {
            AppDisplayHistoryLoadPushSample(samples, &count, wr, &bucket_sample);
            bucket_id = sample_bucket;
            bucket_sample = sample;
        }
    }

    if (bucket_id >= 0) {
        AppDisplayHistoryLoadPushSample(samples, &count, wr, &bucket_sample);
    }

    fclose(f);
    return count;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayHistoryReloadCurrentWindowLocked(void)
{
    time_t window_end_ts;
    uint16_t count;
    uint16_t wr;

    if (!s_history_cache_loaded) {
        return;
    }

    window_end_ts = s_history_window_end_ts;
    if (!AppDisplayTimeIsValid(window_end_ts) ||
        !AppDisplayHistoryLoadWindowEnding(s_history_load_samples, &count, &wr, window_end_ts)) {
        window_end_ts = AppDisplayHistoryLatestWindowEnd();
        if (!AppDisplayHistoryLoadWindowEnding(s_history_load_samples, &count, &wr, window_end_ts)) {
            return;
        }
    }

    s_history_window_end_ts = window_end_ts;
    AppDisplayHistoryApplyLoadedLocked(s_history_load_samples, count, wr);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayHistoryApplyLoadedLocked(const AppDisplayHistorySample *samples,
                                               uint16_t count,
                                               uint16_t wr)
{
    uint16_t oldest;

    AppDisplayClearHistoryStateLocked();
    if (samples == NULL || count == 0) {
        return;
    }

    oldest = count < HISTORY_POINTS ? 0U : wr;
    for (uint16_t i = 0; i < count; i++) {
        const AppDisplayHistorySample *sample = &samples[(oldest + i) % HISTORY_POINTS];

        AppDisplayStoreHistorySampleAt(sample->ts, sample->temp_x10, sample->rh_x10, sample->co2_ppm);
        s_history_last_sample_ts = sample->ts;
    }

    AppDisplayRedrawHistoryChartsLocked();

    AppDisplayUpdateHistoryStatsLabelsLocked();
    AppDisplayUpdateHistoryWindowLabelLocked();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayHistoryLoadTaskRunOnce(void)
{
    uint32_t waited_ms = 0;
    uint16_t count;
    uint16_t wr;
    time_t now_ts;
    time_t window_end_ts = 0;

    AppDisplayLogHeapBrief("history load task start");

    while (!AppSdCardIsMounted() && waited_ms < HISTORY_LOAD_WAIT_MS) {
        vTaskDelay(pdMS_TO_TICKS(HISTORY_LOAD_POLL_MS));
        waited_ms += HISTORY_LOAD_POLL_MS;
    }

    if (!AppSdCardIsMounted()) {
        ESP_LOGW(TAG, "History load skipped, SD card not mounted");
        return;
    }

    if (AppDisplayHistoryRebuildCacheFromCsv()) {
        AppDisplayLogHeapBrief("history cache rebuilt");
        now_ts = time(NULL);
        if (AppDisplayTimeIsValid(now_ts) &&
            AppDisplayHistoryLoadWindowEnding(s_history_load_samples, &count, &wr, now_ts)) {
            window_end_ts = now_ts;
        } else {
            window_end_ts = AppDisplayHistoryLatestWindowEnd();
            if (AppDisplayHistoryLoadWindowEnding(s_history_load_samples, &count, &wr, window_end_ts)) {
                ESP_LOGI(TAG, "History latest CSV window selected, latest data older than current time");
            } else {
                window_end_ts = 0;
            }
        }

        if (window_end_ts == 0) {
            count = AppDisplayHistoryReadCacheLatest(s_history_load_samples, &wr);
        }
    } else {
        count = AppDisplayHistoryReadCsv(s_history_load_samples, &wr);
    }
    if (count == 0) {
        ESP_LOGW(TAG, "No history samples loaded from SD");
        return;
    }

    if (bsp_display_lock(1000)) {
        if (window_end_ts != 0) {
            s_history_window_end_ts = window_end_ts;
        }
        AppDisplayHistoryApplyLoadedLocked(s_history_load_samples, count, wr);
        s_history_loaded_from_sd = true;
        bsp_display_unlock();
    } else {
        ESP_LOGW(TAG, "History load apply skipped, display lock timeout");
        return;
    }

    ESP_LOGI(TAG, "Loaded %u history samples from %s", (unsigned)count, AppDisplayHistoryCsvPath());
    AppDisplayLogHeapBrief("history load task done");
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayHistoryLoadTask(void *arg)
{
    bool run_again;

    (void)arg;

    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        do {
            taskENTER_CRITICAL(&s_history_load_lock);
            s_history_reload_pending = false;
            taskEXIT_CRITICAL(&s_history_load_lock);

            AppDisplayHistoryLoadTaskRunOnce();

            taskENTER_CRITICAL(&s_history_load_lock);
            run_again = s_history_reload_pending;
            if (!run_again) {
                s_history_load_started = false;
            }
            taskEXIT_CRITICAL(&s_history_load_lock);
        } while (run_again);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static int32_t AppDisplayClampI32(int32_t value, int32_t min, int32_t max)
{
    if (value < min) {
        return min;
    }

    if (value > max) {
        return max;
    }

    return value;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayGetHistorySampleByX(int32_t x, int32_t width, AppDisplayHistorySample *sample)
{
    uint32_t chart_idx;
    uint32_t blank_points;
    uint32_t visual_idx;
    uint32_t oldest_idx;
    uint32_t real_idx;

    if (sample == NULL || s_history_sample_count == 0 || width <= 1) {
        return false;
    }

    chart_idx = ((uint32_t)x * (HISTORY_POINTS - 1U)) / (uint32_t)(width - 1);

    if (s_history_sample_count < HISTORY_POINTS) {
        blank_points = HISTORY_POINTS - s_history_sample_count;
        if (chart_idx < blank_points) {
            return false;
        }

        visual_idx = chart_idx - blank_points;
        oldest_idx = 0;
    } else {
        visual_idx = chart_idx;
        oldest_idx = s_history_sample_wr;
    }

    real_idx = (oldest_idx + visual_idx) % HISTORY_POINTS;
    *sample = s_history_samples[real_idx];
    return true;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetHistoryCursorLine(lv_obj_t *line, lv_obj_t *chart, lv_point_t *points, int32_t x)
{
    lv_obj_t *container = APP_DISPLAY_HISTORY_OBJ_UNUSED;
    int32_t y;
    int32_t h;

    if (line == NULL || chart == NULL || container == NULL || points == NULL) {
        return;
    }

    y = lv_obj_get_y(chart) - lv_obj_get_y(container);
    h = lv_obj_get_height(chart);

    points[0].x = 0;
    points[0].y = 0;
    points[1].x = 0;
    points[1].y = h;

    lv_line_set_points(line, points, 2);
    lv_obj_set_pos(line, x, y);
    lv_obj_clear_flag(line, LV_OBJ_FLAG_HIDDEN);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayShowHistoryCursorLabels(bool show)
{
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, show);
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, show);
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, show);
    AppDisplayShowObj(APP_DISPLAY_HISTORY_OBJ_UNUSED, show);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayRefreshWeatherPanel(void)
{
    AppDisplayUpdateWeatherPanelLocked();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetWeatherWidgetEnabled(bool enabled)
{
    s_weather_widget_enabled = enabled;

    if (lvgl_port_lock(0)) {
        AppDisplayUpdateWeatherPanelLocked();
        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateHistoryCursorLabels(const AppDisplayHistorySample *sample)
{
    struct tm timeinfo;
    char tm_text[48];
    char value_text[32];

    if (sample == NULL) {
        return;
    }

    if (sample->ts > 0) {
        localtime_r(&sample->ts, &timeinfo);
        if ((timeinfo.tm_year + 1900) >= 2024) {
            snprintf(tm_text, sizeof(tm_text), "Cursor time: %02d.%02d. %04d / %02d:%02d",
                     timeinfo.tm_mday,
                     timeinfo.tm_mon + 1,
                     timeinfo.tm_year + 1900,
                     timeinfo.tm_hour,
                     timeinfo.tm_min);
        } else {
            snprintf(tm_text, sizeof(tm_text), "Cursor time: --.--. ---- / --:--");
        }
    } else {
        snprintf(tm_text, sizeof(tm_text), "Cursor time: --.--. ---- / --:--");
    }

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        lv_label_set_text(APP_DISPLAY_HISTORY_OBJ_UNUSED, tm_text);
    }

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        snprintf(value_text, sizeof(value_text), "%d.%d",
                 sample->temp_x10 / 10,
                 sample->temp_x10 >= 0 ? sample->temp_x10 % 10 : -(sample->temp_x10 % 10));
        lv_label_set_text(APP_DISPLAY_HISTORY_OBJ_UNUSED, value_text);
    }

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        snprintf(value_text, sizeof(value_text), "%d.%d",
                 sample->rh_x10 / 10,
                 sample->rh_x10 >= 0 ? sample->rh_x10 % 10 : -(sample->rh_x10 % 10));
        lv_label_set_text(APP_DISPLAY_HISTORY_OBJ_UNUSED, value_text);
    }

    if (APP_DISPLAY_HISTORY_OBJ_UNUSED != NULL) {
        snprintf(value_text, sizeof(value_text), "%u", sample->co2_ppm);
        lv_label_set_text(APP_DISPLAY_HISTORY_OBJ_UNUSED, value_text);
    }

    AppDisplayShowHistoryCursorLabels(true);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateHistoryCursorFromTouch(void)
{
    lv_obj_t *container = APP_DISPLAY_HISTORY_OBJ_UNUSED;
    lv_indev_t *indev = lv_indev_get_act();
    lv_area_t area;
    lv_point_t point;
    int32_t x;
    int32_t width;
    int32_t cursor_width;
    AppDisplayHistorySample sample;

    if (container == NULL || indev == NULL) {
        return;
    }

    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(container, &area);

    width = lv_obj_get_width(container);
    if (width <= 0) {
        return;
    }

    cursor_width = width - HISTORY_CURSOR_RIGHT_PAD_PX;
    if (cursor_width <= 1) {
        cursor_width = width;
    }

    x = AppDisplayClampI32(point.x - area.x1, 0, cursor_width - 1);

    AppDisplaySetHistoryCursorLine(APP_DISPLAY_HISTORY_OBJ_UNUSED, APP_DISPLAY_HISTORY_OBJ_UNUSED, s_history_cursor_temp_points, x);
    AppDisplaySetHistoryCursorLine(APP_DISPLAY_HISTORY_OBJ_UNUSED, APP_DISPLAY_HISTORY_OBJ_UNUSED, s_history_cursor_rh_points, x);
    AppDisplaySetHistoryCursorLine(APP_DISPLAY_HISTORY_OBJ_UNUSED, APP_DISPLAY_HISTORY_OBJ_UNUSED, s_history_cursor_co2_points, x);

    if (AppDisplayGetHistorySampleByX(x, cursor_width, &sample)) {
        AppDisplayUpdateHistoryCursorLabels(&sample);
    } else {
        AppDisplayShowHistoryCursorLabels(false);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static uint8_t AppDisplayBrightnessPercentToLevel(uint8_t brightness)
{
    brightness = AppDisplayClampBrightness(brightness);

    uint8_t best_level = 0U;
    uint8_t best_diff = 255U;

    for (uint8_t level = 0U; level < (uint8_t)(sizeof(DISPLAY_BRIGHTNESS_LEVEL_TO_PERCENT) / sizeof(DISPLAY_BRIGHTNESS_LEVEL_TO_PERCENT[0])); level++) {
        uint8_t target = DISPLAY_BRIGHTNESS_LEVEL_TO_PERCENT[level];
        uint8_t diff = brightness > target ? (brightness - target) : (target - brightness);

        if (diff < best_diff) {
            best_diff = diff;
            best_level = level;
        }
    }

    return best_level;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static uint8_t AppDisplayBrightnessLevelToPercent(uint8_t level)
{
    uint8_t max_level = (uint8_t)((sizeof(DISPLAY_BRIGHTNESS_LEVEL_TO_PERCENT) / sizeof(DISPLAY_BRIGHTNESS_LEVEL_TO_PERCENT[0])) - 1U);

    if (level > max_level) {
        level = max_level;
    }

    return DISPLAY_BRIGHTNESS_LEVEL_TO_PERCENT[level];
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateBrightnessDayLabel(void)
{
    if (objects.bright_day_inbox != NULL) {
        lv_label_set_text_fmt(objects.bright_day_inbox, "%u",
                              (unsigned)AppDisplayBrightnessPercentToLevel(g_app.display.active_brightness));
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateBrightnessDimLabel(void)
{
    if (objects.bright_day_inbox_1 != NULL) {
        lv_label_set_text_fmt(objects.bright_day_inbox_1, "%u",
                              (unsigned)AppDisplayBrightnessPercentToLevel(g_app.display.dim_brightness));
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateIdleTimeoutLabel(void)
{
    if (objects.bright_day_inbox_2 != NULL) {
        lv_label_set_text_fmt(objects.bright_day_inbox_2, "%u",
                              (unsigned)(g_app.display.idle_timeout_ms / 1000UL));
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateScd41TempOffsetLabel(void)
{
    AppSensorConfig cfg;
    int32_t value_abs;

    if (objects.scd41_t_ofs_inbox == NULL) {
        return;
    }

    if (AppConfigLoadSensor(&cfg) != ESP_OK) {
        AppConfigSensorSetDefaults(&cfg);
    }

    VsVarWrite(VAR_SCD41_TEMP_OFFSET_X10, cfg.scd41_temp_offset_x10);

    value_abs = cfg.scd41_temp_offset_x10 < 0 ? -cfg.scd41_temp_offset_x10 : cfg.scd41_temp_offset_x10;
    lv_label_set_text_fmt(objects.scd41_t_ofs_inbox,
                          "%s%ld.%ld",
                          cfg.scd41_temp_offset_x10 < 0 ? "-" : "",
                          (long)(value_abs / 10),
                          (long)(value_abs % 10));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateSettingsLabels(void)
{
    AppDisplayUpdateBrightnessDayLabel();
    AppDisplayUpdateBrightnessDimLabel();
    AppDisplayUpdateIdleTimeoutLabel();
    AppDisplayUpdateScd41TempOffsetLabel();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayTouchRecoveryOnTick(uint32_t now_ms)
{
    bool do_reset = false;

    portENTER_CRITICAL(&s_touch_recovery_lock);
    if (s_touch_reset_requested &&
        (uint32_t)(now_ms - s_touch_last_reset_attempt_ms) >= TOUCH_RESET_RETRY_MS) {
        s_touch_reset_requested = false;
        s_touch_last_reset_attempt_ms = now_ms;
        do_reset = true;
    }
    portEXIT_CRITICAL(&s_touch_recovery_lock);

    if (!do_reset) {
        return;
    }

    ESP_LOGW(TAG, "Touch I2C recovery reset requested");
    esp_err_t ret = AppDisplayTouchReset();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Touch I2C recovery reset failed: %s", esp_err_to_name(ret));
        portENTER_CRITICAL(&s_touch_recovery_lock);
        s_touch_reset_requested = true;
        portEXIT_CRITICAL(&s_touch_recovery_lock);
    } else {
        portENTER_CRITICAL(&s_touch_recovery_lock);
        s_touch_read_error_count = 0U;
        portEXIT_CRITICAL(&s_touch_recovery_lock);
        g_app.display.dimmed = false;
        g_app.display.target_brightness = g_app.display.active_brightness;
        g_app.display.fade_active = false;
        AppDisplayBrightnessSetHw(g_app.display.active_brightness);
        ESP_LOGI(TAG, "Touch recovery restored display brightness to %u %%",
                 (unsigned)g_app.display.active_brightness);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateMemoryInfoLocked(void)
{
    static char s_last_text[192];
    char text[192];
    uint32_t internal_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t internal_largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t internal_min = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint32_t psram_largest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint32_t psram_min = heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint32_t total_free = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    uint32_t total_largest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);

    if (objects.label_mem_info == NULL) {
        return;
    }

    snprintf(text, sizeof(text),
             "Memory:\n"
             "    total free: %lu, largest: %lu\n"
             "    internal free: %lu, largest: %lu, min: %lu\n"
             "    psram free: %lu, largest: %lu, min: %lu",
             (unsigned long)total_free,
             (unsigned long)total_largest,
             (unsigned long)internal_free,
             (unsigned long)internal_largest,
             (unsigned long)internal_min,
             (unsigned long)psram_free,
             (unsigned long)psram_largest,
             (unsigned long)psram_min);

    if (strcmp(text, s_last_text) != 0) {
        lv_label_set_text(objects.label_mem_info, text);
        strncpy(s_last_text, text, sizeof(s_last_text));
        s_last_text[sizeof(s_last_text) - 1U] = '\0';
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateAuxOutLocked(void)
{
    static char s_last_name[4][APP_NET_AUX_SENSOR_NAME_LEN];
    static bool s_last_state[4];
    static bool s_last_valid[4];
    lv_obj_t *const name_obj[4] = {
        objects.aux_1_out_name,
        objects.aux_2_out_name,
        objects.aux_3_out_name,
        objects.aux_4_out_name,
    };
    lv_obj_t *const quick_name_obj[4] = {
        objects.main_light_quick_but_1__bq_label,
        objects.main_light_quick_but_2__bq_label,
        objects.main_light_quick_but_3__bq_label,
        objects.main_light_quick_but_4__bq_label,
    };
    lv_obj_t *const switch_obj[4] = {
        objects.aux_1_out_switch,
        objects.aux_2_out_switch,
        objects.aux_3_out_switch,
        objects.aux_4_out_switch,
    };
    lv_obj_t *const quick_led_obj[4] = {
        objects.main_light_quick_but_1__bq_led,
        objects.main_light_quick_but_2__bq_led,
        objects.main_light_quick_but_3__bq_led,
        objects.main_light_quick_but_4__bq_led,
    };
    lv_obj_t *const cont_obj[4] = {
        objects.aux_1_out_cont,
        objects.aux_2_out_cont,
        objects.aux_3_out_cont,
        objects.aux_4_out_cont,
    };
    lv_obj_t *const quick_cont_obj[4] = {
        objects.main_light_quick_but_1,
        objects.main_light_quick_but_2,
        objects.main_light_quick_but_3,
        objects.main_light_quick_but_4,
    };

    for (uint8_t i = 0U; i < 4U; i++) {
        bool visible = AppNetGetAuxSwitchOutUiSlotVisible(i);
        bool state = false;
        char name[APP_NET_AUX_SENSOR_NAME_LEN];

        if (cont_obj[i] != NULL) {
            if (visible) {
                lv_obj_clear_flag(cont_obj[i], LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_add_flag(cont_obj[i], LV_OBJ_FLAG_HIDDEN);
            }
        }
        if (quick_cont_obj[i] != NULL) {
            if (visible) {
                lv_obj_clear_flag(quick_cont_obj[i], LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_add_flag(quick_cont_obj[i], LV_OBJ_FLAG_HIDDEN);
            }
        }

        if (!visible) {
            continue;
        }

        if (!AppNetGetAuxSwitchOutForUiSlot(i, &state, name, sizeof(name))) {
            continue;
        }

        if (name_obj[i] != NULL && strcmp(name, s_last_name[i]) != 0) {
            lv_label_set_text(name_obj[i], name);
            snprintf(s_last_name[i], sizeof(s_last_name[i]), "%s", name);
        }
        if (quick_name_obj[i] != NULL && strcmp(lv_label_get_text(quick_name_obj[i]), name) != 0) {
            lv_label_set_text(quick_name_obj[i], name);
        }

        if (switch_obj[i] != NULL && (!s_last_valid[i] || s_last_state[i] != state)) {
            if (state) {
                lv_obj_add_state(switch_obj[i], LV_STATE_CHECKED);
            } else {
                lv_obj_clear_state(switch_obj[i], LV_STATE_CHECKED);
            }
            s_last_state[i] = state;
            s_last_valid[i] = true;
        }
        if (quick_led_obj[i] != NULL) {
            if (state) {
                lv_obj_add_state(quick_led_obj[i], LV_STATE_CHECKED);
            } else {
                lv_obj_clear_state(quick_led_obj[i], LV_STATE_CHECKED);
            }
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayLogViewerEnsureBuffer(void)
{
    size_t capacity = AppNetGetMqttViewerBufferSize();

    if (capacity == 0U) {
        capacity = 4096U;
    }

    if (s_log_viewer_text != NULL && s_log_viewer_text_capacity >= (capacity + 1U)) {
        return true;
    }

    if (s_log_viewer_text != NULL) {
        heap_caps_free(s_log_viewer_text);
        s_log_viewer_text = NULL;
        s_log_viewer_text_capacity = 0U;
    }

    s_log_viewer_text = heap_caps_malloc(capacity + 1U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_log_viewer_text == NULL) {
        s_log_viewer_text = heap_caps_malloc(capacity + 1U, MALLOC_CAP_8BIT);
    }
    if (s_log_viewer_text == NULL) {
        ESP_LOGW(TAG, "Log viewer text buffer alloc failed: %u bytes", (unsigned)(capacity + 1U));
        return false;
    }

    s_log_viewer_text[0] = '\0';
    s_log_viewer_text_capacity = capacity + 1U;
    return true;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayRefreshLogViewerLocked(bool scroll_to_bottom)
{
    size_t copied;

    if (objects.log_viewer_label == NULL) {
        return;
    }

    if (!AppDisplayLogViewerEnsureBuffer()) {
        lv_label_set_text(objects.log_viewer_label, "Log buffer unavailable");
        return;
    }

    copied = AppNetGetMqttViewerText(s_log_viewer_text, s_log_viewer_text_capacity);
    if (copied == 0U) {
        lv_label_set_text(objects.log_viewer_label, "Log is empty");
    } else {
        lv_label_set_long_mode(objects.log_viewer_label, LV_LABEL_LONG_WRAP);
        lv_label_set_recolor(objects.log_viewer_label, true);
        lv_label_set_text(objects.log_viewer_label, s_log_viewer_text);
    }

    if (scroll_to_bottom && objects.log != NULL) {
        lv_obj_scroll_to_y(objects.log, 32767, LV_ANIM_OFF);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayInitTabBarRoller(void)
{
    s_main_tabview = lv_obj_get_child(objects.main, 0);
    s_main_panel_mode = objects.main_panel != NULL;

    if (s_main_tabview == NULL) {
        return;
    }

    s_main_tab_btns = lv_tabview_get_tab_btns(s_main_tabview);

    AppDisplayShowPageInternal(APP_DISPLAY_PAGE_HOME);
    AppDisplaySetTabBarVisible(false);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetMainTabSwipeEnabled(bool enabled)
{
    lv_obj_t *content;

    if (s_main_panel_mode) {
        return;
    }

    if (s_main_tabview == NULL) {
        return;
    }

    content = lv_tabview_get_content(s_main_tabview);
    if (content == NULL) {
        return;
    }

    if (!enabled) {
        if (!s_main_tab_swipe_locked) {
            s_main_tab_content_scrollable_saved = lv_obj_has_flag(content, LV_OBJ_FLAG_SCROLLABLE);
            s_main_tab_swipe_locked = true;
        }

        lv_obj_clear_flag(content, LV_OBJ_FLAG_SCROLLABLE);
        return;
    }

    if (!s_main_tab_swipe_locked) {
        return;
    }

    if (s_main_tab_content_scrollable_saved) {
        lv_obj_add_flag(content, LV_OBJ_FLAG_SCROLLABLE);
    } else {
        lv_obj_clear_flag(content, LV_OBJ_FLAG_SCROLLABLE);
    }
    s_main_tab_swipe_locked = false;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayTabBarOnTick(uint32_t now_ms)
{
    if (s_main_panel_mode) {
        return;
    }

    if (s_tab_bar_show_request) {
        s_tab_bar_show_request = false;

        if (lvgl_port_lock(0)) {
            AppDisplaySetTabBarVisible(true);
            lvgl_port_unlock();
        }
    }

    if (s_tab_bar_visible && s_main_tab_btns != NULL &&
        (uint32_t)(now_ms - s_tab_bar_last_activity_ms) >= TAB_BAR_AUTO_HIDE_MS) {
        if (lvgl_port_lock(0)) {
            AppDisplaySetTabBarVisible(false);
            lvgl_port_unlock();
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayPageRequestOnTick(void)
{
    int32_t request = VsVarGet(VAR_DISP_PAGE_REQUEST);
    AppDisplayPage page;

    if (request < 0) {
        return;
    }

    if (!AppDisplayPageFromIndex(request, &page)) {
        ESP_LOGW(TAG, "Ignored VSV page request: %ld", (long)request);
        VsVarWrite(VAR_DISP_PAGE_REQUEST, -1);
        return;
    }

    if (!lvgl_port_lock(0)) {
        return;
    }

    AppDisplayShowPageInternal(page);
    lvgl_port_unlock();
    VsVarWrite(VAR_DISP_PAGE_REQUEST, -1);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayThemeOnTick(void)
{
    int32_t theme = VsVarGet(VAR_UI_THEME);
    const char *theme_name = NULL;

    if (theme == s_ui_theme_last) {
        return;
    }

    s_ui_theme_last = theme;

    switch (theme) {
    case UI_THEME_RESERVED:
        return;
    case UI_THEME_LIGHT:
        theme_name = "Light";
        break;
    case UI_THEME_DARK:
        theme_name = "Dark";
        break;
    default:
        ESP_LOGW(TAG, "Ignored unknown UI_Theme value: %ld", (long)theme);
        return;
    }

    if (lvgl_port_lock(0)) {
        eez_flow_set_theme(theme_name);
        lvgl_port_unlock();
        ESP_LOGI(TAG, "UI theme changed to %s (%ld)", theme_name, (long)theme);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayTabReturnOnTick(uint32_t now_ms)
{
    int32_t screen_id = eez_flow_get_current_screen();

    if (screen_id != SCREEN_ID_MAIN && screen_id != SCREEN_ID_MAIN_LIGHT) {
        if (g_app.display.tab_return_timeout_ms == 0U) {
            return;
        }

        if (g_app.display.tab_last_activity_ms == 0U) {
            g_app.display.tab_last_activity_ms = now_ms;
            return;
        }

        if ((int32_t)(now_ms - s_tabview_open_guard_until_ms) < 0) {
            g_app.display.tab_last_activity_ms = now_ms;
            return;
        }

        if ((uint32_t)(now_ms - g_app.display.tab_last_activity_ms) >= g_app.display.tab_return_timeout_ms) {
            if (lvgl_port_lock(0)) {
                now_ms = AppDisplayNowMs();
                if ((int32_t)(now_ms - s_tabview_open_guard_until_ms) < 0) {
                    g_app.display.tab_last_activity_ms = now_ms;
                } else {
                    g_app.display.return_reason = DISP_RETURN_REASON_AUTO_PAGE;
                    ESP_LOGW(TAG,
                             "Auto return to Main from screen=%ld elapsed=%lu timeout=%lu guard_left=%lu",
                             (long)eez_flow_get_current_screen(),
                             (unsigned long)(now_ms - g_app.display.tab_last_activity_ms),
                             (unsigned long)g_app.display.tab_return_timeout_ms,
                             (unsigned long)AppDisplayMsLeft(now_ms, s_tabview_open_guard_until_ms));
                    AppDisplayShowPageInternal(APP_DISPLAY_PAGE_HOME);
                }
                lvgl_port_unlock();
            }
        }
        return;
    }

    if (screen_id == SCREEN_ID_MAIN_LIGHT) {
        g_app.display.tab_last_activity_ms = now_ms;
        return;
    }

    if (s_main_panel_mode) {
        if (!s_tabview_page_visible || g_app.display.tab_return_timeout_ms == 0U) {
            return;
        }

        if (g_app.display.tab_last_activity_ms == 0U) {
            g_app.display.tab_last_activity_ms = now_ms;
            return;
        }

        if ((int32_t)(now_ms - s_tabview_open_guard_until_ms) < 0) {
            g_app.display.tab_last_activity_ms = now_ms;
            return;
        }

        if ((uint32_t)(now_ms - g_app.display.tab_last_activity_ms) >= g_app.display.tab_return_timeout_ms) {
            if (lvgl_port_lock(0)) {
                now_ms = AppDisplayNowMs();
                if ((int32_t)(now_ms - s_tabview_open_guard_until_ms) < 0) {
                    g_app.display.tab_last_activity_ms = now_ms;
                } else {
                    g_app.display.return_reason = DISP_RETURN_REASON_AUTO_PAGE;
                    ESP_LOGW(TAG,
                             "Auto return to Main panel elapsed=%lu timeout=%lu guard_left=%lu",
                             (unsigned long)(now_ms - g_app.display.tab_last_activity_ms),
                             (unsigned long)g_app.display.tab_return_timeout_ms,
                             (unsigned long)AppDisplayMsLeft(now_ms, s_tabview_open_guard_until_ms));
                    AppDisplayShowPageInternal(APP_DISPLAY_PAGE_HOME);
                }
                lvgl_port_unlock();
            }
        }
        return;
    }

    if (s_main_tabview == NULL || g_app.display.tab_return_timeout_ms == 0U) {
        return;
    }

    uint16_t tab = lv_tabview_get_tab_act(s_main_tabview);
    if (tab == 0U) {
        g_app.display.tab_last_activity_ms = now_ms;
        return;
    }

    if (g_app.display.tab_last_activity_ms == 0U) {
        g_app.display.tab_last_activity_ms = now_ms;
        return;
    }

    if ((uint32_t)(now_ms - g_app.display.tab_last_activity_ms) >= g_app.display.tab_return_timeout_ms) {
        if (lvgl_port_lock(0)) {
            g_app.display.return_reason = DISP_RETURN_REASON_AUTO_TAB;
            ESP_LOGW(TAG,
                     "Auto return to Main tab elapsed=%lu timeout=%lu",
                     (unsigned long)(now_ms - g_app.display.tab_last_activity_ms),
                     (unsigned long)g_app.display.tab_return_timeout_ms);
            lv_tabview_set_act(s_main_tabview, 0, LV_ANIM_OFF);
            AppDisplaySetTabBarVisible(false);
            g_app.display.tab_last_activity_ms = now_ms;
            lvgl_port_unlock();
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayBrightnessSetHw(uint8_t brightness)
{
    bsp_display_brightness_set(brightness);
    g_app.display.current_brightness = brightness;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayBrightnessStartFade(uint8_t target, uint32_t now_ms, uint32_t duration_ms)
{
    target = AppDisplayClampBrightness(target);
    g_app.display.target_brightness = target;
    g_app.display.fade_duration_ms = duration_ms;

    if (g_app.display.current_brightness == target) {
        g_app.display.fade_active = false;
        return;
    }

    g_app.display.fade_start_brightness = g_app.display.current_brightness;
    g_app.display.fade_target_brightness = target;
    g_app.display.fade_start_ms = now_ms;
    g_app.display.fade_active = true;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayBrightnessUpdateFade(uint32_t now_ms)
{
    if (g_app.display.fade_active) {
        uint32_t elapsed_ms = now_ms - g_app.display.fade_start_ms;
        uint32_t fade_ms = g_app.display.fade_duration_ms;

        if (fade_ms == 0 || elapsed_ms >= fade_ms) {
            AppDisplayBrightnessSetHw(g_app.display.fade_target_brightness);
            g_app.display.fade_active = false;
        } else {
            int32_t start = g_app.display.fade_start_brightness;
            int32_t target = g_app.display.fade_target_brightness;
            int32_t value = start + ((target - start) * (int32_t)elapsed_ms) / (int32_t)fade_ms;
            uint8_t brightness = AppDisplayClampBrightness(value);

            if (brightness != g_app.display.current_brightness) {
                AppDisplayBrightnessSetHw(brightness);
            }
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayBrightnessRunFadeBlocking(void)
{
    while (g_app.display.fade_active) {
        AppDisplayBrightnessUpdateFade(AppDisplayNowMs());
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayBrightnessOnTick(void)
{
    if (!s_brightness_runtime_ready) {
        return;
    }

    uint32_t now_ms = AppDisplayNowMs();
    AppDisplayTouchRecoveryOnTick(now_ms);
    AppDisplayPageRequestOnTick();
    AppDisplayThemeOnTick();
    AppDisplayTabBarOnTick(now_ms);
    AppDisplayTabReturnOnTick(now_ms);
    AppDisplayMainEdgeMenuOnTick(now_ms);
    AppDisplayMainLeftEdgeMenuOnTick(now_ms);
    AppDisplayMainLightTopMenuOnTick(now_ms);

    if ((uint32_t)(now_ms - g_app.display.config_sync_ms) >= 1000UL) {
        g_app.display.config_sync_ms = now_ms;
        bool config_changed = AppStateDisplaySyncConfigFromVarStore();

        if (config_changed) {
            AppAlarmClockSetTouchBeepEnabled(g_app.display.touch_beep_enabled != 0U);
            AppUiConfig cfg = {
                .display_brightness_active = g_app.display.active_brightness,
                .display_brightness_dim = g_app.display.dim_brightness,
                .display_idle_timeout_ms = g_app.display.idle_timeout_ms,
                .touch_beep_enabled = g_app.display.touch_beep_enabled,
                .language = AppConfigGetLanguage(),
            };
            (void)AppConfigRequestSaveUi(&cfg);

            uint8_t target = g_app.display.dimmed ? g_app.display.dim_brightness : g_app.display.active_brightness;
            AppDisplayBrightnessStartFade(target, now_ms, g_app.display.fade_ms);
        }
    }

    g_app.display.idle_ms = now_ms - g_app.display.last_touch_ms;
    if ((int32_t)(now_ms - s_touch_activity_guard_until_ms) < 0) {
        g_app.display.idle_ms = 0U;
    }

    if (!g_app.display.dimmed && g_app.display.idle_timeout_ms > 0 &&
        (int32_t)(now_ms - s_touch_activity_guard_until_ms) >= 0 &&
        g_app.display.idle_ms >= g_app.display.idle_timeout_ms) {
        g_app.display.dimmed = true;
        ESP_LOGI(TAG,
                 "Display idle, dimming to %u %% (idle=%lu ms, timeout=%lu ms)",
                 g_app.display.dim_brightness,
                 (unsigned long)g_app.display.idle_ms,
                 (unsigned long)g_app.display.idle_timeout_ms);
        AppDisplayBrightnessStartFade(g_app.display.dim_brightness, now_ms, g_app.display.fade_ms);
        if (lvgl_port_lock(0)) {
            AppDisplayMainAuxPanelsSetWakeSubduedLocked(true);
            lvgl_port_unlock();
        }
        AppDisplayCloseAlarmClockPanelOnIdle();
    }

    AppDisplayBrightnessUpdateFade(now_ms);

    if ((uint32_t)(now_ms - g_app.display.status_publish_ms) >= 250UL) {
        g_app.display.status_publish_ms = now_ms;
        AppOtaPollRequestVar();
        AppDisplayUpdateReturnDebugState(now_ms);
        AppStateDisplayWriteStatusToVarStore();
        if (lvgl_port_lock(0)) {
            AppDisplayUpdateWeatherPanelLocked();
            AppDisplayUpdateFwInfoLocked();
            AppDisplayUpdateAuxOutLocked();
            AppDisplayUpdateMainLightThermoLocked();
            if (eez_flow_get_current_screen() == SCREEN_ID_SYSTEM &&
                (uint32_t)(now_ms - s_mem_info_last_update_ms) >= MEM_INFO_UPDATE_MS) {
                s_mem_info_last_update_ms = now_ms;
                AppDisplayUpdateMemoryInfoLocked();
            }
            if (eez_flow_get_current_screen() == SCREEN_ID_LOG &&
                (uint32_t)(now_ms - s_log_viewer_last_update_ms) >= LOG_VIEWER_UPDATE_MS) {
                s_log_viewer_last_update_ms = now_ms;
                AppDisplayRefreshLogViewerLocked(false);
            }
            lvgl_port_unlock();
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
esp_err_t AppDisplayTouchReset(void)
{
    AppAlarmClockBuzzerSuppress(250U);
    return bsp_display_touch_reset();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayWeatherDemoStart(void)
{
    s_weather_demo_idx = 0U;
    s_weather_demo_last_ms = AppDisplayNowMs() - WEATHER_DEMO_STEP_MS;
    s_weather_demo_active = true;
    ESP_LOGI(TAG, "Weather icon demo started");
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayWeatherDemoStop(void)
{
    s_weather_demo_active = false;
    ESP_LOGI(TAG, "Weather icon demo stopped");
}

////////////////////////////////////////////////////////////////////////////////////////////////////
esp_err_t AppDisplaySetBackgroundImageFromSd(const char *name, uint8_t opacity)
{
    char sd_path[128];
    esp_err_t ret = ESP_OK;

    if (name == NULL || strcmp(name, "off") == 0) {
        if (lvgl_port_lock(100)) {
            AppDisplayDeleteBackgroundImageLocked();
            lvgl_port_unlock();
        }
        ESP_LOGI(TAG, "Background image hidden");
        return ESP_OK;
    }

    if (!AppSdCardIsMounted()) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!AppDisplayImageNameIsSafe(name)) {
        return ESP_ERR_INVALID_ARG;
    }

    snprintf(sd_path, sizeof(sd_path), DISPLAY_BG_SD_DIR "/%s", name);
    struct stat st;
    if (stat(sd_path, &st) != 0 || !S_ISREG(st.st_mode)) {
        return ESP_ERR_NOT_FOUND;
    }

    snprintf(s_background_img_src, sizeof(s_background_img_src), DISPLAY_BG_LVGL_DIR "/%s", name);

    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }

    ret = AppDisplayDecodeBackgroundImageLocked(s_background_img_src);
    if (ret != ESP_OK) {
        lvgl_port_unlock();
        return ret;
    }

    AppDisplayApplyBackgroundImageLocked(&s_background_img_dsc, opacity);
    lvgl_port_unlock();

    ESP_LOGI(TAG, "Background image set: %s opa=%u", s_background_img_src, (unsigned)opacity);
    return ret;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
#if APP_ENABLE_FLASH_BACKGROUND
static void AppDisplayLoadDefaultBackgroundImageTask(void *arg)
{
    (void)arg;

    vTaskDelay(pdMS_TO_TICKS(DISPLAY_BG_DEFAULT_START_DELAY_MS));

    if (lvgl_port_lock(100)) {
        AppDisplayApplyBackgroundImageLocked(&img_bg_pic, 0U);
        lvgl_port_unlock();
        ESP_LOGI(TAG, "Default flash background set: %s", DISPLAY_BG_DEFAULT_FILE);
        AppDisplayFadeBackgroundOpacity(DISPLAY_BG_DEFAULT_OPACITY);
    } else {
        ESP_LOGW(TAG, "Default flash background lock timeout");
    }

    s_background_default_load_started = false;
    vTaskDelete(NULL);
}
#endif

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayLoadDefaultBackgroundImageStart(void)
{
#if !APP_ENABLE_FLASH_BACKGROUND
    ESP_LOGI(TAG, "Default flash background disabled");
    return;
#else
    if (s_background_default_load_started) {
        return;
    }

    s_background_default_load_started = true;

    BaseType_t ret = xTaskCreatePinnedToCore(AppDisplayLoadDefaultBackgroundImageTask,
                                             "bg_load",
                                             DISPLAY_BG_LOAD_STACK_WORDS,
                                             NULL,
                                             tskIDLE_PRIORITY + 1,
                                             NULL,
                                             CORE_0);
    if (ret != pdPASS) {
        s_background_default_load_started = false;
        ESP_LOGW(TAG, "Default background loader task create failed");
    }
#endif
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayTouchPoint(uint16_t x, uint16_t y, bool pressed)
{
    uint32_t now_ms = AppDisplayNowMs();
    int16_t dx;
    int16_t dy;
    bool first_press;
    bool touch_in_main_aux_panels;
    int32_t screen_id;

    portENTER_CRITICAL(&s_touch_recovery_lock);
    s_touch_read_error_count = 0U;
    portEXIT_CRITICAL(&s_touch_recovery_lock);

    if (!pressed) {
        s_touch_pressed_prev = false;
        s_tab_bar_tracking = false;
        s_main_edge_menu_tracking = false;
        s_main_left_edge_menu_tracking = false;
        s_main_light_top_menu_tracking = false;
        s_page_home_swipe_tracking = false;
        s_thermo_edit_swipe_tracking = false;
        return;
    }

    first_press = !s_touch_pressed_prev;
    touch_in_main_aux_panels = first_press && AppDisplayPointInMainAuxPanelsLocked(x, y);

    if (first_press) {
        if (s_main_aux_wake_touch_pending) {
            s_main_aux_wake_touch_pending = false;
            AppDisplayMainAuxPanelsSetWakeSubduedLocked(!touch_in_main_aux_panels);
        } else if (touch_in_main_aux_panels) {
            AppDisplayMainAuxPanelsSetWakeSubduedLocked(false);
        }
    }

    AppDisplayRegisterTouchActivity(now_ms);
    if (first_press) {
        s_touch_pressed_prev = true;
        AppAlarmClockTouchBeepRequest();
    }

    screen_id = eez_flow_get_current_screen();
    if (screen_id == SCREEN_ID_MAIN_LIGHT) {
        if (!s_main_light_top_menu_tracking) {
            if (first_press && (int16_t)y <= MAIN_LIGHT_TOP_MENU_EDGE_Y_PX) {
                s_main_light_top_menu_tracking = true;
                s_main_light_top_menu_start_x = (int16_t)x;
                s_main_light_top_menu_start_y = (int16_t)y;
            }
            return;
        }

        dx = (int16_t)x - s_main_light_top_menu_start_x;
        if (dx < 0) {
            dx = -dx;
        }
        dy = (int16_t)y - s_main_light_top_menu_start_y;

        if (dy >= (MAIN_LIGHT_TOP_MENU_SHOW_Y_PX - MAIN_LIGHT_TOP_MENU_EDGE_Y_PX) &&
            (int16_t)y >= MAIN_LIGHT_TOP_MENU_SHOW_Y_PX &&
            dy >= (dx + MAIN_LIGHT_TOP_MENU_DOMINANCE_PX)) {
            AppDisplayMainLightTopMenuSetTarget(true, now_ms);
            s_main_light_top_menu_tracking = false;
            ESP_LOGI(TAG, "MainLight top menu opened by swipe: dx=%d dy=%d", (int)dx, (int)dy);
            return;
        }

        if (dy < 0) {
            s_main_light_top_menu_tracking = false;
        }
        return;
    }

    if (screen_id != SCREEN_ID_MAIN) {
        if (!s_page_home_swipe_tracking) {
            if ((int16_t)y >= PAGE_HOME_SWIPE_START_Y_PX) {
                s_page_home_swipe_tracking = true;
                s_page_home_swipe_start_x = (int16_t)x;
                s_page_home_swipe_start_y = (int16_t)y;
                s_page_home_swipe_start_ms = now_ms;
            }
            return;
        }

        dx = (int16_t)x - s_page_home_swipe_start_x;
        if (dx < 0) {
            dx = -dx;
        }
        dy = s_page_home_swipe_start_y - (int16_t)y;

        if (dy >= (PAGE_HOME_SWIPE_START_Y_PX - PAGE_HOME_SWIPE_END_Y_PX) &&
            (int16_t)y <= PAGE_HOME_SWIPE_END_Y_PX &&
            dy >= (dx + PAGE_HOME_SWIPE_DOMINANCE_PX) &&
            (uint32_t)(now_ms - s_page_home_swipe_start_ms) <= PAGE_HOME_FAST_SWIPE_TIME_MS) {
            s_page_home_swipe_tracking = false;
            g_app.display.return_reason = DISP_RETURN_REASON_BOTTOM_SWIPE;
            ESP_LOGW(TAG,
                     "Bottom swipe return to MainLight: dx=%d dy=%d dt=%lu",
                     (int)dx,
                     (int)dy,
                     (unsigned long)(now_ms - s_page_home_swipe_start_ms));
            AppDisplayShowPageInternal(APP_DISPLAY_PAGE_HOME);
            return;
        }

        if ((uint32_t)(now_ms - s_page_home_swipe_start_ms) > PAGE_HOME_FAST_SWIPE_TIME_MS) {
            s_page_home_swipe_tracking = false;
        }
        return;
    }

    if (AppUiThermoIsEditing()) {
        if (!s_thermo_edit_swipe_tracking) {
            if (first_press && (int16_t)y >= THERMO_EDIT_SWIPE_START_Y_PX) {
                s_thermo_edit_swipe_tracking = true;
                s_thermo_edit_swipe_start_x = (int16_t)x;
                s_thermo_edit_swipe_start_y = (int16_t)y;
                s_thermo_edit_swipe_start_ms = now_ms;
            }
            return;
        }

        dx = (int16_t)x - s_thermo_edit_swipe_start_x;
        if (dx < 0) {
            dx = -dx;
        }
        dy = s_thermo_edit_swipe_start_y - (int16_t)y;

        if (dy >= (THERMO_EDIT_SWIPE_START_Y_PX - THERMO_EDIT_SWIPE_END_Y_PX) &&
            (int16_t)y <= THERMO_EDIT_SWIPE_END_Y_PX &&
            dy >= (dx + THERMO_EDIT_SWIPE_DOMINANCE_PX) &&
            (uint32_t)(now_ms - s_thermo_edit_swipe_start_ms) <= THERMO_EDIT_FAST_SWIPE_TIME_MS) {
            s_thermo_edit_swipe_tracking = false;
            ESP_LOGI(TAG,
                     "Thermo edit finish by bottom swipe: dx=%d dy=%d dt=%lu",
                     (int)dx,
                     (int)dy,
                     (unsigned long)(now_ms - s_thermo_edit_swipe_start_ms));
            AppUiThermoFinishEditNow();
            return;
        }

        if ((uint32_t)(now_ms - s_thermo_edit_swipe_start_ms) > THERMO_EDIT_FAST_SWIPE_TIME_MS) {
            s_thermo_edit_swipe_tracking = false;
        }
        return;
    }

    if (s_main_panel_mode && !s_tabview_page_visible &&
        (objects.main_r_menu_panel != NULL || objects.main_l_menu_panel != NULL)) {
        if (!s_main_edge_menu_tracking && !s_main_left_edge_menu_tracking) {
            if ((int16_t)x >= (MAIN_EDGE_MENU_SCREEN_W_PX - MAIN_EDGE_MENU_EDGE_PX)) {
                s_main_edge_menu_tracking = true;
                s_main_edge_menu_start_x = (int16_t)x;
                s_main_edge_menu_start_y = (int16_t)y;
            } else if ((int16_t)x <= MAIN_EDGE_MENU_EDGE_PX) {
                s_main_left_edge_menu_tracking = true;
                s_main_left_edge_menu_start_x = (int16_t)x;
                s_main_left_edge_menu_start_y = (int16_t)y;
            }
        } else if (s_main_edge_menu_tracking) {
            dx = (int16_t)x - s_main_edge_menu_start_x;
            dy = (int16_t)y - s_main_edge_menu_start_y;
            if (dy < 0) {
                dy = -dy;
            }

            if (dx <= -MAIN_EDGE_MENU_SWIPE_PX &&
                (-dx) >= (dy + MAIN_EDGE_MENU_SWIPE_DOMINANCE_PX)) {
                AppDisplayMainEdgeMenuSetTarget(true, now_ms);
                s_main_edge_menu_tracking = false;
            }
        } else if (s_main_left_edge_menu_tracking) {
            dx = (int16_t)x - s_main_left_edge_menu_start_x;
            dy = (int16_t)y - s_main_left_edge_menu_start_y;
            if (dy < 0) {
                dy = -dy;
            }

            if (dx >= MAIN_EDGE_MENU_SWIPE_PX &&
                dx >= (dy + MAIN_EDGE_MENU_SWIPE_DOMINANCE_PX)) {
                AppDisplayMainLeftEdgeMenuSetTarget(true, now_ms);
                s_main_left_edge_menu_tracking = false;
            }
        }
        return;
    }

    if (s_main_panel_mode) {
        return;
    }

    if (s_tab_bar_visible) {
        s_tab_bar_last_activity_ms = now_ms;
        return;
    }

    if (!s_tab_bar_tracking) {
        if (y <= TAB_BAR_PULL_EDGE_PX) {
            s_tab_bar_tracking = true;
            s_tab_bar_pull_start_y = (int16_t)y;
        }
        return;
    }

    if (((int16_t)y - s_tab_bar_pull_start_y) >= TAB_BAR_PULL_SHOW_PX) {
        s_tab_bar_show_request = true;
        s_tab_bar_tracking = false;
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayTouchActivity(void)
{
    AppDisplayRegisterTouchActivity(AppDisplayNowMs());
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayTouchReadError(esp_err_t err)
{
    uint32_t error_count;

    s_touch_pressed_prev = false;
    s_tab_bar_tracking = false;
    s_main_edge_menu_tracking = false;
    s_main_left_edge_menu_tracking = false;
    s_page_home_swipe_tracking = false;
    s_thermo_edit_swipe_tracking = false;
    AppAlarmClockTouchBeepCancel();

    portENTER_CRITICAL(&s_touch_recovery_lock);
    if (s_touch_read_error_count < UINT32_MAX) {
        s_touch_read_error_count++;
    }
    error_count = s_touch_read_error_count;
    if (error_count >= TOUCH_READ_ERROR_RESET_THRESHOLD) {
        s_touch_reset_requested = true;
    }
    portEXIT_CRITICAL(&s_touch_recovery_lock);

    if (error_count == TOUCH_READ_ERROR_RESET_THRESHOLD ||
        (error_count > TOUCH_READ_ERROR_RESET_THRESHOLD && (error_count % 50U) == 0U)) {
        ESP_LOGW(TAG,
                 "Touch read failed %lu times, err=%s",
                 (unsigned long)error_count,
                 esp_err_to_name(err));
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayShowObj(lv_obj_t *obj, bool show)
{
    if (obj == NULL) {
        return;
    }

    if (show) {
        lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetupMainSliderLocked(lv_obj_t *slider)
{
    if (slider == NULL) {
        return;
    }

    lv_obj_clear_flag(slider, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0x003d5c), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0xa1a1a1), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0xbfad4b), LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_move_foreground(slider);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetupMainLightQuickButtonLocked(lv_obj_t *root, lv_obj_t *container, lv_obj_t *led, lv_obj_t *label)
{
    if (root != NULL) {
        lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
    }
    if (container != NULL) {
        lv_obj_add_flag(container, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
    }
    if (led != NULL) {
        lv_obj_add_flag(led, LV_OBJ_FLAG_EVENT_BUBBLE);
    }
    if (label != NULL) {
        lv_obj_add_flag(label, LV_OBJ_FLAG_EVENT_BUBBLE);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetupMainLightQuickButtonsLocked(void)
{
    AppDisplaySetupMainLightQuickButtonLocked(objects.main_light_quick_but_1,
                                              objects.main_light_quick_but_1__bq_container,
                                              objects.main_light_quick_but_1__bq_led,
                                              objects.main_light_quick_but_1__bq_label);
    AppDisplaySetupMainLightQuickButtonLocked(objects.main_light_quick_but_2,
                                              objects.main_light_quick_but_2__bq_container,
                                              objects.main_light_quick_but_2__bq_led,
                                              objects.main_light_quick_but_2__bq_label);
    AppDisplaySetupMainLightQuickButtonLocked(objects.main_light_quick_but_3,
                                              objects.main_light_quick_but_3__bq_container,
                                              objects.main_light_quick_but_3__bq_led,
                                              objects.main_light_quick_but_3__bq_label);
    AppDisplaySetupMainLightQuickButtonLocked(objects.main_light_quick_but_4,
                                              objects.main_light_quick_but_4__bq_container,
                                              objects.main_light_quick_but_4__bq_led,
                                              objects.main_light_quick_but_4__bq_label);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetThermostatIcon(bool enabled, bool heating)
{
    AppDisplayShowObj(objects.termo_icon_heat_off, enabled && !heating);
    AppDisplayShowObj(objects.termo_icon_heat_on, enabled && heating);
    AppDisplayShowObj(objects.termo_icon_off, !enabled);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayApplyThermostatState(bool enabled, bool heating)
{
    if (AppUiThermoIsEditing()) {
        AppDisplaySetThermostatIcon(enabled, heating);
        return;
    }

    AppDisplayShowObj(objects.thermo_edit, false);
    AppDisplayShowObj(objects.thermo_view, true);
    AppDisplayShowObj(objects.temp_temp_box, enabled);
    AppDisplayShowObj(objects.temp_set, true);
    AppDisplayShowObj(objects.thermo_set_unit_lbl, enabled);
    AppDisplayShowObj(objects.temp_set_origin, false);
    AppDisplayShowObj(objects.temp_set_bar, false);
    AppDisplayShowObj(objects.temp_set_cont_event, enabled);
    if (enabled && objects.temp_set_cont_event != NULL) {
        lv_obj_move_foreground(objects.temp_set_cont_event);
    }

    if (objects.temp_set_bar != NULL) {
        lv_bar_set_value(objects.temp_set_bar, 0, LV_ANIM_OFF);
    }

    AppDisplaySetThermostatIcon(enabled, heating);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayInit(void)
{
     // init dimming params displej
    AppStateInit();
    bsp_display_start();
    bsp_display_lock(0);
    bsp_display_rotate(NULL, LV_DISP_ROT_NONE);
    AppDisplayBrightnessSetHw(0);
    
    // user UI start
    ui_init();  
    s_weather_widget_enabled = AppConfigGetWeatherWidgetEnabled();
    AppDisplaySetupMainLightQuickButtonsLocked();
    // upravy UI mimo EEZ
    lv_arc_set_range(objects.arc_temp, get_var_temp_arc_min(), get_var_temp_arc_max());
    lv_arc_set_value(objects.arc_temp, get_var_tem_arc_set());
    lv_obj_set_style_arc_color(objects.arc_temp, lv_color_hex(THERMO_ARC_BG_COLOR), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_opa(objects.arc_temp, THERMO_ARC_BG_OPA, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_color(objects.arc_temp, lv_color_hex(THERMO_ARC_MAIN_COLOR), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_opa(objects.arc_temp, THERMO_ARC_MAIN_OPA, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(objects.arc_temp, lv_color_hex(THERMO_ARC_MAIN_COLOR), LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_label_set_text_fmt(objects.temp_set, "%d.%d", get_var_tem_arc_set() / 10, get_var_tem_arc_set() % 10);
    lv_label_set_text_fmt(objects.thermo_set_edit, "%d.%d", get_var_tem_arc_set() / 10, get_var_tem_arc_set() % 10);
    AppDisplayShowObj(objects.thermo_edit, false);
    AppDisplayShowObj(objects.thermo_view, true);
    lv_obj_add_flag(objects.temp_set_origin, LV_OBJ_FLAG_HIDDEN);
    lv_bar_set_value(objects.temp_set_bar, 0, LV_ANIM_OFF);
    lv_obj_add_flag(objects.temp_set_bar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(objects.temp_set_cont_event, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(objects.temp_set_cont_event);
    AppDisplayShowObj(objects.set_wifi_conf_modal_window, false);
    AppDisplayShowObj(objects.fw_update_running_modal, false);
    AppDisplayShowObj(objects.wifi_conf_active_modal_window_cont, false);
    if (objects.setwifi_lbl != NULL) {
        lv_label_set_text(objects.setwifi_lbl, "Are you sure to restart device \nin WiFi AP config mode ?\n(use browser at 192.168.4.1)");
    }
    if (objects.wifi_config_mode_lbl != NULL) {
        lv_label_set_text(objects.wifi_config_mode_lbl, "Device in WiFi AP config mode \n(IP 192.168.4.1)");
    }
    if (objects.fw_update_running_label != NULL) {
        lv_label_set_text(objects.fw_update_running_label, "Firmware update running\nPlease wait, device will restart");
    }
    AppDisplaySetWifiRssiIcon(WIFI_RSSI_OFF);
    AppDisplayShowObj(objects.sdc_present, false);
    AppDisplayShowObj(objects.cont_weather, false);
    AppDisplayShowObj(objects.temp_aux_l_container, true);
    AppDisplayShowObj(objects.temp_aux_r_container, true);
    AppDisplayShowObj(objects.power_green_on, true);
    AppDisplayShowObj(objects.window_open_icon, true);
    AppDisplayShowObj(objects.slider1_l, true);
    AppDisplayShowObj(objects.slider1_r, true);
    AppDisplaySetupMainSliderLocked(objects.slider1_l);
    AppDisplaySetupMainSliderLocked(objects.slider1_r);
    s_main_aux_panels_wake_subdued = false;
    s_main_aux_wake_touch_pending = false;
    if (objects.label_time != NULL) {
        lv_obj_add_flag(objects.label_time, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(objects.label_time, LV_OBJ_FLAG_SCROLLABLE);
    }
    AppDisplayApplyThermostatState(true, false);
    AppUiThermoSetEditLayout(false);
    AppDisplayInitSystemInfoLabels();
    AppDisplayInitTabBarRoller();
    // Grafy jsou v MainLight rezu vypnute, chart objekty zatim neinicializujeme.
    // AppDisplayInitHistoryCharts();
    AppDisplayInitFwUpdateProgressLocked();
    AppDisplayInitConfigCarouselLocked();
    AppDisplayMainEdgeMenuInitLocked();
    AppDisplayMainLightTopMenuInitLocked();
    AppDisplayUpdateSettingsLabels();
    g_app.display.last_touch_ms = AppDisplayNowMs();
    g_app.display.tab_last_activity_ms = g_app.display.last_touch_ms;
    g_app.display.config_sync_ms = g_app.display.last_touch_ms;
    g_app.display.status_publish_ms = g_app.display.last_touch_ms;
    s_brightness_runtime_ready = false;

    bsp_display_unlock();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetSetupPortalMode(bool enabled)
{
    bsp_display_lock(0);
    AppDisplayShowObj(objects.wifi_conf_active_modal_window_cont, enabled);
    if (enabled && objects.wifi_conf_active_modal_window_cont != NULL) {
        lv_obj_move_foreground(objects.wifi_conf_active_modal_window_cont);
        AppDisplaySetTabBarVisible(false);
    }
    bsp_display_unlock();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayApplyStartupBrightness(uint8_t active_brightness, uint8_t dim_brightness, uint32_t idle_timeout_ms)
{
    active_brightness = AppDisplayClampBrightness(active_brightness);
    dim_brightness = AppDisplayClampBrightness(dim_brightness);
    idle_timeout_ms = AppDisplayClampIdleTimeoutMs(idle_timeout_ms);

    uint32_t now_ms = AppDisplayNowMs();

    s_brightness_runtime_ready = false;

    AppStateDisplayWriteActiveBrightness(active_brightness);
    AppStateDisplayWriteDimBrightness(dim_brightness);
    AppStateDisplayWriteIdleTimeoutMs(idle_timeout_ms);

    g_app.display.dimmed = false;
    g_app.display.idle_ms = 0;
    g_app.display.last_touch_ms = now_ms;
    g_app.display.tab_last_activity_ms = now_ms;
    g_app.display.config_sync_ms = now_ms;
    g_app.display.status_publish_ms = now_ms;
    s_tab_bar_last_activity_ms = now_ms;

    if (lvgl_port_lock(100)) {
        AppDisplayUpdateSettingsLabels();
        lvgl_port_unlock();
    }

    AppDisplayBrightnessSetHw(0);
    g_app.display.fade_active = false;
    g_app.display.target_brightness = active_brightness;

    s_brightness_runtime_ready = true;
    ESP_LOGI(TAG, "Display startup brightness: active=%u %% dim=%u %% idle=%lu ms",
             (unsigned)active_brightness, (unsigned)dim_brightness, (unsigned long)idle_timeout_ms);
    AppDisplayBrightnessStartFade(active_brightness, AppDisplayNowMs(), g_app.display.fade_ms);
    AppDisplayBrightnessRunFadeBlocking();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetActiveBrightnessFromUi(uint8_t brightness)
{
    brightness = AppDisplayClampBrightness(brightness);

    AppStateDisplayWriteActiveBrightness(brightness);
    AppDisplayUpdateSettingsLabels();
    g_app.display.dimmed = false;
    AppDisplayBrightnessStartFade(brightness, AppDisplayNowMs(), g_app.display.fade_wake_ms);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetActiveBrightness(uint8_t brightness)
{
    brightness = AppDisplayClampBrightness(brightness);

    if (lvgl_port_lock(100)) {
        AppStateDisplayWriteActiveBrightness(brightness);
        AppDisplayUpdateSettingsLabels();
        g_app.display.dimmed = false;
        lvgl_port_unlock();
    }

    AppDisplayBrightnessStartFade(brightness, AppDisplayNowMs(), g_app.display.fade_ms);
    AppDisplayBrightnessRunFadeBlocking();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetDimBrightnessFromUi(uint8_t brightness)
{
    brightness = AppDisplayClampBrightness(brightness);

    AppStateDisplayWriteDimBrightness(brightness);
    AppDisplayUpdateSettingsLabels();

    if (g_app.display.dimmed) {
        AppDisplayBrightnessStartFade(brightness, AppDisplayNowMs(), g_app.display.fade_wake_ms);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetDimBrightness(uint8_t brightness)
{
    if (lvgl_port_lock(100)) {
        AppDisplaySetDimBrightnessFromUi(brightness);
        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetIdleTimeoutMsFromUi(uint32_t idle_timeout_ms)
{
    idle_timeout_ms = AppDisplayClampIdleTimeoutMs(idle_timeout_ms);

    AppStateDisplayWriteIdleTimeoutMs(idle_timeout_ms);
    AppDisplayUpdateSettingsLabels();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetIdleTimeoutMs(uint32_t idle_timeout_ms)
{
    if (lvgl_port_lock(100)) {
        AppDisplaySetIdleTimeoutMsFromUi(idle_timeout_ms);
        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static const char *AppDisplayWeekdayName(AppLanguage language, int wday)
{
    static const char *const cs[] = { "neděle", "pondělí", "úterý", "středa", "čtvrtek", "pátek", "sobota" };
    static const char *const en[] = { "sunday", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday" };

    if (wday < 0 || wday > 6) {
        return "-";
    }

    return language == APP_LANGUAGE_EN ? en[wday] : cs[wday];
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static const char *AppDisplayMonthName(AppLanguage language, int month)
{
    static const char *const cs[] = {
        "ledna", "února", "března", "dubna", "května", "června",
        "července", "srpna", "září", "října", "listopadu", "prosince"
    };
    static const char *const en[] = {
        "january", "february", "march", "april", "may", "june",
        "july", "august", "september", "october", "november", "december"
    };

    if (month < 0 || month > 11) {
        return "-";
    }

    return language == APP_LANGUAGE_EN ? en[month] : cs[month];
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static bool AppDisplayGetLocalTime(struct tm *timeinfo)
{
    time_t now;

    if (timeinfo == NULL) {
        return false;
    }

    time(&now);
    localtime_r(&now, timeinfo);
    return (timeinfo->tm_year + 1900) >= 2024;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateMainLightDateLocked(void)
{
    struct tm timeinfo;
    char date_text[48];
    AppLanguage language = AppTextGetLanguage();

    if (!AppDisplayGetLocalTime(&timeinfo)) {
        if (objects.mlday_day_label != NULL) {
            lv_label_set_text(objects.mlday_day_label, "-");
        }
        if (objects.mlday_date_label != NULL) {
            lv_label_set_text(objects.mlday_date_label, "-");
        }
        return;
    }

    if (objects.mlday_day_label != NULL) {
        lv_label_set_text(objects.mlday_day_label, AppDisplayWeekdayName(language, timeinfo.tm_wday));
    }

    if (objects.mlday_date_label != NULL) {
        snprintf(date_text, sizeof(date_text), "%d. %s %04d",
                 timeinfo.tm_mday,
                 AppDisplayMonthName(language, timeinfo.tm_mon),
                 timeinfo.tm_year + 1900);
        lv_label_set_text(objects.mlday_date_label, date_text);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplaySetTempX10Label(lv_obj_t *obj, int32_t value_x10)
{
    int32_t value_abs;
    char text[16];

    if (obj == NULL) {
        return;
    }

    value_abs = value_x10 < 0 ? -value_x10 : value_x10;
    snprintf(text, sizeof(text), "%s%ld.%ld",
             value_x10 < 0 ? "-" : "",
             (long)(value_abs / 10),
             (long)(value_abs % 10));
    lv_label_set_text(obj, text);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayUpdateMainLightThermoLocked(void)
{
    if (objects.mlday_thermo_box_name != NULL) {
        lv_label_set_text(objects.mlday_thermo_box_name, s_main_light_thermostat_name);
    }

    if (s_main_light_actual_temp_valid) {
        AppDisplaySetTempX10Label(objects.mlday_thermo_box_act_temp, s_main_light_actual_temp_x10);
    } else if (objects.mlday_thermo_box_act_temp != NULL) {
        lv_label_set_text(objects.mlday_thermo_box_act_temp, "-");
    }

    AppDisplaySetTempX10Label(objects.mlday_thermo_box_set_temp, get_var_tem_arc_set());
}
////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetStatus(const char *time_text, const char *rssi_text, int8_t rssi)
{
    if (bsp_display_lock(100)) {
        if (objects.label_time != NULL) {
            lv_label_set_text(objects.label_time, time_text != NULL ? time_text : "-:-");
        }
        if (objects.mlday_time_label != NULL) {
            lv_label_set_text(objects.mlday_time_label, time_text != NULL ? time_text : "-:-");
        }
        AppDisplayUpdateMainLightDateLocked();
        if (objects.label_rssi != NULL) {
            lv_label_set_text(objects.label_rssi, rssi_text != NULL ? rssi_text : "");
        }
        AppDisplaySetWifiRssiIcon(rssi);
        bsp_display_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetSystemInfo(const char *sd_text, bool sd_mounted, const char *mqtt_text)
{
    if (bsp_display_lock(100)) {
        AppDisplayShowObj(objects.sdc_present, sd_mounted);

        if (objects.label_sdc != NULL && sd_text != NULL) {
            lv_label_set_text(objects.label_sdc, sd_text);
        }
        if (objects.label_mqtt != NULL && mqtt_text != NULL) {
            lv_label_set_text(objects.label_mqtt, mqtt_text);
        }
        bsp_display_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetWeatherLocation(const char *location_text)
{
    if (location_text == NULL) {
        return;
    }

    snprintf(s_weather_location_text, sizeof(s_weather_location_text), "%s", location_text);
    if (bsp_display_lock(100)) {
        if (objects.weather_location != NULL) {
            lv_label_set_text(objects.weather_location, s_weather_location_text);
        }
        bsp_display_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetAlarmClockPanel(bool show)
{
    if (lvgl_port_lock(100)) {
        AppDisplayApplyAlarmClockPanel(show);
        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
static void AppDisplayInitFwUpdateProgressLocked(void)
{
    if (objects.fw_update_window_inside == NULL || s_fw_update_progress_bar != NULL) {
        return;
    }

    if (objects.fw_update_running_label != NULL) {
        lv_obj_set_pos(objects.fw_update_running_label, 31, 34);
        lv_obj_set_width(objects.fw_update_running_label, 238);
        lv_label_set_long_mode(objects.fw_update_running_label, LV_LABEL_LONG_WRAP);
        lv_label_set_text(objects.fw_update_running_label, "Firmware update running\nPlease wait, device will restart");
    }

    s_fw_update_progress_bar = objects.fw_update_progress_bar;
    if (s_fw_update_progress_bar == NULL) {
        s_fw_update_progress_bar = lv_bar_create(objects.fw_update_window_inside);
        lv_obj_set_pos(s_fw_update_progress_bar, 30, 108);
        lv_obj_set_size(s_fw_update_progress_bar, 240, 14);
        lv_bar_set_range(s_fw_update_progress_bar, 0, 100);
        lv_bar_set_value(s_fw_update_progress_bar, 0, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(s_fw_update_progress_bar, lv_color_hex(0x202020), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(s_fw_update_progress_bar, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(s_fw_update_progress_bar, lv_color_hex(0x00a2ff), LV_PART_INDICATOR | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(s_fw_update_progress_bar, 255, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    }

    s_fw_update_progress_label = objects.fw_update_progress_label;
    if (s_fw_update_progress_label == NULL) {
        s_fw_update_progress_label = lv_label_create(objects.fw_update_window_inside);
        lv_obj_set_pos(s_fw_update_progress_label, 30, 130);
        lv_obj_set_width(s_fw_update_progress_label, 240);
        lv_obj_set_style_text_align(s_fw_update_progress_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(s_fw_update_progress_label, lv_color_hex(0xd0d0d0), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_label_set_text_static(s_fw_update_progress_label, "Starting...");
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayHistoryLoadFromSdStart(void)
{
    ESP_LOGI(TAG, "History SD load disabled");
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayHistoryReloadFromSdStart(void)
{
    ESP_LOGI(TAG, "History SD reload disabled");
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayHistoryShiftWindow(int32_t day_delta)
{
    (void)day_delta;
    ESP_LOGI(TAG, "History window shift disabled");
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetSensor(float temperature_c, float humidity_rh, uint16_t co2_ppm)
{
    char txt[32];

    if (lvgl_port_lock(100)) {
        snprintf(txt, sizeof(txt), "%.1f", temperature_c);
        lv_label_set_text(objects.temp_act, txt);
        lv_label_set_text(objects.temp_small_act, txt);
        snprintf(txt, sizeof(txt), "%.1f", humidity_rh);
        lv_label_set_text(objects.rh_act, txt);
        snprintf(txt, sizeof(txt), "%u", co2_ppm);
        lv_label_set_text(objects.co2_act, txt);
        s_main_light_actual_temp_valid = true;
        s_main_light_actual_temp_x10 = AppDisplayTempToX10(temperature_c);
        AppDisplayUpdateMainLightThermoLocked();
        // Grafy jsou vypnute, sample uz neukladame do RAM/SD historie.
        // AppDisplayAddHistorySample(temperature_c, humidity_rh, co2_ppm);
        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetSensorEnvironment(float temperature_c, float humidity_rh)
{
    char txt[32];

    if (lvgl_port_lock(100)) {
        snprintf(txt, sizeof(txt), "%.1f", temperature_c);
        lv_label_set_text(objects.temp_act, txt);
        lv_label_set_text(objects.temp_small_act, txt);
        snprintf(txt, sizeof(txt), "%.1f", humidity_rh);
        lv_label_set_text(objects.rh_act, txt);
        s_main_light_actual_temp_valid = true;
        s_main_light_actual_temp_x10 = AppDisplayTempToX10(temperature_c);
        AppDisplayUpdateMainLightThermoLocked();
        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayHistoryCursorTouch(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_get_act();
    lv_point_t point;
    int32_t dx;
    int32_t dy;

    if (indev == NULL) {
        return;
    }

    if (code == LV_EVENT_PRESSED) {
        lv_indev_get_point(indev, &s_history_cursor_press_point);
        s_history_cursor_press_ms = lv_tick_get();
        s_history_cursor_tracking = true;
        s_history_cursor_active = true;
        s_history_cursor_swipe_done = false;
        AppDisplayUpdateHistoryCursorFromTouch();
        return;
    }

    if (code == LV_EVENT_PRESSING && s_history_cursor_tracking) {
        lv_indev_get_point(indev, &point);
        dx = (int32_t)point.x - (int32_t)s_history_cursor_press_point.x;
        dy = (int32_t)point.y - (int32_t)s_history_cursor_press_point.y;

        if (dx < 0) {
            dx = -dx;
        }

        if (dy < 0) {
            dy = -dy;
        }

        if (!s_history_cursor_swipe_done &&
            dy >= HISTORY_TAB_SWIPE_PX &&
            dy >= (dx + HISTORY_TAB_SWIPE_DOMINANCE_PX) &&
            point.y > s_history_cursor_press_point.y &&
            lv_tick_elaps(s_history_cursor_press_ms) <= HISTORY_FAST_SWIPE_TIME_MS) {
            s_history_cursor_swipe_done = true;
            s_history_cursor_tracking = false;
            s_history_cursor_active = false;
            s_tab_bar_show_request = true;
            return;
        }

        AppDisplayUpdateHistoryCursorFromTouch();
        return;
    }

    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (code == LV_EVENT_RELEASED && s_history_cursor_tracking && !s_history_cursor_swipe_done) {
            AppDisplayUpdateHistoryCursorFromTouch();
        }

        s_history_cursor_tracking = false;
        s_history_cursor_active = false;
        s_history_cursor_swipe_done = false;
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetThermostatState(bool enabled, bool heating)
{
    if (lvgl_port_lock(100)) {
        AppDisplayApplyThermostatState(enabled, heating);
        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetThermostatInfo(const char *text)
{
    if (text == NULL) {
        return;
    }

    if (lvgl_port_lock(100)) {
        if (objects.label_thermo_info != NULL) {
            lv_label_set_text(objects.label_thermo_info, text);
        }
        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplaySetThermostatName(const char *text)
{
    if (text == NULL || text[0] == '\0') {
        text = APP_CONFIG_DEVICE_NAME_DEFAULT;
    }

    snprintf(s_main_light_thermostat_name, sizeof(s_main_light_thermostat_name), "%s", text);

    if (lvgl_port_lock(100)) {
        AppDisplayUpdateMainLightThermoLocked();
        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void AppDisplayToggleLed1(void)
{
    s_led1_state = !s_led1_state;

    if (lvgl_port_lock(10)) {
        if (s_led1_state) {
            lv_obj_clear_flag(objects.led1, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(objects.led1, LV_OBJ_FLAG_HIDDEN);
        }

        lvgl_port_unlock();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void action_but_change_brightness(lv_event_t *e)
{
    uint8_t brightness_value = AppDisplayClampBrightness((int)lv_event_get_user_data(e));

    printf("Nastavuji jas na hodnotu z User Data: %d\n", brightness_value);

    AppDisplaySetActiveBrightnessFromUi(brightness_value);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
uint8_t AppDisplayGetActiveBrightnessLevel(void)
{
    return AppDisplayBrightnessPercentToLevel(g_app.display.active_brightness);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
uint8_t AppDisplayGetDimBrightnessLevel(void)
{
    return AppDisplayBrightnessPercentToLevel(g_app.display.dim_brightness);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
uint8_t AppDisplayBrightnessLevelToActivePercent(uint8_t level)
{
    return AppDisplayBrightnessLevelToPercent(level);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
uint32_t AppDisplayGetIdleTimeoutSeconds(void)
{
    return g_app.display.idle_timeout_ms / 1000UL;
}
