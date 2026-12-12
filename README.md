# esp_lcd_display
esp idf code for lcd screens for the ideaspark esp module with embedded screen

There are 2 branches in this repository:

the main branch is code using the esp idf framework for the ideaspark ESP32 0.96" OLED Board but can be used for any oled display with the SSD1306 panel driver.

the external screen branch is for an external LCD panel using the ST7735 panel driver.The connection is via I2C in pins 14(SCL) and 11(SDA).