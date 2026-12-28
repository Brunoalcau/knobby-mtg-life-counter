#pragma once

#include "ar_hal.h"
#include "ar_hal_devices.h"

#include <stdbool.h>
#include <stdint.h>

/* Desktop board: LVGL display in memory, one pointer and storage in memory.
 * The program using it owns the clock. */

extern uint32_t sim_now_ms;
/* Replaces the random numbers. NULL: real ones. */
extern uint32_t (*sim_random)(void);
extern int64_t sim_time;  /* UTC when sim_now_ms was 0, or 0 while unknown */
extern uint16_t sim_pixels[AR_DISPLAY_SIZE * AR_DISPLAY_SIZE];  /* RGB565 */

typedef struct {
    int x;
    int y;
    bool pressed;
} sim_pointer_t;
extern sim_pointer_t sim_pointer;

extern ar_restart_t sim_restart;
extern ar_part_state_t sim_parts[AR_PART_COUNT];
extern bool sim_version_on_trial;
extern uint8_t sim_brightness;
/* Makes storage writes fail, as a worn or full Flash would. */
extern bool sim_store_broken;
extern int sim_store_writes;
/* Ends the program in place of the write that comes after this many, as a power
 * cut would. Negative: never. */
extern int sim_store_cut_after;

typedef struct {
    int count;
    struct {
        char space[16];
        char key[16];
        size_t size;
        uint8_t data[256];
    } records[64];
} sim_store_t;
/* May point to memory that outlives the program, to start again from it. */
extern sim_store_t *sim_store;

extern ar_motion_t sim_motion;
extern int sim_vibrations[2];  /* by ar_vibration_t */
extern int sim_volume;
/* The supply comes from the cable. */
extern bool sim_cable;
extern int sim_sounds;
extern bool sim_microphone;
/* Another device asks to pair and shows this code. */
void sim_pair_request(int code);
void sim_bluetooth_drop(void);  /* the other device goes away */
extern int sim_media_presses[AR_MEDIA_COUNT];
extern ar_card_state_t sim_card;  /* what a check will find */

/* The only password the made-up networks accept. */
#define SIM_WIFI_PASSWORD "arrudeia1"

void sim_board_start(void);

/* Updates. A NULL offer: nothing newer. */
extern bool sim_update_supported;
extern const char *sim_update_offer;
extern int sim_update_failure;  /* ar_update_failure_t of the next step, or -1 */
extern int sim_restarts;

/* Rooms: other simulators of this computer that use the same port. */
extern bool sim_room_supported;
extern uint16_t sim_room_port;
/* Also join the room of a real board, when the computer is in its network. */
extern bool sim_room_finds_boards;
extern uint32_t sim_room_board;  /* its IPv4 address, for tests; 0 to look for it */

/* Made-up Home Assistant of the simulator. Token: "teste". */
void sim_http_reset(void);
