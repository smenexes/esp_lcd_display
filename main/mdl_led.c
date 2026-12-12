#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "mdl_led.h"
#include "mdl_screen.h"

#define BLINK_GPIO 2
#define CONFIG_BLINK_PERIOD 1000

static uint8_t led_state = 0;
static uint16_t count = 0;
static char buffer[21];
static const char *TAG = "Mdl_Led";
TaskHandle_t led_task_handle;

static void led_task(void* arg);

void Mdl_Led_Init(void)
{
    xTaskCreate(led_task, "led_task", 2048, NULL, 10, &led_task_handle);
}

static void led_task(void* arg)
{
    ESP_LOGI(TAG, "Example configured to blink GPIO LED!");
    gpio_reset_pin(BLINK_GPIO);
    /* Set the GPIO as a push/pull output */
    gpio_set_direction(BLINK_GPIO, GPIO_MODE_OUTPUT);
    for(;;)
    {
        ESP_LOGI(TAG, "The LED is %s!", led_state == true ? "ON" : "OFF");

        gpio_set_level(BLINK_GPIO,led_state);
        /* Toggle the LED state */
        led_state = !led_state;
        count++;
        snprintf(buffer,21,"current count: %u", count);
        Mdl_Screen_Print_Message(buffer);
        vTaskDelay(CONFIG_BLINK_PERIOD / portTICK_PERIOD_MS);
    }
}