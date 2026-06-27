# ESP32-S3 Touch LCD 4 - LCD/LVGL setup used in this project

This folder is a small extract from the `MESP602_LCD4_framework` project. It
shows how this firmware initializes the Waveshare ESP32-S3 Touch LCD 4 board
with an ST7701 RGB LCD panel, GT911 touch controller, PSRAM frame buffer and
LVGL.

This is not a standalone buildable project. It is meant as a reference package.

## Folder contents

- `bsp/esp32_s3_touch_lcd_4.c`
  Main BSP implementation. It contains I2C setup, IO expander setup, LCD init,
  touch init and LVGL port/display registration.

- `bsp/esp32_s3_touch_lcd_4.h`
  Board pinout for the RGB LCD bus, ST7701 3-wire SPI init bus, touch reset,
  I2C pins, display rotation and display buffer macros.

- `bsp/display.h`
  LCD resolution, color format and RGB interface width.

- `bsp/Kconfig`
  BSP menuconfig options, especially:
  - `CONFIG_BSP_LCD_RGB_BOUNCE_BUFFER_HEIGHT`
  - `CONFIG_BSP_LCD_RGB_BUFFER_NUMS`
  - `CONFIG_BSP_DISPLAY_LVGL_BUF_HEIGHT`
  - avoid-tearing / full-refresh / direct-mode options

- `app/app_display.c`
  Application-side display usage. The most relevant function is
  `AppDisplayInit()`, where the firmware calls `bsp_display_start()`, takes the
  LVGL lock and initializes the UI.

- `app/lvgl_heap.h`
  Custom LVGL allocator. LVGL allocations prefer PSRAM and fall back to internal
  RAM if needed.

- `config/sdkconfig_lcd_lvgl_excerpt.txt`
  A shortened extract of the current `sdkconfig` containing the LCD, LVGL and
  PSRAM related options.

- `config/sdkconfig.full`
  Full current project `sdkconfig`.

- `lvgl_port_refs/*`
  Reference headers from `esp_lvgl_port`, showing the config structures used by
  the BSP (`lvgl_port_display_cfg_t`, `lvgl_port_display_rgb_cfg_t`, touch
  config, etc.).

## Current key values

LCD:

```c
#define BSP_LCD_H_RES              (480)
#define BSP_LCD_V_RES              (480)
#define BSP_RGB_DATA_WIDTH          (16)
#define BSP_LCD_BITS_PER_PIXEL      (16)   // frame buffer / LVGL RGB565
#define BSP_LCD_BIT_PER_PIXEL       (18)   // ST7701 panel config
#define BSP_LCD_PIXEL_CLOCK_HZ      (16 * 1000 * 1000)
```

The RGB timing in `esp32_s3_touch_lcd_4.c` is based on:

```c
.timings = ST7701_480_480_PANEL_60HZ_RGB_TIMING()
```

and the resolution is then explicitly set to:

```c
rgb_config.timings.h_res = BSP_LCD_H_RES;
rgb_config.timings.v_res = BSP_LCD_V_RES;
```

RGB panel frame buffer / bounce buffer setup:

```c
.flags.fb_in_psram = 1,
.num_fbs = CONFIG_BSP_LCD_RGB_BUFFER_NUMS,
.bounce_buffer_size_px = BSP_LCD_DRAW_BUFF_SIZE,
```

Current `sdkconfig` values:

```text
CONFIG_BSP_LCD_RGB_BOUNCE_BUFFER_HEIGHT=20
CONFIG_BSP_LCD_RGB_BUFFER_NUMS=1
CONFIG_BSP_DISPLAY_LVGL_BUF_HEIGHT=100
```

The bounce buffer size macro is:

```c
#define BSP_LCD_DRAW_BUFF_SIZE (BSP_LCD_H_RES * CONFIG_BSP_LCD_RGB_BOUNCE_BUFFER_HEIGHT)
```

So the current RGB bounce buffer is `480 * 20` pixels.

LVGL display buffer:

```c
buffer_size = BSP_LCD_H_RES * LVGL_BUFFER_HEIGHT;
```

With the current `CONFIG_BSP_DISPLAY_LVGL_BUF_HEIGHT=100`, this is
`480 * 100` pixels.

LVGL port setup:

```c
lvgl_port_init(&cfg->lvgl_port_cfg);
lvgl_port_add_disp_rgb(&disp_cfg, &rgb_cfg);
lvgl_port_add_touch(&touch_cfg);
```

Current LVGL buffer flags in this BSP:

```c
.buff_dma = false,
.buff_spiram = false,
```

The RGB panel frame buffer itself is placed in PSRAM via:

```c
.flags.fb_in_psram = 1
```

## LVGL heap / PSRAM usage

LVGL uses a custom allocator from `app/lvgl_heap.h`:

```c
heap_caps_malloc_prefer(size,
                        2,
                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
```

This means normal LVGL heap allocations prefer PSRAM, but can fall back to
internal RAM.

Relevant current sdkconfig values include:

```text
CONFIG_SPIRAM=y
CONFIG_SPIRAM_MODE_OCT=y
CONFIG_SPIRAM_SPEED_80M=y
CONFIG_SPIRAM_USE_MALLOC=y
CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL=32768
CONFIG_SPIRAM_ALLOW_STACK_EXTERNAL_MEMORY=y
CONFIG_LV_MEM_CUSTOM=y
CONFIG_LV_MEM_CUSTOM_INCLUDE="lvgl_heap.h"
CONFIG_LV_COLOR_DEPTH=16
```

## Rotation

Display rotation is controlled globally by:

```c
#define BSP_LCD_ROTATION_DEG 0
```

Only `0` and `180` degrees are supported. The same setting is applied to both
LCD and touch mapping:

```c
.mirror_x = (BSP_LCD_ROTATION_DEG == 180),
.mirror_y = (BSP_LCD_ROTATION_DEG == 180),
```

## Touch controller

The touch controller is GT911 over I2C. The BSP probes both GT911 addresses:

```c
ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS
ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP
```

I2C speed is configured by:

```text
CONFIG_BSP_I2C_CLK_SPEED_HZ
```

This project also includes a touch-controller reset helper using the IO
expander:

```c
bsp_display_touch_reset()
```

It is used to recover from occasional touch/I2C error states seen on real
hardware.

## Notes

The full project contains more application logic, but the files in this folder
cover the LCD/LVGL path that matters for clock, timing, frame buffers, LVGL
buffers, PSRAM allocation and touch setup.

For a quick check of build-time options, start with:

```text
config/sdkconfig_lcd_lvgl_excerpt.txt
```
