#ifdef ESP_PLATFORM
#include "decoder.h"
#include <stdlib.h>
#include "esp_aac_dec.h"
#include "esp_audio_simple_dec.h"
#include "esp_audio_simple_dec_default.h"
#include "esp_flac_dec.h"
#include "esp_mp3_dec.h"
#include "esp_heap_caps.h"
#include "../core/settings.h"

static void registerOnce() {
    static bool done = false;
    if (done) return;
    done = true;
    esp_aac_dec_register(); esp_mp3_dec_register(); esp_flac_dec_register(); esp_pcm_dec_register(); esp_wav_dec_register();
}
bool Decoder::open(Codec c) {
    close();
    registerOnce();
    _codec = c;
    _coreRate = _coreChans = _rate = _chans = _errors = 0;
    esp_aac_dec_cfg_t aac = {};
    // AAC-Plus (SBR + parametric stereo) is one flag in this decoder - SBR cannot
    // be enabled without PS, which is wasted on a mono speaker anyway. SBR fits in
    // the 512 KB (no PSRAM) for local files, but not alongside Wi-Fi + TLS while
    // streaming, so engage it only with clear contiguous headroom; otherwise the
    // AAC-LC core plays the same stream (22 kHz, half-band) and always fits.
    size_t big = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    aac.aac_plus_enable = settings::getInt("hifi_audio", 1) && big > 160000;
    esp_audio_simple_dec_cfg_t cfg = {};
    cfg.dec_type = c == Codec::Mp3 ? ESP_AUDIO_SIMPLE_DEC_TYPE_MP3 : c == Codec::Flac ? ESP_AUDIO_SIMPLE_DEC_TYPE_FLAC
                 : c == Codec::Wav ? ESP_AUDIO_SIMPLE_DEC_TYPE_WAV : ESP_AUDIO_SIMPLE_DEC_TYPE_AAC;
    if (c == Codec::Aac) { cfg.dec_cfg = &aac; cfg.cfg_size = sizeof aac; }
    _cap = c == Codec::Aac ? 8192 : 4608;
    _out = (uint8_t*)malloc(_cap);
    if (!_out) return false;
    return esp_audio_simple_dec_open(&cfg, &_h) == ESP_AUDIO_ERR_OK || (close(), false);
}
void Decoder::close() {
    if (_h) esp_audio_simple_dec_close(_h);
    _h = nullptr;
    free(_out);
    _out = nullptr;
}
void Decoder::reset() { if (_h) esp_audio_simple_dec_reset(_h); _errors = 0; }
bool Decoder::feed(uint8_t* data, int n, bool last, const std::function<void(const Pcm&)>& out) {
    if (!_h) return false;
    if (_codec == Codec::Aac && !_coreRate) {              // what the file says before SBR and PS
        static const int kR[16] = {96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350, 0, 0, 0};
        for (int i = 0; i + 4 < n; i++) if (data[i] == 0xFF && (data[i + 1] & 0xF6) == 0xF0 && kR[data[i + 2] >> 2 & 15]) {
            _coreRate = kR[data[i + 2] >> 2 & 15];
            _coreChans = (data[i + 2] & 1) << 2 | data[i + 3] >> 6;
            break;
        }
    }
    esp_audio_simple_dec_raw_t raw = {};
    raw.buffer = data; raw.len = n; raw.eos = last;
    while (raw.len) {
        esp_audio_simple_dec_out_t o = {};
        o.buffer = _out; o.len = _cap;
        esp_audio_err_t r = esp_audio_simple_dec_process(_h, &raw, &o);
        if (r == ESP_AUDIO_ERR_BUFF_NOT_ENOUGH) {
            uint8_t* b = o.needed_size < 60000 ? (uint8_t*)realloc(_out, o.needed_size) : nullptr;
            if (!b) return false;
            _out = b; _cap = o.needed_size;
            continue;
        }
        if (r == ESP_AUDIO_ERR_MEM_LACK) return false;
        if (r != ESP_AUDIO_ERR_OK) {
            // Radio streams start mid-frame and may hold damaged data: resynchronise.
            if (++_errors > 40) return false;
            esp_audio_simple_dec_reset(_h);
            return true;
        }
        if (o.decoded_size) {
            esp_audio_simple_dec_info_t i;
            if (esp_audio_simple_dec_get_info(_h, &i) == ESP_AUDIO_ERR_OK && i.channel && i.bits_per_sample) {
                _errors = 0;
                _rate = i.sample_rate; _chans = i.channel;
                out({_out, (int)(o.decoded_size / (i.channel * (i.bits_per_sample / 8))), i.channel, i.bits_per_sample, (int)i.sample_rate});
            }
        }
        if (raw.consumed > raw.len) break;
        raw.buffer += raw.consumed;
        raw.len -= raw.consumed;
        if (!raw.consumed && !o.decoded_size) break;
    }
    return true;
}
std::string Decoder::name() const {
    switch (_codec) {
        case Codec::Mp3: return "MP3";
        case Codec::Flac: return "FLAC";
        case Codec::Wav: return "WAV";
        case Codec::Aac:
            if (_coreRate && _rate > _coreRate) return _coreChans == 1 && _chans == 2 ? "HE-AAC v2" : "HE-AAC";
            return "AAC";
        default: return "";
    }
}
#endif
