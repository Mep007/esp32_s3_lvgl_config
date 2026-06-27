#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

void AppDisplayInit(void);
void AppDisplaySetStatus(const char *time_text, const char *rssi_text, int8_t rssi);
void AppDisplaySetSystemInfo(const char *sd_text, bool sd_mounted, const char *mqtt_text);
void AppDisplaySetWeatherLocation(const char *location_text);
void AppDisplayRefreshWeatherPanel(void);
void AppDisplaySetWeatherWidgetEnabled(bool enabled);
void AppDisplaySetAlarmClockPanel(bool show);
void AppDisplaySetSensor(float temperature_c, float humidity_rh, uint16_t co2_ppm);
void AppDisplaySetSensorEnvironment(float temperature_c, float humidity_rh);
void AppDisplayHistoryLoadFromSdStart(void);
void AppDisplayHistoryReloadFromSdStart(void);
void AppDisplayHistoryShiftWindow(int32_t day_delta);

typedef enum {
    APP_DISPLAY_PAGE_HOME = 0,
    APP_DISPLAY_PAGE_HISTORY,
    APP_DISPLAY_PAGE_SYSTEM,
    APP_DISPLAY_PAGE_SETTINGS,
    APP_DISPLAY_PAGE_CONFIG,
    APP_DISPLAY_PAGE_LOG,
    APP_DISPLAY_PAGE_AUX_IO,
    APP_DISPLAY_PAGE_MAIN_LIGHT,
} AppDisplayPage;

void AppDisplayShowPage(AppDisplayPage page);
void AppDisplayRequestPageIndex(int32_t index);
void AppDisplayConfigCarouselShift(int32_t delta);
void AppDisplayHoldTabReturn(uint32_t guard_ms);
void AppDisplaySetThermostatState(bool enabled, bool heating);
void AppDisplaySetThermostatInfo(const char *text);
void AppDisplaySetThermostatName(const char *text);
void AppDisplaySetSetupPortalMode(bool enabled);
void AppDisplaySetMainTabSwipeEnabled(bool enabled);
void AppDisplaySetAuxOutPanelVisible(bool visible);
void AppDisplayApplyStartupBrightness(uint8_t active_brightness, uint8_t dim_brightness, uint32_t idle_timeout_ms);
void AppDisplaySetActiveBrightness(uint8_t brightness);
void AppDisplaySetActiveBrightnessFromUi(uint8_t brightness);
void AppDisplaySetDimBrightness(uint8_t brightness);
void AppDisplaySetDimBrightnessFromUi(uint8_t brightness);
void AppDisplaySetIdleTimeoutMs(uint32_t idle_timeout_ms);
void AppDisplaySetIdleTimeoutMsFromUi(uint32_t idle_timeout_ms);
uint8_t AppDisplayGetActiveBrightnessLevel(void);
uint8_t AppDisplayGetDimBrightnessLevel(void);
uint8_t AppDisplayBrightnessLevelToActivePercent(uint8_t level);
uint32_t AppDisplayGetIdleTimeoutSeconds(void);
void AppDisplayToggleLed1(void);
bool AppUiThermoIsEditing(void);
void AppUiThermoSetEditLayout(bool edit);
void AppUiThermoFinishEditNow(void);
void AppDisplayTouchPoint(uint16_t x, uint16_t y, bool pressed);
void AppDisplayTouchActivity(void);
void AppDisplayTouchReadError(esp_err_t err);
void AppDisplayBrightnessOnTick(void);
esp_err_t AppDisplayTouchReset(void);
void AppDisplayWeatherDemoStart(void);
void AppDisplayWeatherDemoStop(void);
esp_err_t AppDisplaySetBackgroundImageFromSd(const char *name, uint8_t opacity);
void AppDisplayLoadDefaultBackgroundImageStart(void);
void AppDisplayHistoryCursorTouch(lv_event_t *e);
void action_but_change_brightness(lv_event_t *e);

#ifdef __cplusplus
}
#endif
