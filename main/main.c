#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mdl_led.h"
#include "esp_log.h"
#include "mdl_screen.h"

#define DELAY_MS 500

void app_main(void)
{

    Mdl_Screen_Init();
    Mdl_Led_Init();

    while (1) 
    {
        vTaskDelay(DELAY_MS / portTICK_PERIOD_MS);
    }
}
