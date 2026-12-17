#include <assert.h>
#include <stdio.h>
#include "dualsense_link.h"

int main(void) {
    assert(ds_link_mode(0x054c, 0x0ce6, 1) == DS_LINK_USB);
    assert(ds_link_mode(0x054c, 0x0df2, 1) == DS_LINK_USB);
    assert(ds_link_mode(0x054c, 0x0ce6, 2) == DS_LINK_BLUETOOTH);
    assert(ds_link_mode(0x054c, 0x0df2, 2) == DS_LINK_BLUETOOTH);
    assert(ds_link_mode(0x054c, 0x0ce6, 0) == DS_LINK_NONE);
    assert(ds_link_mode(0x054c, 0x0ce6, -1) == DS_LINK_NONE);
    assert(ds_link_mode(0x054c, 0x0ce6, 3) == DS_LINK_NONE);
    assert(ds_link_mode(0x1234, 0x0ce6, 1) == DS_LINK_NONE);
    assert(ds_link_mode(0x054c, 0x05c4, 2) == DS_LINK_NONE);
    for (int mode = DS_LINK_NONE; mode <= DS_LINK_BLUETOOTH; ++mode) {
        assert(ds_link_uses_audio(mode) == (mode == DS_LINK_USB || mode == DS_LINK_BLUETOOTH));
        assert(ds_link_uses_sdl_stream(mode) == (mode == DS_LINK_USB));
    }
    puts("link policy: DualSense USB and Bluetooth accepted; audio on both transports, SDL stream only on USB");
    return 0;
}
