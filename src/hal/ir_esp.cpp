#ifdef ESP_PLATFORM
#include "ir.h"
#include "../core/settings.h"
#include <driver/rmt_tx.h>
#include <esp_rom_sys.h>

namespace ir {
static rmt_channel_handle_t chan = nullptr;
static rmt_encoder_handle_t enc = nullptr;
static int curPin = -1, curCarrier = 0;

static bool ensure(int carrierHz) {
    int pin = settings::getInt("ir_pin", 44);
    if (chan && (pin != curPin)) { rmt_disable(chan); rmt_del_channel(chan); rmt_del_encoder(enc); chan = nullptr; }
    if (!chan) {
        rmt_tx_channel_config_t cfg = {};
        cfg.gpio_num = (gpio_num_t)pin;
        cfg.clk_src = RMT_CLK_SRC_DEFAULT;
        cfg.resolution_hz = 1000000;           // 1 tick = 1 microsecond
        cfg.mem_block_symbols = 64;
        cfg.trans_queue_depth = 4;
        if (rmt_new_tx_channel(&cfg, &chan) != ESP_OK) { chan = nullptr; return false; }
        rmt_copy_encoder_config_t ec = {};
        if (rmt_new_copy_encoder(&ec, &enc) != ESP_OK || rmt_enable(chan) != ESP_OK) { rmt_del_channel(chan); chan = nullptr; return false; }
        curPin = pin; curCarrier = 0;
    }
    if (carrierHz != curCarrier) {
        rmt_carrier_config_t cc = {};
        cc.frequency_hz = carrierHz;
        cc.duty_cycle = 0.33f;
        rmt_apply_carrier(chan, &cc);          // modulates the marks, leaves spaces dark
        curCarrier = carrierHz;
    }
    return true;
}
void sendSignal(const IrSignal& s) {
    if (s.us.empty() || !ensure(s.carrierHz)) return;
    // Pack mark/space pairs into RMT symbols (each holds two levels).
    std::vector<rmt_symbol_word_t> sym((s.us.size() + 1) / 2);
    for (size_t i = 0; i < s.us.size(); i += 2) {
        auto& w = sym[i / 2];
        w.level0 = 1; w.duration0 = s.us[i];
        bool hasSpace = i + 1 < s.us.size();
        w.level1 = 0; w.duration1 = hasSpace ? s.us[i + 1] : 1;
    }
    rmt_transmit_config_t tc = {};
    for (int r = 0; r < (s.repeats < 1 ? 1 : s.repeats); r++) {
        rmt_transmit(chan, enc, sym.data(), sym.size() * sizeof(rmt_symbol_word_t), &tc);
        rmt_tx_wait_all_done(chan, 200);
        if (s.gapUs) esp_rom_delay_us(s.gapUs);
    }
}
void send(const IrCode& c) { sendSignal(encode(c)); }
}
#endif
