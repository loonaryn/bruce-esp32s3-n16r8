# Bruce on ESP32-S3 N16R8 (4 buttons + PN532) вЂ” build & wiring notes

Board: ESP32-S3-DevKitC-1 clone, **N16R8** (16 MB flash, 8 MB **octal** PSRAM), CH343 USB-UART.
Board dir: `boards/esp32s3-n16r8-4btn/` (`esp32s3-n16r8-4btn.ini` + `interface.cpp`).
Env: `esp32s3-n16r8-4btn`.

---

## 1. Pin map (final, working)

| Device | Pins |
|---|---|
| **ST7789 240Г—240** (SPI) | SCLK=12, MOSI=11, CS=10, DC=9, RST=8, BL=7, VCC=3V3, GND |
| **Buttons** (to GND) | UP=1, DOWN=2, OK=14, BACK=6 |
| **PN532 (I2C!)** | SDA=**4**, SCL=**5**, VCC=3V3, GND |
| Boot button | GPIO 0 |

Free pins left: 3, 16, 21, 38, 39, 40, 41, 42, 47, 48.
**Never use 33вЂ“37** вЂ” octal PSRAM. **Never use 43/44** вЂ” UART to CH343.

---

## 2. PN532 вЂ” the hard part

### Use I2C, not SPI
SPI on the display's bus (12/11) **hangs the whole device**: PN532 steals SCK/MOSI via the
GPIO matrix, TFT_eSPI's transaction never finishes, and the main task deadlocks
(frozen screen, no serial output, no error). Symptom: `versiondata` OK, then freeze on the
first `InListPassiveTarget`. Separate pins fix it, but I2C is simpler and fast enough.

### DIP switch on the red V3 module
The silkscreen table on this batch:

```
        1  2
HSU     0  0
I2C     0  1     в†ђ (verify on your board; ours answered on 0x24 with BOTH = ON)
SPI     1  ?     в†ђ also required a power cycle to take effect
```

**Practical result on this module: both switches ON в†’ I2C, address 0x24.**
The switch is latched at chip reset: always unplug/replug USB after changing it.

### Wiring (I2C)
Top 4-pin header of the module: `SCL SDA VCC GND`.
Leave the 8-pin SPI header, IRQ and RSTO empty.

### Bruce config
```
RFID в†’ Config в†’ RFID Module в†’ "PN532 on I2C"
```
Pins are set in firmware (`interface.cpp`, `_post_setup_gpio()`).

### Bruce bug: `setI2CPins()` does not assign
```cpp
void BruceConfigPins::setI2CPins(I2CPins value) {
    validateI2CPins(value);   // value is a COPY
    saveFile();               // saves the old member
}   // member is never assigned!
```
The UI works only because it passes the member by reference. In board code assign directly:
```cpp
bruceConfigPins.i2c_bus = BruceConfigPins::I2CPins{GPIO_NUM_4, GPIO_NUM_5};
```
вЂ¦and do it in `_post_setup_gpio()`, **not** `_setup_gpio()`: `set...Pins()` triggers a config
save, and a failed save draws an error on the TFT в†’ `xQueueTakeMutexRecursive` assert
(display mutex is still null at that point) в†’ boot loop.

---

## 3. Partition table (boot loop fix)

Stock `custom_16Mb.csv` used `spiffs` **subtype**, but this core's LittleFS looks for
`littlefs`. Result: `E esp_littlefs: No data partition with subtype "littlefs" found` в†’
assert в†’ reboot loop. And naming the partition `littlefs` broke the *other* lookup
(`partition "spiffs" could not be found`, err 261).

Working table вЂ” `custom_16Mb_lfs.csv` (name **spiffs**, subtype **littlefs**):

```
# Name,     Type, SubType,   Offset,   Size,    Flags
nvs,        data, nvs,       0x9000,   0x6000,
app0,       app,  factory,   0x10000,  0x470000,
spiffs,     data, littlefs,  0x480000, 0xB70000,
coredump,   data, coredump,  0xFF0000, 0x10000,
```

`board_build.partitions = custom_16Mb_lfs.csv` in the env.

**Trap:** after changing the CSV, PlatformIO regenerates `partitions.bin` but the *merge*
step may keep the old `Bruce-esp32s3-n16r8-4btn.bin`. Always re-merge manually:

```powershell
python -m esptool --chip esp32s3 merge-bin --output Bruce-esp32s3-n16r8-4btn.bin `
  0x0 .pio\build\esp32s3-n16r8-4btn\bootloader.bin `
  0x8000 .pio\build\esp32s3-n16r8-4btn\partitions.bin `
  0x10000 .pio\build\esp32s3-n16r8-4btn\firmware.bin
```

---

## 4. Build / flash

```powershell
cd <path-to-this-repo>
python -m platformio run -e esp32s3-n16r8-4btn          # ~4 min incremental, ~22 min full
python -m esptool --port COM3 erase-flash
python -m esptool --port COM3 --baud 460800 write-flash 0x0 Bruce-esp32s3-n16r8-4btn.bin
```

Restore the XERO face: `powershell -File ..\esp32-s3-radar\flash_mpy.ps1 face`

### Board flags that matter
- `-DUSE_HSPI_PORT=1` вЂ” **mandatory**; without it TFT_eSPI crashes (`StoreProhibited` in `init`).
- `-DST7789_DRIVER=1`, `TFT_MISO=13`, `SPI_FREQUENCY=40000000`
- `-DBOARD_HAS_PSRAM=1`, `board_build.arduino.memory_type = qio_opi` (N16R8 octal PSRAM)
- `-DTFT_INVERSION_ON` (remove if the image is negative), `-DTFT_RGB_ORDER=TFT_BGR` (swap if red/blue are wrong)

---

## 5. Serial CLI (handy for debugging without the buttons)

Bruce exposes a CLI on COM3 at 115200:

```
settings rfidModule 1      # 0=M5 RFID2, 1=PN532 I2C, 2=PN532 SPI, 3=RC522
rfid read 5000             # wait for a tag
wire i2c scan 4 5          # scan an I2C bus on arbitrary pins
wire spi begin 12 13 11 15 1000000
wire spi xfer 0000FF02FED4022A00
```

`nfc_diag.py` in `esp32-s3-radar/` sends commands and prints the reply.

---

## 6. What PN532 can and cannot do

- Reads **13.56 MHz**: MIFARE Classic/UL/NTAG/DESFire/ISO14443, UID/ATQA/SAK. вњ…
- Dumps MIFARE Classic **only with the right keys** (built-in dictionary + `RFID в†’ Config в†’ Add MIF Key`).
  Access cards with custom keys stay unreadable (that's normal, not a hardware fault).
- Writes UID to **magic/UID-writable** cards (block 0) вЂ” `rfid clone` / Tag-O-Matic.
  Normal cards have a factory-fused UID.
- **Cannot emulate** a MIFARE Classic card: no Crypto1 in target mode. Needs Chameleon Ultra / Proxmark.
- **Blind to 125 kHz ID cards** (EM4100) вЂ” need a separate 125 kHz reader module.

---

## 7. Power plan (no battery)

USB-only: DevKit fed from any 5 V source (charger, power bank).
No TP4056, no boost, no switch. In the case: recessed USB-C opening, pinholes for
BOOT (GPIO0) and RESET, vent slots above the regulator.
