// IR transmitter (Cardputer ADV: a 940 nm LED on GPIO 44, transmit only).
#pragma once
#include "../services/ir_codes.h"

namespace ir {
void send(const IrCode& code);     // encodes and transmits, blocking briefly
void sendSignal(const IrSignal& s);
}
