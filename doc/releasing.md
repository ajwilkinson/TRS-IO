# Builds and releases

GitHub Actions builds TRS-IO. The workflows are in `.github/workflows`.

## Every pull request and push to master

`build.yml` runs three kinds of job:

* **Firmware** builds `trs-io-m1`, `trs-io-m3`, `trs-io-pp` and `mini-trs`
  with ESP-IDF 4.4.7. It fails if the firmware doesn't fit its partition.
* **Z80 programs** builds the loaders, the RetroStore client, `XFER`,
  `XFLASH`, the XRAY stubs, `WSDRV` and the WebSocket examples in C and assembly.
* **Web UI** rebuilds the web pages and fails if `src/esp/html/built` is out
  of date. To fix that, run `make build-html` in `src/esp` and commit the result.

The files from each run can be downloaded from the run's page in the Actions tab.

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
