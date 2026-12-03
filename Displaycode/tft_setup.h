// Loaded by TFT_eSPI from the sketch folder
#define USER_SETUP_LOADED
#define USER_SETUP_ID 99

#define ILI9341_DRIVER

#define TFT_MISO 27
#define TFT_MOSI 26
#define TFT_SCLK 25
#define TFT_CS   32
#define TFT_DC   14
#define TFT_RST  13

#define TOUCH_CS 33

#define LOAD_GLCD
#define LOAD_FONT2

// These pins are re-routed inside the ESP32, which is only rated to about 27 MHz
#define SPI_FREQUENCY       27000000
#define SPI_READ_FREQUENCY  16000000
#define SPI_TOUCH_FREQUENCY 2500000
