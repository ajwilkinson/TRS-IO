# ESP-IDF upgrade path

Notes on moving the ESP32 firmware off ESP-IDF 4.4.7. **Nothing here has been done yet.** This file records what was found during the assessment (December 2026), so the work can be picked up later.

## Why upgrade

The firmware builds with ESP-IDF 4.4.7, which is past end of life. ESP-IDF supports each release for 30 months (12 months of service, then 18 of maintenance). In December 2026 the current stable release was 6.1.1. v5.3 (mid-2024) reaches end of life around early 2027, so it isn't worth targeting. v5.5 is the last 5.x release and has the longest 5.x support.

- Version list and support policy: <https://docs.espressif.com/projects/esp-idf/en/stable/versions.html>
- 6.0 peripheral changes: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32/migration-guides/release-6.x/6.0/peripherals.html>
- 5.x migration guides: under `migration-guides/release-5.x` in the same docs.

## Build targets

| `BOARD=` | Product | Flash | App slot | Updates |
| --- | --- | --- | --- | --- |
| `trs-io-m1` | TRS-IO card, Model I | 4 MB | factory, 1.5 MB, about 9% free | USB only |
| `trs-io-m3` | TRS-IO card, Model III | 4 MB | factory, 1.5 MB, about 9% free | USB only |
| `trs-io-pp` | TRS-IO++ / PocketTRS | 16 MB | ota_0/ota_1, 1.5 MB each, about 3% free | over the air (web UI .tar) |
| `mini-trs` | MiniTRS (a PocketTRS variant) | 16 MB | as `trs-io-pp` | over the air |

`CONFIG_TRS_IO_PP=y` marks the PocketTRS family (`trs-io-pp`, `mini-trs`).

## Step 0: stop the card builds compiling PocketTRS code

Today `main/CMakeLists.txt` requires `ptrs` for every board, and `ptrs` requires `FabGL`. `keyb` also uses FabGL. So the Model I and Model III builds compile FabGL, the PS/2 keyboard driver and the cassette driver, even though they never run them. As long as that's true, FabGL blocks the card upgrade.

The card builds only use two parts of `ptrs`:

- `tar_util.cpp` (`extract_tar_begin`, `extract_tar_handle_byte`, `extract_tar_end`), used by the firmware upload handler in `components/trs-io/http.cpp`.
- the FPGA init (`init_fpga()` in `ptrs/fpga.cpp`, declared in `xflash/include/xflash.h`), called from `main.cpp` on every board.

To do:

1. Move `tar_util.cpp` and the FPGA init into a shared component, or into `main`.
2. Add `ptrs`, `keyb` and `FabGL` to the component list only when `CONFIG_TRS_IO_PP` is set. Use a conditional `REQUIRES` in `main/CMakeLists.txt`, plus `#ifdef CONFIG_TRS_IO_PP` around the remaining `ptrs.h`/`keyb.h` includes and calls in `main/io.cpp`, `main/main.cpp` and `main/rst.cpp`.
3. Check that all four boards still build and behave the same.

This is about half a day of work, with no change in behaviour, and it's worth doing even before any upgrade.

## Changes for every board

- **mDNS** was removed from ESP-IDF in 5.0. Add `espressif/mdns` from the component registry (`idf_component.yml`). It's used in `components/trs-io/http.cpp`.
- **WebSocket client.** `esp_websocket_client` was removed from ESP-IDF in 5.0. Delete the vendored copy in `components/esp_websocket_client` and use `espressif/esp_websocket_client` from the registry. The registry version has `crt_bundle_attach`, so the backport in the vendored copy goes away. Check that `components/websocket/websocket.cpp` still compiles against the newer config struct, including the self-signed-cert hook that sets `MBEDTLS_SSL_VERIFY_NONE`.
- **CMake.** Raise `cmake_minimum_required` in `src/esp/CMakeLists.txt` to 3.16.
- **printf formats.** In 5.0, `uint32_t` became `unsigned long`. Expect many `-Wformat` errors: use `PRIu32`/`PRIx32` or casts.
- **FreeRTOS names.** `portTICK_RATE_MS`, `xSemaphoreHandle` and similar are gone unless backward compatibility is enabled. Use `portTICK_PERIOD_MS` and `SemaphoreHandle_t`. The vendored WebSocket client used these, and it goes away anyway.
- **Component `REQUIRES`.** 5.x is stricter, and in 5.3 the `driver` component was split into `esp_driver_*` components. Missing requirements show up as missing headers.
- **sdkconfig.** Several options were renamed, for example `CONFIG_ESP32_SPIRAM_SUPPORT` became `CONFIG_SPIRAM`. `idf.py` migrates most of them through `sdkconfig.rename`. Check the board files `sdkconfig.trs-io*` by hand.
- **Size settings.** The builds currently use `CONFIG_COMPILER_OPTIMIZATION_DEFAULT` (debug, `-Og`) and `CONFIG_LOG_DEFAULT_LEVEL_DEBUG`. Switching to size optimization and INFO logging should more than make up for the larger 5.x and 6.x images.
- **mbedTLS.** 4.4 ships mbedTLS 2.28, and 5.x ships 3.x. Mongoose in `components/trs-io` already handles 3.x. For 6.x, check which mbedTLS (and PSA crypto) version it ships before starting, and re-test Mongoose, the WebSocket TLS hooks and libsmb2's crypto (`smb3-seal.c` has ESP-IDF version checks).

