#include "source.h"
#include "../core/util.h"
#include <algorithm>
#include <string.h>

static uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t be24(const uint8_t* p) { return p[0] << 16 | p[1] << 8 | p[2]; }

std::unique_ptr<FileSource> FileSource::open(const std::string& path, std::string& error) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) { error = "The file could not be opened"; return nullptr; }
    setvbuf(f, nullptr, _IOFBF, 4096);
    fseek(f, 0, SEEK_END);
    uint32_t size = ftell(f);
    uint8_t h[12] = {0};
    rewind(f);
    fread(h, 1, 12, f);
    if (!memcmp(h + 4, "ftyp", 4)) {
        std::unique_ptr<M4aSource> m(new M4aSource);
        if (!m->parse(f, size, error)) return nullptr;     // m owns f and closes it
        return m;
    }
    std::unique_ptr<FileSource> s(new FileSource);
    s->_f = f;
    s->_end = size;
    if (!memcmp(h, "ID3", 3)) {
        uint32_t len = (h[6] & 127) << 21 | (h[7] & 127) << 14 | (h[8] & 127) << 7 | (h[9] & 127);
        s->id3v2(len, h[3], h[5] & 0x80);
        s->_start = len + 10 + (h[5] & 0x10 ? 10 : 0);
        fseek(f, s->_start, SEEK_SET);
        memset(h, 0, sizeof h);
        fread(h, 1, 12, f);
    }
    bool ok = true;
    if (!memcmp(h, "fLaC", 4)) ok = s->openFlac();
    else if (!memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4)) s->codec = Codec::Wav;
    else if (h[0] == 0xFF && (h[1] & 0xF6) == 0xF0) s->openAac();
    else ok = s->openMp3();
    if (!ok) { error = "This file is damaged or in a format that is not supported"; return nullptr; }
    fseek(f, s->_start, SEEK_SET);
    return s;
}

// ---- tags ------------------------------------------------------------------
static std::string id3Text(const std::string& d) {
    if (d.empty()) return "";
    std::string o;
    uint8_t enc = d[0];
    if (enc == 0) o = util::latin1ToUtf8(d.substr(1, d.find('\0', 1) - 1));
    else if (enc == 3) o = d.substr(1, d.find('\0', 1) - 1);
    else {
        bool le = d.size() > 2 && (uint8_t)d[1] == 0xFF;
        size_t i = enc == 1 ? 3 : 1;
        for (; i + 1 < d.size(); i += 2) {
            uint32_t c = le ? (uint8_t)d[i] | (uint8_t)d[i + 1] << 8 : (uint8_t)d[i] << 8 | (uint8_t)d[i + 1];
            if (!c) break;
            if (c >= 0xD800 && c < 0xDC00 && i + 3 < d.size()) {
                uint32_t c2 = le ? (uint8_t)d[i + 2] | (uint8_t)d[i + 3] << 8 : (uint8_t)d[i + 2] << 8 | (uint8_t)d[i + 3];
                c = 0x10000 + ((c - 0xD800) << 10) + (c2 - 0xDC00);
                i += 2;
            }
            util::utf8Append(o, c);
        }
    }
    return util::validUtf8(o) ? util::trim(o) : util::latin1ToUtf8(o);
}
void FileSource::id3v2(uint32_t size, uint8_t ver, bool) {
    fseek(_f, 10, SEEK_SET);
    uint32_t pos = 10, end = 10 + size;
    int hl = ver == 2 ? 6 : 10;
    while (pos + hl < end && (title.empty() || artist.empty() || art.empty())) {
        uint8_t h[10];
        fseek(_f, pos, SEEK_SET);
        if (fread(h, 1, hl, _f) != (size_t)hl || !h[0]) break;
        uint32_t len = ver == 2 ? be24(h + 3) : ver == 4 ? (h[4] & 127) << 21 | (h[5] & 127) << 14 | (h[6] & 127) << 7 | (h[7] & 127) : be32(h + 4);
        if (len > end - pos) break;
        bool t = ver == 2 ? !memcmp(h, "TT2", 3) : !memcmp(h, "TIT2", 4), a = ver == 2 ? !memcmp(h, "TP1", 3) : !memcmp(h, "TPE1", 4);
        bool pic = ver == 2 ? !memcmp(h, "PIC", 3) : !memcmp(h, "APIC", 4);
        if (t || a) {
            std::string d(std::min<uint32_t>(len, 300), '\0');
            d.resize(fread(&d[0], 1, d.size(), _f));
            (t ? title : artist) = id3Text(d);
        } else if (pic && art.empty() && len <= kMaxArt) {
            readPicture(pos + hl, len, ver);
        }
        pos += hl + len;
    }
}

