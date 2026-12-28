#include "app_dice.h"
#include "ar_dice.h"

/* A coin and six dice. The knob chooses one and a tap rolls it. */

typedef struct {
    lv_obj_t *dice;
} dice_app_t;

static void on_landed(void) { ar_app_sound(1200, 40); }

static void dice_knob(ar_app_context_t *context, int detents)
{
    const dice_app_t *app = ar_app_data(context);
    ar_app_save(context, "die", ar_dice_turn(app->dice, detents));
}

static bool dice_create(ar_app_context_t *context)
{
    dice_app_t *app = ar_app_data(context);
    const ar_dice_setup_t setup = {
        .die = (int)ar_app_load(context, "die", AR_DICE_USUAL),
        .random = ar_app_random,
        .landed = on_landed,
    };

    app->dice = ar_dice_create(ar_app_root(context), &setup);
    if (app->dice == NULL) return false;
    lv_obj_align(ar_ui_back_button(ar_dice_words(app->dice)), LV_ALIGN_BOTTOM_MID, 0, -14);
    return true;
}

const ar_app_t app_dice = {
    .manifest = {
        .id = "com.arrudeia.dice",
        .name = "Dados",
        .version = "0.4.0",
        .icon = AR_ICON_DICE,
        .color = AR_COLOR_BLUE,
        .permissions = AR_PERMISSION_STORAGE,
        .sdk_version = AR_SDK_VERSION,
    },
    .data_size = sizeof(dice_app_t),
    .create = dice_create,
    .knob = dice_knob,
};
