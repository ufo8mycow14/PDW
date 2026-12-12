# SDR# and VB-Audio Cable: saved input compatibility

PDW 6 starts without a listening profile. Setup does not configure a station,
install a virtual cable or select an audio endpoint. **Apply** uses the input
you chose. It does not load the former regional preset.

## Select a local input

1. Configure the external receiver and cable separately. Use only authorised
   sources. Route receiver audio to the cable's playback side.
2. In PDW, use **Interface** to select the matching recording endpoint. Check
   which side is which in Windows Sound settings. Do not rely on a device
   number remaining the same after a restart or driver change.
3. Check level, clipping and accepted decoder rows in **Radio and Signal
   Sources** using a known, authorised signal. A moving meter alone does not
   show that the intended protocol is decoding.

## Upgrade from an earlier named profile

Setup keeps the existing `PDW.INI`. Older profiles retain their saved
decoder settings and stable endpoint identity. The named workflow uses
endpoint-specific WASAPI, not an arbitrary WinMM index or the default
microphone. If a required endpoint cannot be identified uniquely, capture
stays off. Reconnect the device or choose the correct input explicitly.

Use **Settings > General > Backup / Restore** before changing a working
configuration. Keep earlier INI backups private. They may contain operator
settings or credentials. Do not attach them, endpoint IDs, recordings or
decoder traffic to an issue. Report architecture, application version and
content-free counters instead.

See [installation](INSTALLATION.md) and [signal sources](SIGNAL_SOURCES.md).
