#include "mdl_Screen.h"
#include <stdio.h>
#include <unistd.h>
#include <sys/lock.h>
#include <sys/param.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_err.h"
#include "esp_log.h"
#include "driver/spi_master.h"
#include "lvgl.h"
#include "st7735.h"


static const char *TAG = "mdl_screen";


#define LCD_HOST       SPI2_HOST
#define PIN_NUM_MOSI   23
#define PIN_NUM_MISO   GPIO_NUM_NC
#define PIN_NUM_CLK    18

#define LCD1_PIN_CS    5
#define LCD1_PIN_DC    16
#define LCD1_PIN_RST   17
#define LCD1_PIN_BL    4

// The pixel number in horizontal and vertical
#define EXAMPLE_LCD_H_RES              160
#define EXAMPLE_LCD_V_RES              128

// Bit number used to represent command and parameter
#define EXAMPLE_LCD_CMD_BITS           8
#define EXAMPLE_LCD_PARAM_BITS         8

#define EXAMPLE_LVGL_TICK_PERIOD_MS    10
#define EXAMPLE_LVGL_TASK_STACK_SIZE   (4 * 1024)
#define EXAMPLE_LVGL_TASK_PRIORITY     2
#define EXAMPLE_LVGL_PALETTE_SIZE      8
#define EXAMPLE_LVGL_TASK_MAX_DELAY_MS 500
#define EXAMPLE_LVGL_TASK_MIN_DELAY_MS 1000 / CONFIG_FREERTOS_HZ

// LVGL library is not thread-safe, this example will call LVGL APIs from different tasks, so use a mutex to protect it
static _lock_t lvgl_api_lock;
static lv_display_t *display;

// static bool example_notify_lvgl_flush_ready(esp_lcd_panel_io_handle_t io_panel, esp_lcd_panel_io_event_data_t *edata, void *user_ctx)
// {
//     lv_display_t *disp = (lv_display_t *)user_ctx;
//     lv_display_flush_ready(disp);
//     return false;
// }

static void example_lvgl_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    lcd_st7735_t *lcd = lv_display_get_user_data(disp);
    int x = area->x1;
    int y = area->y1;
    int w = area->x2 - area->x1 + 1;
    int h = area->y2 - area->y1 + 1;

    lcd_st7735_draw_bitmap(lcd, x, y, w, h, (const uint16_t *)px_map);
    // lcd_st7735_fill_screen(lcd, LCD_ST7735_RGB565(255, 0, 255));

    lv_display_flush_ready(disp);
}

static void example_increase_lvgl_tick(void *arg)
{
    /* Tell LVGL how many milliseconds has elapsed */
    lv_tick_inc(EXAMPLE_LVGL_TICK_PERIOD_MS);
}

static void example_lvgl_port_task(void *arg)
{
    ESP_LOGI(TAG, "Starting LVGL task");
    uint32_t time_till_next_ms = 0;
    while (1) {
        _lock_acquire(&lvgl_api_lock);
        time_till_next_ms = lv_timer_handler();
        _lock_release(&lvgl_api_lock);
        // in case of triggering a task watch dog time out
        time_till_next_ms = MAX(time_till_next_ms, EXAMPLE_LVGL_TASK_MIN_DELAY_MS);
        // in case of lvgl display not ready yet
        time_till_next_ms = MIN(time_till_next_ms, EXAMPLE_LVGL_TASK_MAX_DELAY_MS);
        usleep(1000 * time_till_next_ms);
    }
}

