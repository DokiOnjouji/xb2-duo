XC2-Duo P4 JP Map Preview Companion v@@VERSION@@ (NOT A RELEASE)
Title ID @@TITLE_ID@@  build @@BUILD_PREFIX@@

Local candidate derived from the unchanged 1.0.0 offline data/UI baseline. It adds a
nine-window offline basemap contract: map-enhancement/manifest.json + catalog.bin with
f01/f03/f05/f06/f07/f08/c03/g02/g05, raw game map numbers 3 and 6, ordinal floors and
verified locator envelopes. No raster artwork is present in this candidate because no
license-cleared basemap source was supplied. The catalog therefore reports NO_IMAGE for
all nine windows and the module keeps the self-drawn schematic fallback. The player
marker is hidden unless that window's catalog raster is present, fully readable and
CRC-valid, and the legacy read-only location gates also succeed.

The nine-window locator and all inherited safety gates remain as in 1.0.0: user toggle
OFF by default, two consistent frames, page pause/resume re-confirmation, jump-id/load
gates, fail-closed OUT_OF_BOUNDS, CACHE_MISMATCH, LAYER_UNVERIFIED and SCENE_RESET.
There are no game memory writes, guest calls, save reads, network calls, or texture
extensions in this module. Only package-local file:map-enhancement/... and
file:data/... reads are used. Rendered pixels come from package-local module images.

This is a local preview candidate for JP 3.0.1 only. It is not installed, not released,
and is not a completion claim for the map-enhancement feature.