## TRS-IO cards (`trs-io-m1`, `trs-io-m3`)

After step 0, the card code is almost clean.

| File | Change |
| --- | --- |
| `main/main.cpp` | `#include "esp_spi_flash.h"` and `spi_flash_get_chip_size()` become `esp_flash.h` / `esp_flash_get_size(NULL, &size)` |
| `main/main.cpp` | `#include "esp32/spiram.h"` becomes `esp_psram.h` |
| everything | the shared changes above |

None of the card code uses the legacy ADC, DAC, I2S or timer drivers that 6.0 removed.

- **Partition space** isn't a concern. These boards are only flashed over USB and the 4 MB flash has room, so the factory slot can grow if needed (`partitions-m1-m3.csv`).
- **Effort:** about 3–5 days for 5.5, including hardware testing. 6.x adds about 2–3 days, once the mbedTLS question above is checked.
- **Risk:** low to medium. Most of the risk is in timing-sensitive code: the FPGA SPI interrupt and `io_task` in `main/io.cpp`, and `main/spi.cpp`.

**Test list:** port 31 under load (FreHD disk access), Wi-Fi setup and the captive portal, SMB, SD card, RetroStore, the TCP module, the WebSocket module (`wss://` with the certificate bundle, a pinned CA, and self-signed mode), the web UI, and settings surviving a reflash.

## PocketTRS / TRS-IO++ / MiniTRS (`trs-io-pp`, `mini-trs`)

### FabGL 1.0.9

FabGL handles VGA, sound and the PS/2 keyboard. It's about 17,000 lines, and the last release was in 2022. It was never released for ESP-IDF 5.x, and 27 of its files use low-level ESP32 APIs: I2S registers, `periph_ctrl`, `rom/lldesc.h`, ULP, `esp_adc_cal`, and RTC clock control.

- **5.5:** expect 1–3 days of patching. Typical changes: `driver/periph_ctrl.h` becomes `esp_private/periph_ctrl.h`, header moves under `rom/`, `esp_timer.h` includes, and the `esp_task_wdt_init` / FatFs `f_mkfs` signature changes.
- **6.x:** heavier, because more legacy APIs are gone. The alternative is [FabGL2](https://github.com/fdivitto/FabGL2/releases) (2.0.0, November 2026). It requires ESP-IDF 6.1, has a different API and is GPL v3, like this repo. Porting means rewriting the `ptrs` display, sound and keyboard glue.

### Cassette (`components/ptrs/cass.cpp`, `include/cass.h`)

This uses the legacy `driver/i2s.h`, `driver/adc.h` and `driver/timer.h`.

- **5.5:** these still work, with deprecation warnings.
- **6.x:** removed. Rewrite with `driver/i2s_std.h`, the `esp_adc` one-shot or continuous API, and `driver/gptimer.h`.

### Keyboard (`components/keyb/keyb.cpp`)

This uses FabGL and `soc/rtc_cntl_struct.h`, and moves with FabGL.

### Partition and over-the-air updates

The 1.5 MB slots have about 3% free. Don't change `partitions-pp.csv`: units in the field update over the air, and a new layout would force every user to reflash over USB. Use the size settings above instead.

Before release, test an over-the-air update from current 4.4.7 firmware to the new image. The bootloader isn't updated over the air, so the old bootloader must boot the new app.

### Effort and risk

- **5.5:** about one more week on top of the card work, mostly testing.
- **6.x:** another 1–3 weeks (cassette rewrite, plus a FabGL patch or port to FabGL2).
- **Risk:** medium to high. VGA timing and audio depend on exact I2S and interrupt behaviour.

**Test list:** VGA output in all modes, sound, cassette load and save, the PS/2 keyboard, the reset button and ROM loading, the MiniTRS splash screen, FPGA bitstream updates, plus everything on the card test list.

## Suggested order

1. Step 0 (separate the builds).
2. Move the card builds to 5.5, or straight to 6.x after the mbedTLS check.
3. Keep the PocketTRS builds on 4.4.7 until the FabGL work is worth doing. Two ESP-IDF versions can coexist: the Makefile picks one per `BOARD`, for example through an `IDF_PATH` per board.
4. PocketTRS to 5.5 (patch FabGL 1.x), then 6.x (cassette rewrite, then FabGL2) when needed.

Moving this fork ahead of upstream (apuder/TRS-IO) will make it harder to merge upstream changes. Either coordinate with upstream or accept the divergence.

## Build environment notes

- ESP-IDF 4.4.7 needs Python 3.11 or older. ESP-IDF 5.5 and 6.x support current Python.
- WSDRV and the examples (`src/trs/wsdrv`, `examples/websocket`) don't depend on ESP-IDF and aren't affected.
