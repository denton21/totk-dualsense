#pragma once

// Connection decisions for the DualSense integration. Connection states mirror
// SDL_JoystickConnectionState (SDL3): INVALID=-1, UNKNOWN=0, WIRED=1, WIRELESS=2.
enum { DS_LINK_NONE = 0, DS_LINK_USB = 1, DS_LINK_BLUETOOTH = 2 };

// Sony DualSense / DualSense Edge (0x0ce6, 0x0df2) over USB or Bluetooth.
int ds_link_mode(int vendor, unsigned product, int connection_state);
// Both transports carry four-channel audio: USB as an SDL playback device,
// Bluetooth as HID output reports (0x36 Opus speaker + 3 kHz haptics).
int ds_link_uses_audio(int mode);
// Only USB exposes a 4-channel SDL audio stream endpoint; Bluetooth audio is
// paced by the game tick and written through HID reports instead.
int ds_link_uses_sdl_stream(int mode);
