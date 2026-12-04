// =====================================================================================
//  boards/esp32s3-n16r8-4btn/interface.cpp
//
//  Custom device: ESP32-S3 N16R8 DevKitC + ST7789 240x240 SPI + 4 tactile buttons.
//
//  Display pins are -D flags in the .ini (TFT_eSPI).
//  Buttons are active-LOW to GND, internal pull-ups.
//  PN532 sits on the display SPI bus with its own chip-select (SPI mode).
// =====================================================================================

#include "core/powerSave.h"
#include <interface.h>

#include "hal/bright/bright.h"
#include "hal/device.h"
#include "hal/inputs/buttons.h"

// Buttons: one leg -> GPIO, other leg -> GND
#define BTN_PREV 1   // UP
#define BTN_NEXT 2   // DOWN
#define BTN_SEL 14   // OK
#define BTN_ESC 6    // BACK

static DeviceButtons buttonsCfg() {
    DeviceButtons cfg;
    cfg.btn1 = BTN_PREV;   // Prev  (menu up)
    cfg.btn2 = BTN_NEXT;   // Next  (menu down)
    cfg.btn3 = -1;         // Up    (not wired)
    cfg.btn4 = -1;         // Down  (not wired)
    cfg.btn5 = BTN_SEL;    // Sel   (OK)
    cfg.btn6 = BTN_ESC;    // Esc   (BACK)
    cfg.pullup = true;     // internal pull-ups, buttons go to GND
    cfg.activeHigh = false;
    return cfg;
}

void _setup_gpio() {
    hal_buttons_init(buttonsCfg(), 6);

    // PN532 gets its OWN SPI bus, away from the display's SCK/MOSI (12/11).
    // Sharing those pins froze the display mid-transaction and hung the tag poll.
    // SCK=21, MISO=38, MOSI=39, CS=40.
    bruceConfigPins.PN532_bus = {
        (gpio_num_t)21, (gpio_num_t)38, (gpio_num_t)39, (gpio_num_t)40
    }; // sck, miso, mosi, cs
    bruceConfigPins.outer_bus = {
        (gpio_num_t)21, (gpio_num_t)38, (gpio_num_t)39, (gpio_num_t)40
    };

    // One-pin IR/RF defaults on free GPIOs.
    bruceConfigPins.irTx = (gpio_num_t)17;
    bruceConfigPins.irRx = (gpio_num_t)18;
}

void _post_setup_gpio() {
    // PN532 (I2C) lives here: SDA=4, SCL=5. Must be set AFTER the display is up.
    // NOTE: setI2CPins() only saves — it never assigns the member (Bruce quirk),
    // so write the bus struct directly.
    bruceConfigPins.i2c_bus = BruceConfigPins::I2CPins{(gpio_num_t)4, (gpio_num_t)5}; // sda, scl

    // PWM brightness control for the backlight (Config > Brightness).
    hal_bright_attach(TFT_BL);
    hal_bright_set(TFT_BL, 100);
}

void InputHandler(void) {
    hal_buttons_poll_6(buttonsCfg());
}
