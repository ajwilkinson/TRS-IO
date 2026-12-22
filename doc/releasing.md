# Builds and releases

GitHub Actions builds TRS-IO. The workflows are in `.github/workflows`.

## Every pull request and push to master

`build.yml` runs three kinds of job:

* **Firmware** builds `trs-io-m1`, `trs-io-m3`, `trs-io-pp` and `mini-trs`
  with ESP-IDF 4.4.7. It fails if the firmware doesn't fit its partition.
* **Z80 programs** builds the loaders, the RetroStore client, `XFER`,
  `XFLASH`, the XRAY stubs, `WSDRV` and the WebSocket examples in C and assembly.
* **Web UI check** rebuilds the web pages and fails if the committed copy is out
  of date. It never changes the repository. See [The web UI](#the-web-ui).

The firmware and Z80 jobs end with a packaging step, which only collects files
that are already built. For the firmware, it zips the image files, `flash_args`
(the flash address of each image) and instructions. The zips can be downloaded
from the run's page in the Actions tab.

## How the firmware is put together

`make BOARD=<board> build` in `src/esp` compiles the C++ code. It does not
rebuild the web UI, the Z80 programs or the FPGA bitstreams. It uses the copies
that are committed to the repository:

| Committed files | Built from | Rebuild with |
|---|---|---|
| `src/esp/html/built` | `src/esp/html` | `make build-html` in `src/esp` |
| `loader_*.bin`, `loader_basic.cmd`, `rsclient.cmd` and `xray-*.bin` under `src/esp` | `src/loader`, `src/trs/rsc`, `src/trs/xray` | `make` in `src/ihex2cmd`, `src/loader`, `src/trs/TRS-LIB`, `src/trs/rsc` and `src/trs/xray`, in that order. It copies the results into `src/esp`. Set `SDCC_PATH` first (`/usr/share/sdcc` on Ubuntu). |
| `src/esp/fpga` (used by `trs-io-pp` and `mini-trs`) | `src/fpga` | Gowin's tools |

After changing one of these sources, rebuild the files and commit them together
with the change. Otherwise the firmware still contains the old version. The
automatic check covers only the web UI.

### The web UI

    src/esp/html/*.html, *.ts, *.css      the source: edit these
        |
        |  make build-html                run by hand, then commit
        v
    src/esp/html/built                    the committed copy: don't edit
        |
        |  make build                     compresses the files
        v
    src/esp/build/html.bin                written to the device's html partition

After editing the pages:

    cd src/esp
    npm ci                # first time only
    make build-html
    git add html

Committing the built pages means that building the firmware doesn't need
Node.js. The risk is forgetting to rebuild them, so the **Web UI check** job runs
`make build-html` itself and fails if the result differs from what was committed.

## Making a release

1. Tag the commit and push the tag:

       git tag v1.0.0
       git push origin v1.0.0

   A tag with a hyphen, such as `v1.0.0-rc1`, becomes a pre-release.
2. `release.yml` builds everything and creates a **draft** release.
3. Download the files from the draft and test them on hardware.
4. Edit the notes and publish the release.

To redo a release, delete the draft before running the workflow again.

| File | Contents |
|---|---|
| `<board>-<version>.zip` | Images and instructions for flashing over USB. Saved settings are kept. |
| `<board>-<version>-update.tar` | Update file for the web interface (`trs-io-pp` and `mini-trs` only) |
| `trs80-software-<version>.zip` | TRS-80 programs and examples |
| `SHA256SUMS.txt` | Checksums |

## Not built automatically

* **FPGA bitstreams** need Gowin's tools. The TRS-IO++ bitstreams committed in
  `src/esp/fpga` are included in its firmware files, so rebuild and commit them
  when the FPGA source changes. The Model 1 and Model III card bitstreams are
  not in the repository or in the releases.
* **The FORTRAN-80 example** has to be built on a TRS-80 or in an emulator, so
  only its source is included.
