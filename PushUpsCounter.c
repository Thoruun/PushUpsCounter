#include <stdio.h>
#include <limits.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/i2c.h"
#include "hardware/dma.h"
#include "hardware/pio.h"
#include "hardware/interp.h"
#include "hardware/timer.h"
#include "hardware/watchdog.h"
#include "hardware/clocks.h"
#include "hardware/uart.h"
#include "api/vl53l5cx_api.h"
#include "api/platform.h"
#include "api/vl53l5cx_plugin_motion_indicator.h"
#include "ST7735_TFT.h"
#include "hw.h"

// I2C defines
// This example will use I2C0 on GPIO8 (SDA) and GPIO9 (SCL) running at 400KHz.
// Pins can be changed, see the GPIO function select table in the datasheet for information on GPIO assignments
#define I2C_PORT i2c0
#define I2C_SDA 20
#define I2C_SCL 21

// Data will be copied from src to dst
const char src[] = "Hello, world! (from DMA)";
char dst[count_of(src)];

#include "blink.pio.h"

void blink_pin_forever(PIO pio, uint sm, uint offset, uint pin, uint freq) {
    blink_program_init(pio, sm, offset, pin);
    pio_sm_set_enabled(pio, sm, true);

    printf("Blinking pin %d at %d Hz\n", pin, freq);

    // PIO counter program takes 3 more cycles in total than we pass as
    // input (wait for n + 1; mov; jmp)
    pio->txf[sm] = (125000000 / (2 * freq)) - 3;
}

// UART defines
// By default the stdout UART is `uart0`, so we will use the second one
#define UART_ID uart1
#define BAUD_RATE 115200

// Use pins 4 and 5 for UART1
// Pins can be changed, see the GPIO function select table in the datasheet for information on GPIO assignments
#define UART_TX_PIN 4
#define UART_RX_PIN 5

// UI Layout
#define UI_TIME_X      10
#define UI_TIME_Y      20
#define UI_PUSHUPS_X   10
#define UI_PUSHUPS_Y   50
#define UI_DIST_X      10
#define UI_DIST_Y      80
#define UI_POS_X       10
#define UI_POS_Y       110
#define UI_TEXT_SCALE  2

void ui_init(void) {
    setRotation(1);
    fillScreen(ST7735_BLACK);
    drawText(UI_TIME_X, UI_TIME_Y, "Time: 0s", ST7735_WHITE, ST7735_BLACK, UI_TEXT_SCALE);
    drawText(UI_PUSHUPS_X, UI_PUSHUPS_Y, "Push-ups: 0", ST7735_CYAN, ST7735_BLACK, UI_TEXT_SCALE);
    drawText(UI_DIST_X, UI_DIST_Y, "Dist: --- cm", ST7735_YELLOW, ST7735_BLACK, UI_TEXT_SCALE);
    drawText(UI_POS_X, UI_POS_Y, " --- IDLE ", ST7735_WHITE, ST7735_BLACK, UI_TEXT_SCALE);
}

void ui_update_time(uint32_t seconds) {
    char buf[16];
    snprintf(buf, sizeof(buf), "Time: %lus  ", seconds);
    drawText(UI_TIME_X, UI_TIME_Y, buf, ST7735_WHITE, ST7735_BLACK, UI_TEXT_SCALE);
}

void ui_update_pushups(uint32_t count) {
    char buf[16];
    snprintf(buf, sizeof(buf), "Push-ups: %lu", count);
    drawText(UI_PUSHUPS_X, UI_PUSHUPS_Y, buf, ST7735_CYAN, ST7735_BLACK, UI_TEXT_SCALE);
}

void ui_update_distance(int16_t distance_mm) {
    char buf[20];
    snprintf(buf, sizeof(buf), "Dist: %3d cm", distance_mm / 10);
    drawText(UI_DIST_X, UI_DIST_Y, buf, ST7735_YELLOW, ST7735_BLACK, UI_TEXT_SCALE);
}

