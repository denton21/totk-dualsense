#include "dualsense_link.h"

enum { LINK_CONNECTION_WIRED = 1, LINK_CONNECTION_WIRELESS = 2 };

int ds_link_mode(int vendor, unsigned product, int connection_state) {
    if (vendor != 0x054c || (product != 0x0ce6 && product != 0x0df2)) return DS_LINK_NONE;
    if (connection_state == LINK_CONNECTION_WIRED) return DS_LINK_USB;
    if (connection_state == LINK_CONNECTION_WIRELESS) return DS_LINK_BLUETOOTH;
    return DS_LINK_NONE;
}

int ds_link_uses_audio(int mode) {
    return mode == DS_LINK_USB || mode == DS_LINK_BLUETOOTH;
}

int ds_link_uses_sdl_stream(int mode) {
    return mode == DS_LINK_USB;
}
