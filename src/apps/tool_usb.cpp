#include "tools.h"
#include "../core/storage.h"
#ifdef ESP_PLATFORM
#include "../core/boot.h"
#endif

// Shares the microSD card with a computer over USB-C. The device reboots into a
// dedicated drive mode (so the card can be edited without ejecting it) and back.
class UsbTool : public Tool {
public:
    const char* name() const override { return "USB drive"; }
    Icon icon() const override { return Icon::HardDrive; }
    const char* blurb() const override { return "Edit the SD card over USB-C"; }
    const char* help() const override { return "Enter\tStart USB drive\nDel\tBack\n"; }
    bool key(const Key& k) override {
        if (k.code == K::Back) return false;
#if defined(ESP_PLATFORM) && ARDUINO_USB_MODE == 0
        if (k.code == K::Enter) {
            if (storage::onCard()) { shell::toast("Starting USB drive\xE2\x80\xA6", Icon::HardDrive); enterUsbMassStorage(); }
            else shell::toast("No microSD card", Icon::TriangleAlert);
            return true;
        }
#endif
        return true;
    }
    void draw(Gfx& g) override {
#if defined(ESP_PLATFORM) && ARDUINO_USB_MODE != 0
        ui::empty(g, Icon::HardDrive, "USB drive is off",
                  "Left out of this build to free ~20 KB of RAM for audio. Rebuild with ARDUINO_USB_MODE=0 to turn it back on.");
        return;
#else
        if (!storage::onCard()) { ui::empty(g, Icon::HardDrive, "No card", "Insert a microSD card to share it over USB-C."); return; }
        ui::empty(g, Icon::HardDrive, "Share SD over USB-C",
                  "Press Enter to reboot into USB-drive mode. Plug into a computer to edit the card, then hold the side button to return.");
#endif
    }
};
Tool* usbTool() { static UsbTool t; return &t; }