void Mdl_Screen_Init(void)
{
    ESP_LOGI(TAG, "Initialize SPI bus");
    spi_bus_config_t buscfg = {
        .mosi_io_num = PIN_NUM_MOSI,
        .miso_io_num = GPIO_NUM_NC,
        .sclk_io_num = PIN_NUM_CLK,
        .quadwp_io_num = GPIO_NUM_NC,
        .quadhd_io_num = GPIO_NUM_NC,
        .max_transfer_sz = 160 * 128 * 2 + 8,
    };

    ESP_ERROR_CHECK(spi_bus_initialize(LCD_HOST, &buscfg, SPI_DMA_CH_AUTO));

    ESP_LOGI(TAG, "Install st7735 panel driver");
    lcd_st7735_config_t lcd1_cfg = {
        .spi_host = LCD_HOST,
        .pin_cs = LCD1_PIN_CS,
        .pin_dc = LCD1_PIN_DC,
        .pin_rst = LCD1_PIN_RST,
        .pin_bl = LCD1_PIN_BL,

        .width = EXAMPLE_LCD_V_RES,
        .height = EXAMPLE_LCD_H_RES,
        .x_offset = 0,
        .y_offset = 0,

        .spi_clock_hz = 40 * 1000 * 1000,
        .color_order = LCD_ST7735_COLOR_ORDER_RGB,
        .invert_color = false,
        .reset_level = 0,
    };

    lcd_st7735_t *lcd1 = NULL;
    ESP_ERROR_CHECK(lcd_st7735_new(&lcd1_cfg, &lcd1));
    // ESP_ERROR_CHECK(lcd_st7735_set_rotation(lcd1, LCD_ST7735_ROTATION_90));

    ESP_LOGI(TAG, "Initialize LVGL");
    lv_init();
    // create a lvgl display
    display = lv_display_create(EXAMPLE_LCD_V_RES, EXAMPLE_LCD_H_RES); //invert variables and add rotation for landscape mode 
    lv_display_set_user_data(display, lcd1);
    // create draw buffer
    void *buf = NULL;
    ESP_LOGI(TAG, "Allocate separate LVGL draw buffers");
    // LVGL reserves 2 x 4 bytes in the buffer, as these are assumed to be used as a palette.
    size_t draw_buffer_sz = EXAMPLE_LCD_H_RES * EXAMPLE_LCD_V_RES * 2 + EXAMPLE_LVGL_PALETTE_SIZE;
    buf = heap_caps_calloc(1, draw_buffer_sz, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    assert(buf);

    // LVGL9 suooprt new monochromatic format.
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    // initialize LVGL draw buffers
    lv_display_set_buffers(display, buf, NULL, draw_buffer_sz, LV_DISPLAY_RENDER_MODE_FULL);
    // set the callback which can copy the rendered image to an area of the display
    lv_display_set_flush_cb(display, example_lvgl_flush_cb);

    ESP_LOGI(TAG, "Use esp_timer as LVGL tick timer");
    const esp_timer_create_args_t lvgl_tick_timer_args = {
        .callback = &example_increase_lvgl_tick,
        .name = "lvgl_tick"
    };
    esp_timer_handle_t lvgl_tick_timer = NULL;
    ESP_ERROR_CHECK(esp_timer_create(&lvgl_tick_timer_args, &lvgl_tick_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(lvgl_tick_timer, EXAMPLE_LVGL_TICK_PERIOD_MS * 1000));

    ESP_LOGI(TAG, "Create LVGL task");
    xTaskCreate(example_lvgl_port_task, "LVGL", EXAMPLE_LVGL_TASK_STACK_SIZE, NULL, EXAMPLE_LVGL_TASK_PRIORITY, NULL);

    Mdl_Screen_Print_Message( "Screen is Ready");
}

void Mdl_Screen_Print_Message( const char* message)
{
    _lock_acquire(&lvgl_api_lock);
    lv_obj_t *scr = lv_display_get_screen_active(display);
    lv_obj_clean(scr);
    // 1. Create the style
    static lv_style_t style;
    lv_style_init(&style);
    lv_style_set_text_color(&style, lv_palette_main(LV_PALETTE_RED));
    lv_style_set_bg_color(&style, lv_palette_main(LV_PALETTE_BLUE));
    lv_style_set_bg_opa(&style, LV_OPA_COVER);
    lv_obj_t *label = lv_label_create(scr);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP); /* text wraps */
    lv_label_set_text(label, message);
    /* Size of the screen (if you use rotation 90 or 270, please use lv_display_get_vertical_resolution) */
    lv_obj_set_width(label, lv_display_get_horizontal_resolution(display));
    lv_obj_add_style(label, &style, LV_PART_MAIN);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 0);
    _lock_release(&lvgl_api_lock);
}