void ui_show_position_down(void) {
    drawText(UI_POS_X, UI_POS_Y, " vvv DOWN ", ST7735_BLACK, ST7735_RED, UI_TEXT_SCALE);
}

void ui_show_position_up(void) {
    drawText(UI_POS_X, UI_POS_Y, " ^^^ UP   ", ST7735_BLACK, ST7735_GREEN, UI_TEXT_SCALE);
}

void ui_show_position_idle(void) {
    drawText(UI_POS_X, UI_POS_Y, " --- IDLE ", ST7735_WHITE, ST7735_BLACK, UI_TEXT_SCALE);
}

// ---------------------------------------------------------------------------
// VL53L5CX sensor
// ---------------------------------------------------------------------------

static VL53L5CX_Configuration         g_vl53_dev;
static VL53L5CX_Motion_Configuration  g_vl53_motion_config;
static VL53L5CX_ResultsData           g_vl53_results;

uint8_t init_vl53l5cx(void) {
    uint8_t status, isAlive;

    g_vl53_dev.platform.address = (uint8_t)((VL53L5CX_DEFAULT_I2C_ADDRESS >> 1) & 0xFF);

    printf("Start VL53L5CX detection\n");
    status = vl53l5cx_is_alive(&g_vl53_dev, &isAlive);
    if (!isAlive || status) {
        printf("VL53L5CX not detected at requested address\n");
        return status ? status : 1;
    }
    printf("VL53L5CX detected.\n");

    printf("Start VL53L5CX HW init\n");
    status = vl53l5cx_init(&g_vl53_dev);
    if (status) {
        printf("VL53L5CX ULD Loading failed\n");
        return status;
    }
    printf("VL53L5CX ULD ready ! (Version : %s)\n", VL53L5CX_API_REVISION);
/*
    status = vl53l5cx_motion_indicator_init(&g_vl53_dev, &g_vl53_motion_config, VL53L5CX_RESOLUTION_4X4);
    if (status) {
        printf("Motion indicator init failed with status : %u\n", status);
        return status;
    }

    status = vl53l5cx_motion_indicator_set_distance_motion(&g_vl53_dev, &g_vl53_motion_config, 400, 1000);
    if (status) {
        printf("Motion indicator set distance motion failed with status : %u\n", status);
        return status;
    }

    vl53l5cx_set_resolution(&g_vl53_dev, VL53L5CX_RESOLUTION_4X4);
    vl53l5cx_motion_indicator_set_resolution(&g_vl53_dev, &g_vl53_motion_config, VL53L5CX_RESOLUTION_4X4);
    vl53l5cx_set_ranging_frequency_hz(&g_vl53_dev, 2);
*/

	status = vl53l5cx_set_ranging_mode(&g_vl53_dev, VL53L5CX_RANGING_MODE_AUTONOMOUS);
	if(status)
	{
		printf("vl53l5cx_set_ranging_mode failed, status %u\n", status);
		return status;
	}

  	/* Using autonomous mode, the integration time can be updated (not possible
	 * using continuous) */
	status = vl53l5cx_set_integration_time_ms(&g_vl53_dev, 20);

    return 0;
}

uint8_t vl53l5cx_start(void) {
    return vl53l5cx_start_ranging(&g_vl53_dev);
}

uint8_t vl53l5cx_stop(void) {
    return vl53l5cx_stop_ranging(&g_vl53_dev);
}

// Returns true if new data available, sets min_distance to closest reading
bool vl53l5cx_get_distance(int16_t *min_distance) {
    uint8_t isReady;

    vl53l5cx_check_data_ready(&g_vl53_dev, &isReady);
    if (!isReady) return false;

    vl53l5cx_get_ranging_data(&g_vl53_dev, &g_vl53_results);

    // Find minimum distance across all 16 zones (4x4)
    *min_distance = INT16_MAX;
    for (int i = 0; i < 16; i++) {
        int16_t dist = g_vl53_results.distance_mm[VL53L5CX_NB_TARGET_PER_ZONE * i];
        if (dist > 0 && dist < *min_distance) {
            *min_distance = dist;
        }
    }

    return true;
}