// Pulls the image bytes out of an ID3 APIC (v2.3/2.4) or PIC (v2.2) frame.
void FileSource::readPicture(uint32_t at, uint32_t len, uint8_t ver) {
    if (len < 8 || len > kMaxArt) return;
    std::string b(len, '\0');
    fseek(_f, at, SEEK_SET);
    b.resize(fread(&b[0], 1, b.size(), _f));
    if (b.size() < 6) return;
    uint8_t enc = (uint8_t)b[0];
    size_t i;
    bool png = false;
    if (ver == 2) {                                 // PIC: enc(1) + 3-char format + type(1)
        std::string fmt = util::lower(b.substr(1, 3));
        png = fmt.find("png") != std::string::npos;
        if (!png && fmt.find("jpg") == std::string::npos && fmt.find("jpeg") == std::string::npos) return;
        i = 5;
    } else {                                        // APIC: enc(1) + MIME(zstr) + type(1)
        size_t z = b.find('\0', 1);
        if (z == std::string::npos) return;
        std::string mime = util::lower(b.substr(1, z - 1));
        png = mime.find("png") != std::string::npos;
        if (!png && mime.find("jpeg") == std::string::npos && mime.find("jpg") == std::string::npos) return;
        i = z + 2;                                  // past MIME null and the 1-byte picture type
    }
    // Skip the description string (encoding-dependent terminator).
    if (enc == 1 || enc == 2) { while (i + 1 < b.size() && !(b[i] == 0 && b[i + 1] == 0)) i += 2; i += 2; }
    else { size_t z = b.find('\0', i); if (z == std::string::npos) return; i = z + 1; }
    if (i >= b.size()) return;
    art.assign(b.begin() + i, b.end());
    artPng = png;
}

