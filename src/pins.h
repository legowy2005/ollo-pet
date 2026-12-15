#pragma once
// ============================================================
//  Ollo pet - pin map (ESP32-S3). Change pins ONLY here.
// ============================================================

// ---------- Display (ST7789, SPI) ----------
#define PIN_TFT_SCLK   13
#define PIN_TFT_MOSI   12
#define PIN_TFT_DC     10
#define PIN_TFT_CS      9
#define PIN_TFT_RST    11
#define PIN_TFT_BL      8

// ---------- BMI160 motion sensor (I2C) ----------
#define PIN_BMI_SCL    41
#define PIN_BMI_SDA    40
#define PIN_BMI_INT1    4

// ---------- External SPI flash: Winbond W25Q128 (128 Mbit = 16 MB, 3.3V) ----------
// D0 = DI (MOSI, IO0), D1 = DO (MISO, IO1). Tie WP (IO2) and HOLD (IO3) to 3.3V.
#define PIN_FLASH_D1    2    // DO (data out of flash)
#define PIN_FLASH_SCK   7
#define PIN_FLASH_D0    6    // DI (data into flash)
#define PIN_FLASH_CS    3
#define PIN_FLASH_MOSI  PIN_FLASH_D0
#define PIN_FLASH_MISO  PIN_FLASH_D1
#define FLASH_CHIP_NAME   "W25Q128"
#define FLASH_SIZE_BYTES  (16UL * 1024UL * 1024UL)
#define FLASH_JEDEC_ID     0x0B4018   // Winbond, W25Q128 (read with command 0x9F)

// ---------- I2S microphone ----------
#define PIN_MIC_SD     37
#define PIN_MIC_SCK    45
#define PIN_MIC_WS     48
// GPIO48 is also the data pin of the RGB LED on the ESP32-S3-DevKitC-1 (v1.0). The mic clock makes the LED
// flicker and it lights up when recording stops. 1 = rec_audio.cpp sends the LED a "black" after every recording.
// Moving PIN_MIC_WS to a free GPIO fixes it for good, then set this to 0.
#define MIC_WS_SHARES_RGB_LED 1

// ---------- Rotary encoder (not wired yet) ----------
// Set to 0 to switch the encoder code off completely.
#define ENCODER_ENABLED         1
#define PIN_ENC_A              38
#define PIN_ENC_B              34
// Quadrature steps per click. Most mouse wheels = 4 (try 2 if one click skips).
#define ENCODER_STEPS_PER_CLICK 4
// Flip to 1 if turning the wheel the wrong way moves the menu backwards.
#define ENCODER_REVERSE         0

// ---------- Buttons (active LOW, internal pull-ups) ----------
#define PIN_BTN1               35   // Right
#define PIN_BTN2               36   // Left
#define BUTTON_DEBOUNCE_MS     25
#define DOUBLE_PRESS_MS       300   // press twice within this time = select