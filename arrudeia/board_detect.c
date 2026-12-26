#ifndef SIMULATOR  /* whole file is ESP32 hardware — excluded from sim/web builds */

#include "board_detect.h"
/* Must be the same I2C driver generation the display library links:
 * ESP-IDF aborts before setup() when both generations are in the binary. */
#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdio.h>

#define CST816S_ADDR    0x15
#define I2C_PROBE_PORT  I2C_NUM_0
#define I2C_PROBE_TIMEOUT_MS 100
#define DETECT_ATTEMPTS 3

/* ---- Board configurations ----
 * To add a new board:
 *   1. Add a board_pins_t struct below with all pin assignments and mirror flags
 *      (get these from the manufacturer's pinconfig.h / example code)
 *   2. Add an extern for it in board_detect.h
 *   3. Add a pointer to it in the candidates[] array below
 * Detection probes CST816S touch (addr 0x15) on each candidate's I2C pins.
 * First board whose touch responds wins, so put the most common board first. */

/* board_k518 / board_k718 pin tables live in board_pins.c (shared with
 * the simulator build). */

/* Candidates to probe, in order. First match wins. */
static const board_pins_t *candidates[] = {
    &board_k518,
    &board_k718,
};
#define NUM_CANDIDATES (sizeof(candidates) / sizeof(candidates[0]))

const board_pins_t *board = NULL;

/* ---- I2C probe ---- */

static bool probe_touch(const board_pins_t *candidate)
{
    int scl = candidate->touch_scl;
    int sda = candidate->touch_sda;
    int rst = candidate->touch_rst;
    bool found = false;

    /* Toggle reset to wake CST816S — it won't respond to I2C without this */
    gpio_set_direction((gpio_num_t)rst, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t)rst, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level((gpio_num_t)rst, 1);
    vTaskDelay(pdMS_TO_TICKS(50));

    /* Set up temporary I2C master for probe */
    i2c_master_bus_config_t conf;
    i2c_master_bus_handle_t bus = NULL;
    memset(&conf, 0, sizeof(conf));
    conf.i2c_port = I2C_PROBE_PORT;
    conf.sda_io_num = (gpio_num_t)sda;
    conf.scl_io_num = (gpio_num_t)scl;
    conf.clk_source = I2C_CLK_SRC_DEFAULT;
    conf.glitch_ignore_cnt = 7;
    conf.flags.enable_internal_pullup = 1;

    if (i2c_new_master_bus(&conf, &bus) == ESP_OK) {
        found = (i2c_master_probe(bus, CST816S_ADDR, I2C_PROBE_TIMEOUT_MS) == ESP_OK);
        /* Release the port: the display library creates its own bus on it. */
        i2c_del_master_bus(bus);
    }

    /* Reset probed pins so they don't interfere with later init */
    gpio_reset_pin((gpio_num_t)scl);
    gpio_reset_pin((gpio_num_t)sda);
    gpio_reset_pin((gpio_num_t)rst);

    return found;
}

void board_detect(void)
{
    for (int attempt = 0; attempt < DETECT_ATTEMPTS; attempt++) {
        for (size_t i = 0; i < NUM_CANDIDATES; i++) {
            printf("Probing %s... ", candidates[i]->name);
            if (probe_touch(candidates[i])) {
                printf("found!\n");
                board = candidates[i];
                return;
            }
            printf("no\n");
        }
    }

    /* No fallback: guessing would drive the wrong pins on unknown hardware.
     * The caller must check for NULL. */
    printf("No known board detected\n");
    board = NULL;
}

#endif /* SIMULATOR */