// ---- MP3 -------------------------------------------------------------------
bool FileSource::openMp3() {
    // Find a frame header that is followed by a second one.
    std::string b(4096, '\0');
    fseek(_f, _start, SEEK_SET);
    size_t n = fread(&b[0], 1, b.size(), _f);
    auto* p = (const uint8_t*)b.data();
    static const uint16_t kBr[2][15] = {{0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320},
                                        {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160}};
    static const uint16_t kSr[3] = {44100, 48000, 32000};
    auto frame = [&](size_t i, int& br, int& sr, int& spf) -> int {
        if (i + 4 > n || p[i] != 0xFF || (p[i + 1] & 0xE0) != 0xE0) return 0;
        int v = p[i + 1] >> 3 & 3, l = p[i + 1] >> 1 & 3, bi = p[i + 2] >> 4, si = p[i + 2] >> 2 & 3;
        if (v == 1 || l != 1 || bi == 0 || bi == 15 || si == 3) return 0;
        br = kBr[v != 3][bi];
        sr = kSr[si] >> (v == 3 ? 0 : v == 2 ? 1 : 2);
        spf = v == 3 ? 1152 : 576;
        return spf / 8 * br * 1000 / sr + (p[i + 2] >> 1 & 1);
    };
    int br = 0, sr = 0, spf = 0, b2, s2, f2;
    for (size_t i = 0; i + 4 < n; i++) {
        int len = frame(i, br, sr, spf);
        if (!len || (i + len + 4 <= n && !frame(i + len, b2, s2, f2))) continue;
        codec = Codec::Mp3;
        int mono = (p[i + 3] >> 6) == 3, v1 = (p[i + 1] >> 3 & 3) == 3;
        size_t x = i + 4 + (v1 ? (mono ? 17 : 32) : (mono ? 9 : 17));
        _start += i;
        if (x + 12 <= n && (!memcmp(p + x, "Xing", 4) || !memcmp(p + x, "Info", 4)) && (p[x + 7] & 1))
            durationMs = (uint64_t)be32(p + x + 8) * spf * 1000 / sr;
        else durationMs = (uint64_t)(_end - _start) * 8 / br;
        return true;
    }
    return false;
}
void FileSource::openAac() {
    codec = Codec::Aac;
    // Estimate the length from the first 40 frames.
    uint32_t pos = _start, bytes = 0;
    static const uint32_t kR[16] = {96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350, 44100, 44100, 44100};
    int frames = 0, rate = 44100;
    for (; frames < 40; frames++) {
        uint8_t h[7];
        fseek(_f, pos, SEEK_SET);
        if (fread(h, 1, 7, _f) != 7 || h[0] != 0xFF) break;
        uint32_t len = (h[3] & 3) << 11 | h[4] << 3 | h[5] >> 5;
        if (len < 7) break;
        rate = kR[h[2] >> 2 & 15];
        pos += len; bytes += len;
    }
    if (bytes) durationMs = (uint64_t)(_end - _start) * frames * 1024 * 1000 / bytes / rate;
}
bool FileSource::openFlac() {
    codec = Codec::Flac;
    uint32_t pos = _start + 4;
    bool last = false, info = false;
    while (!last) {
        uint8_t h[4];
        fseek(_f, pos, SEEK_SET);
        if (fread(h, 1, 4, _f) != 4) return false;
        last = h[0] & 0x80;
        uint32_t len = be24(h + 1);
        int type = h[0] & 0x7F;
        if (type == 0 && len == 34) {
            memcpy(_head, "fLaC\x80\0\0\x22", 8);
            if (fread(_head + 8, 1, 34, _f) != 34) return false;
            uint32_t rate = _head[18] << 12 | _head[19] << 4 | _head[20] >> 4;
            uint64_t total = (uint64_t)(_head[21] & 15) << 32 | be32(_head + 22);
            if (rate) durationMs = total * 1000 / rate;
            info = true;
        } else if (type == 4) {
            uint8_t w[4];
            auto le = [&]() -> uint32_t { if (fread(w, 1, 4, _f) != 4) return 0; return w[0] | w[1] << 8 | w[2] << 16 | (uint32_t)w[3] << 24; };
            uint32_t v = le();
            fseek(_f, v, SEEK_CUR);
            uint32_t n = le();
            for (uint32_t i = 0; i < n && i < 100; i++) {
                uint32_t l = le();
                std::string s(std::min<uint32_t>(l, 200), '\0');
                if (fread(&s[0], 1, s.size(), _f) != s.size()) break;
                fseek(_f, l - s.size(), SEEK_CUR);
                std::string k = util::lower(s.substr(0, 7));
                if (k.compare(0, 6, "title=") == 0) title = s.substr(6);
                if (k == "artist=") artist = s.substr(7);
            }
        }
        pos += 4 + len;
    }
    // Hand the decoder a minimal header, so embedded cover art never reaches it.
    _headLen = 42;
    _start = pos;
    return info;
}
int FileSource::read(uint8_t* buf, int n) {
    if (_headPos < _headLen) { int k = std::min(n, _headLen - _headPos); memcpy(buf, _head + _headPos, k); _headPos += k; return k; }
    return fread(buf, 1, n, _f);
}
int64_t FileSource::seek(uint32_t ms) {
    if (!durationMs || codec == Codec::Wav || codec == Codec::Flac) return -1;
    if (ms > durationMs) ms = durationMs;
    fseek(_f, _start + (uint64_t)(_end - _start) * ms / durationMs, SEEK_SET);
    return ms;
}