// ---------------------------------------------------------------------------
// hardware-specific intialization
// SPI_* constants from CMakeLists.txt or user.h

void init_screen_hw() {

  printf("Start screen HW init\n");
  spi_init(SPI_PORT, 1000000); // SPI with 1Mhz
  gpio_set_function(SPI_RX, GPIO_FUNC_SPI);
  gpio_set_function(SPI_SCK, GPIO_FUNC_SPI);
  gpio_set_function(SPI_TX, GPIO_FUNC_SPI);
  tft_spi_init();

  TFT_BlackTab_Initialize();

  setTextWrap(true);
  sleep_ms(100);

  ui_init();
  printf("End screen HW init\n");
}

int main()
{
    stdio_init_all();

    // PIO Blinking example
    PIO pio = pio0;
    uint offset = pio_add_program(pio, &blink_program);
    printf("Loaded program at %d\n", offset);
    
    #ifdef PICO_DEFAULT_LED_PIN
    blink_pin_forever(pio, 0, offset, PICO_DEFAULT_LED_PIN, 1);
    #else
    blink_pin_forever(pio, 0, offset, 6, 3);
    #endif
    // For more pio examples see https://github.com/raspberrypi/pico-examples/tree/master/pio

    sleep_ms(3000);

    i2c_pio_init(I2C_SDA, I2C_SCL);

	/*********************************/
	/*   ST7735   */
	/*********************************/

    init_screen_hw();

    // Initialize VL53L5CX sensor
    uint8_t status = init_vl53l5cx();
    if (status) {
        return status;
    }

    // Start ranging
    vl53l5cx_start();

    // Push-up detection thresholds (adjust based on your setup)
    const int16_t THRESHOLD_DOWN = 300;  // mm - distance when in "down" position
    const int16_t THRESHOLD_UP = 500;    // mm - distance when back in "up" position

    uint32_t pushup_count = 0;
    uint32_t start_time = to_ms_since_boot(get_absolute_time());
    int16_t distance_mm;
    bool went_down = false;  // State: have we reached the down position?

    while (true) {
        if (vl53l5cx_get_distance(&distance_mm)) {
            // printf("Distance: %d mm\n", distance_mm);
            ui_update_distance(distance_mm);

            // Push-up counting state machine
            if (!went_down && distance_mm < THRESHOLD_DOWN) {
                // Reached down position
                went_down = true;
                printf("DOWN detected\n");
                ui_show_position_down();
            } else if (went_down && distance_mm > THRESHOLD_UP) {
                // Returned to up position - count the push-up
                went_down = false;
                pushup_count++;
                printf("UP detected - Push-up count: %lu\n", pushup_count);
                ui_update_pushups(pushup_count);
                ui_show_position_up();
            }
        }

        uint32_t elapsed_sec = (to_ms_since_boot(get_absolute_time()) - start_time) / 1000;
        ui_update_time(elapsed_sec);

        sleep_ms(5);
    }

    vl53l5cx_stop();
    return 0;

    /*
    printf("System Clock Frequency is %d Hz\n", clock_get_hz(clk_sys));
    printf("USB Clock Frequency is %d Hz\n", clock_get_hz(clk_usb));
    // For more examples of clocks use see https://github.com/raspberrypi/pico-examples/tree/master/clocks

    // Set up our UART
    uart_init(UART_ID, BAUD_RATE);
    // Set the TX and RX pins by using the function select on the GPIO
    // Set datasheet for more information on function select
    gpio_set_function(UART_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(UART_RX_PIN, GPIO_FUNC_UART);
    
    // Use some the various UART functions to send out data
    // In a default system, printf will also output via the default UART
    
    // Send out a string, with CR/LF conversions
    uart_puts(UART_ID, " Hello, UART!\n");
    
    // For more examples of UART use see https://github.com/raspberrypi/pico-examples/tree/master/uart

    while (true) {
        printf("Hello, world!\n");
        sleep_ms(1000);
    }
        */
}
