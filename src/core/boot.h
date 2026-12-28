#pragma once
// Everything after the hardware and storage are up; shared with the simulator.
void bootApps();
void remountStorage();   // re-mount the SD card (after USB mass storage edits it)
void enterUsbMassStorage();   // reboot into USB mass-storage mode (device only)