// ---- M4A -------------------------------------------------------------------
uint32_t M4aSource::Table::get(FILE* f, uint32_t i) {
    if (i < base || i >= base + have) {
        uint8_t raw[64 * 8];
        base = i;
        fseek(f, at + i * width, SEEK_SET);
        uint32_t want = std::min<uint32_t>(64, i < count ? count - i : 1);
        have = fread(raw, width, want, f);
        for (uint32_t k = 0; k < have; k++) win[k] = be32(raw + k * width + width - 4);
        if (!have) return 0;
    }
    return win[i - base];
}
bool M4aSource::atom(uint32_t from, uint32_t end, const char* type, uint32_t& body, uint32_t& bodyEnd) {
    for (uint32_t p = from; p + 8 <= end;) {
        uint8_t h[16];
        fseek(_f, p, SEEK_SET);
        if (fread(h, 1, 8, _f) != 8) return false;
        uint64_t len = be32(h);
        uint32_t head = 8;
        if (len == 1) { if (fread(h + 8, 1, 8, _f) != 8) return false; len = (uint64_t)be32(h + 8) << 32 | be32(h + 12); head = 16; }
        if (len == 0) len = end - p;
        if (len < head) return false;
        if (!memcmp(h + 4, type, 4)) { body = p + head; bodyEnd = std::min<uint64_t>(p + len, end); return true; }
        if (p + len > end) return false;
        p += len;
    }
    return false;
}
void M4aSource::tags(uint32_t moov, uint32_t moovEnd) {
    uint32_t a, e;
    if (!atom(moov, moovEnd, "udta", a, e) || !atom(a, e, "meta", a, e)) return;
    if (!atom(a + 4, e, "ilst", a, e)) return;
    const struct { const char* atom; std::string* to; } kTags[] = {{"\251nam", &title}, {"\251ART", &artist}};
    for (auto& t : kTags) {
        uint32_t b, be, d, de;
        if (!atom(a, e, t.atom, b, be) || !atom(b, be, "data", d, de) || de < d + 8) continue;
        std::string s(std::min<uint32_t>(de - d - 8, 300), '\0');
        fseek(_f, d + 8, SEEK_SET);
        s.resize(fread(&s[0], 1, s.size(), _f));
        *t.to = s;
    }
}
bool M4aSource::parse(FILE* f, uint32_t size, std::string& error) {
    _f = f; _end = size;
    codec = Codec::Aac;
    error = "This M4A file could not be read";
    uint32_t moov, moovEnd, stbl = 0, stblEnd = 0;
    if (!atom(0, size, "moov", moov, moovEnd)) return false;
    for (uint32_t p = moov, t, te; !stbl && atom(p, moovEnd, "trak", t, te); p = te) {
        uint32_t m, me, h, he, i, ie;
        uint8_t b[24];
        if (!atom(t, te, "mdia", m, me) || !atom(m, me, "hdlr", h, he)) continue;
        fseek(_f, h, SEEK_SET);
        if (fread(b, 1, 12, _f) != 12 || memcmp(b + 8, "soun", 4)) continue;
        if (!atom(m, me, "mdhd", h, he)) continue;
        fseek(_f, h, SEEK_SET);
        if (fread(b, 1, 24, _f) != 24) continue;
        if (b[0] == 1) {
            uint8_t l[8];
            uint32_t scale = be32(b + 20);
            if (fread(l, 1, 8, _f) == 8 && scale) durationMs = ((uint64_t)be32(l) << 32 | be32(l + 4)) * 1000 / scale;
        } else if (be32(b + 12)) durationMs = (uint64_t)be32(b + 16) * 1000 / be32(b + 12);
        if (atom(m, me, "minf", i, ie)) atom(i, ie, "stbl", stbl, stblEnd);
    }
    if (!stbl) return false;

    uint32_t a, e;
    uint8_t b[12];
    if (!atom(stbl, stblEnd, "stsd", a, e)) return false;
    uint32_t mp4a, mp4aEnd;
    if (!atom(a + 8, e, "mp4a", mp4a, mp4aEnd)) { error = "Only AAC audio is supported in M4A files (not Apple Lossless)"; return false; }
    // esds holds the codec settings; the rate there is the one before SBR doubles it.
    uint32_t es, esEnd;
    bool cfg = false;
    if (atom(mp4a + 28, mp4aEnd, "esds", es, esEnd)) {
        uint8_t d[64];
        fseek(_f, es + 4, SEEK_SET);
        int n = fread(d, 1, std::min<uint32_t>(sizeof d, esEnd - es - 4), _f);
        for (int i = 0; i + 4 < n && !cfg; i++) {
            if (d[i] != 0x05) continue;                  // DecoderSpecificInfo
            int j = i + 1;
            while (j < n && (d[j] & 0x80)) j++;
            if (j - i > 4 || j + 2 >= n || d[j] < 2 || d[j] > 32) continue;
            j++;
            int aot = d[j] >> 3, idx = (d[j] & 7) << 1 | d[j + 1] >> 7, ch = d[j + 1] >> 3 & 15;
            if ((aot == 2 || aot == 5 || aot == 29) && idx < 13 && ch) { _rateIdx = idx; _chans = ch; cfg = true; }
        }
    }
    if (!cfg) return false;
    static const uint32_t kR[13] = {96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350};
    _rate = kR[_rateIdx];

    bool wide = false;
    if (!atom(stbl, stblEnd, "stco", a, e)) { if (!atom(stbl, stblEnd, "co64", a, e)) return false; wide = true; }
    fseek(_f, a + 4, SEEK_SET); if (fread(b, 1, 4, _f) != 4) return false;
    _stco.at = a + 8; _stco.count = be32(b); _stco.width = wide ? 8 : 4;
    if (!atom(stbl, stblEnd, "stsz", a, e)) return false;
    fseek(_f, a + 4, SEEK_SET); if (fread(b, 1, 8, _f) != 8) return false;
    _fixed = be32(b); _samples = _stsz.count = be32(b + 4); _stsz.at = a + 12;
    if (!atom(stbl, stblEnd, "stsc", a, e)) return false;
    fseek(_f, a + 4, SEEK_SET); if (fread(b, 1, 4, _f) != 4) return false;
    _stsc.at = a + 8; _stsc.count = be32(b) * 3;         // first chunk, samples per chunk, description
    if (!_samples || !_stco.count || !_stsc.count) return false;
    tags(moov, moovEnd);
    error.clear();
    return toSample(0);
}
bool M4aSource::toSample(uint32_t s) {
    if (s >= _samples) return false;
    uint32_t seen = 0;
    for (_run = 0; _run < _stsc.count / 3; _run++) {
        uint32_t first = _stsc.get(_f, _run * 3), per = _stsc.get(_f, _run * 3 + 1);
        uint32_t next = _run + 1 < _stsc.count / 3 ? _stsc.get(_f, _run * 3 + 3) : _stco.count + 1;
        if (!per || !first || next <= first) return false;
        uint32_t n = (next - first) * per;
        if (s < seen + n || _run + 1 == _stsc.count / 3) {
            _perChunk = per;
            _chunk = first - 1 + (s - seen) / per;
            _inChunk = (s - seen) % per;
            break;
        }
        seen += n;
    }
    if (_chunk >= _stco.count) return false;
    _off = _stco.get(_f, _chunk);
    for (uint32_t i = s - _inChunk; i < s; i++) _off += sizeOf(i);
    _sample = s;
    _left = sizeOf(s);
    header(_left);
    return true;
}
void M4aSource::header(uint32_t bytes) {
    uint32_t n = bytes + 7;
    _adts[0] = 0xFF; _adts[1] = 0xF1;
    _adts[2] = 1 << 6 | _rateIdx << 2 | (_chans >> 2 & 1);
    _adts[3] = (_chans & 3) << 6 | (n >> 11 & 3);
    _adts[4] = n >> 3; _adts[5] = (n & 7) << 5 | 0x1F; _adts[6] = 0xFC;
    _adtsPos = 0;
}
void M4aSource::nextFrame() {
    _off += sizeOf(_sample);
    if (++_sample >= _samples) return;
    if (++_inChunk >= _perChunk) {
        _inChunk = 0;
        if (++_chunk >= _stco.count) { _sample = _samples; return; }
        if (_run + 1 < _stsc.count / 3 && _chunk + 1 >= _stsc.get(_f, (_run + 1) * 3)) { _run++; _perChunk = _stsc.get(_f, _run * 3 + 1); }
        _off = _stco.get(_f, _chunk);
    }
    _left = sizeOf(_sample);
    header(_left);
}
int M4aSource::read(uint8_t* buf, int n) {
    int got = 0;
    while (got < n && _sample < _samples) {
        if (_adtsPos < 7) { buf[got++] = _adts[_adtsPos++]; continue; }
        int k = std::min<int>(n - got, _left);
        if (k > 0) {
            long want = _off + sizeOf(_sample) - _left;
            if (ftell(_f) != want) fseek(_f, want, SEEK_SET);
            int r = fread(buf + got, 1, k, _f);
            if (r <= 0) { _sample = _samples; break; }
            got += r; _left -= r;
        }
        if (_left == 0) nextFrame();
    }
    return got;
}
int64_t M4aSource::seek(uint32_t ms) {
    uint32_t s = (uint64_t)ms * _rate / 1000 / 1024;
    if (s >= _samples) s = _samples - 1;
    return toSample(s) ? (int64_t)((uint64_t)s * 1024 * 1000 / _rate) : -1;
}

