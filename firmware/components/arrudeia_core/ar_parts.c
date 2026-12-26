#include "ar_parts.h"

const char *ar_part_name(ar_part_t part)
{
    switch (part) {
    case AR_PART_TOUCH:       return "Toque";
    case AR_PART_KNOB:        return "Giro";
    case AR_PART_KNOB_BUTTON: return "Clique do giro";
    case AR_PART_STORAGE:     return "Gravação";
    case AR_PART_WIFI:        return "Wi-Fi";
    case AR_PART_BLUETOOTH:   return "Bluetooth";
    case AR_PART_HAPTICS:     return "Vibração";
    case AR_PART_BATTERY:     return "Bateria";
    case AR_PART_MOTION:      return "Movimento";
    case AR_PART_SPEAKER:     return "Som";
    case AR_PART_MICROPHONE:  return "Microfone";
    case AR_PART_SD_CARD:     return "Cartão SD";
    case AR_PART_COUNT:       break;
    }
    return "";
}

ar_part_t ar_parts_missing(uint32_t wanted)
{
    for (int part = 0; part < AR_PART_COUNT; part++) {
        if ((wanted & 1u << part) != 0 && ar_hal_part((ar_part_t)part) != AR_PART_READY) return (ar_part_t)part;
    }
    return AR_PART_COUNT;
}
