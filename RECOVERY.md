# InkOptimum recovery guide

This document describes safe recovery methods for Xteink X4/X3 running InkOptimum 1.1.5 or newer.

## 1. Normal USB flashing

Use this when the device still enumerates over USB and can be flashed normally.

The application image is written at address `0x10000`.

Example with esptool:

```bash
python -m esptool --chip esp32c3 --port COM3 --baud 921600 write_flash 0x10000 firmware-release-v1.1.5.bin
```

Do **not** run `erase_flash` for an ordinary firmware update. Keeping the existing flash contents preserves the factory calibration/NVS data used to select the correct X3/X4 display revision.

After flashing, reset or power-cycle the reader.

## 2. Emergency recovery from the SD card

InkOptimum 1.1.5 adds an emergency firmware path intended for cases where the UI or display is unusable but the bootloader and SD card still work.

1. Download a compatible InkOptimum firmware `.bin` file.
2. Rename it exactly to the name for your board:

   | Device | File name |
   |---|---|
   | Xteink X3 and X4 | `inkopt-recovery-x3x4.bin` |
   | Xteink X4 Classic | `inkopt-recovery-x4c.bin` |
   | Xteink X4 Pro | `inkopt-recovery-x4pro.bin` |

   A file named for another board is ignored.

3. Copy the file to the **root of the SD card**.
4. Insert the SD card into the reader.
5. Restart or power-cycle the reader.
6. Before the normal UI starts, InkOptimum checks the root of the SD card for the file named for its board (see the table above) and flashes it using the same validated firmware flasher used by normal updates.

On a successful recovery, the file is renamed to:

`inkopt-recovery-<board>.applied.bin` (for example `inkopt-recovery-x4c.applied.bin`)

This prevents an endless reflashing loop after reboot.

If the image is rejected or cannot be flashed, InkOptimum attempts to rename it to:

`inkopt-recovery-<board>.failed.bin`

and continues the normal boot path.

### Important

- Use firmware built for your exact board: the X3/X4 (ESP32-C3), X4 Classic and X4 Pro images are not interchangeable.
- Keep the battery charged before recovery.
- Do not remove power or the SD card while the recovery image is being written.
- Do not use `erase_flash` unless you explicitly intend to erase calibration/settings. Factory NVS calibration may contain the display revision identifier used by InkOptimum 1.1.5.
- If a recovery image remains named `inkopt-recovery-<board>.bin`, inspect the SD card before retrying rather than repeatedly power-cycling the device.

## 3. Why factory calibration matters in 1.1.5

Different Xteink production runs use different E-Ink controllers. InkOptimum 1.1.5 selects known revisions from the factory `hw_calib/screenType` value without probing the EPD bus before display initialization.

Known safe mappings include:

- original X3: UC8253 profile;
- newer X3 (`screenType` 2 / `0x0C`): full `XteinkX3Uc8279` profile;
- original X4: SSD1677 profile;
- known newer X4 revisions: UC8179 / UC8279 profiles when the corresponding factory value is present.

Unknown or missing values fall back to the original controller for that device family rather than guessing.

## 4. Last-resort rollback

If a test firmware causes a boot or display regression, flash the last known-good release at `0x10000` without erasing the flash, or place that release on the SD card as the board-named recovery file (`inkopt-recovery-x3x4.bin`, `inkopt-recovery-x4c.bin` or `inkopt-recovery-x4pro.bin`) if emergency recovery is already present on the installed firmware.