// ---- ICY -------------------------------------------------------------------
int IcyFilter::feed(uint8_t* buf, int n) {
    if (_every <= 0) return n;
    int out = 0;
    for (int i = 0; i < n;) {
        if (_left > 0) {
            int k = std::min(_left, n - i);
            memmove(buf + out, buf + i, k);
            out += k; i += k; _left -= k;
        } else if (_meta < 0) {
            _meta = buf[i++] * 16;
            _text.clear();
            if (!_meta) { _left = _every; _meta = -1; }
        } else {
            int k = std::min(_meta, n - i);
            _text.append((const char*)buf + i, k);
            i += k; _meta -= k;
            if (_meta == 0) {
                _meta = -1; _left = _every;
                size_t a = _text.find("StreamTitle='");
                if (a != std::string::npos) {
                    size_t e = _text.find("';", a + 13);
                    std::string t = _text.substr(a + 13, e == std::string::npos ? e : e - a - 13);
                    t = util::trim(t.c_str());
                    if (!util::validUtf8(t)) t = util::latin1ToUtf8(t);
                    if (t != _title) { _title = t; _new = true; }
                }
            }
        }
    }
    return out;
}
bool IcyFilter::takeTitle(std::string& o) { if (!_new) return false; _new = false; o = _title; return true; }
