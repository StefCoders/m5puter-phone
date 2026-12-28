// Checks for the parts that do not need the device. Without arguments it runs
// the built-in checks; the subcommands let scripts compare against other tools.
#include <math.h>
#include <string.h>
#include <iostream>
#include "../src/audio/source.h"
#include "../src/core/tz.h"
#include "../src/core/util.h"
#include "../src/net/http.h"
#include "../src/services/ir_codes.h"
#include "../src/audio/eq.h"
#include <vector>
#include <math.h>
#include "../src/services/ics.h"
#include "../src/services/messaging.h"

static int failed = 0;
#define CHECK(x) do { if (!(x)) { failed++; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static std::vector<Event> parse(const std::string& body, int64_t from, int64_t to, size_t step = 7) {
    std::string s = "BEGIN:VCALENDAR\r\n" + body + "END:VCALENDAR\r\n";
    IcsReader r(from, to, 0, 500);
    for (size_t i = 0; i < s.size(); i += step) r.feed(s.data() + i, std::min(step, s.size() - i));
    return r.finish();
}
static int64_t utc(int y, int mo, int d, int h = 0, int mi = 0) { Civil c; c.year = y; c.month = mo; c.day = d; c.hour = h; c.min = mi; return tz::secondsOf(c); }

static void unit() {
    const char* uk = tz::posixFor("Europe/London"); const char* ro = tz::posixFor("Europe/Bucharest"); const char* syd = tz::posixFor("Australia/Sydney");
    CHECK(tz::offsetAt(uk, utc(2026, 7, 1)) == 3600 && tz::offsetAt(uk, utc(2026, 12, 28)) == 0);
    CHECK(tz::offsetAt(uk, utc(2026, 3, 29, 0, 59)) == 0 && tz::offsetAt(uk, utc(2026, 3, 29, 1, 0)) == 3600);
    CHECK(tz::offsetAt(uk, utc(2026, 10, 25, 0, 59)) == 3600 && tz::offsetAt(uk, utc(2026, 10, 25, 1, 0)) == 0);
    CHECK(tz::offsetAt(ro, utc(2026, 7, 1)) == 10800 && tz::offsetAt(syd, utc(2026, 1, 1)) == 39600 && tz::offsetAt(syd, utc(2026, 7, 1)) == 36000);
    CHECK(tz::civilOf(utc(2026, 12, 28)).weekday == 1);
    CHECK(tz::civilOf(-1).year == 1969 && tz::civilOf(-1).sec == 59);

    // A weekly event keeps its wall-clock time across the clock change.
    auto e = parse("BEGIN:VEVENT\r\nUID:a\r\nDTSTART;TZID=Europe/London:20261015T090000\r\nDTEND;TZID=Europe/London:20261015T100000\r\nRRULE:FREQ=WEEKLY\r\nSUMMARY:Long\r\n  title\\, folded\r\nEND:VEVENT\r\n", utc(2026, 10, 20), utc(2026, 10, 31));
    CHECK(e.size() == 2 && e[0].start == utc(2026, 10, 22, 8) && e[1].start == utc(2026, 10, 29, 9) && e[0].title == "Long title, folded");
    // Moved and cancelled occurrences, and EXDATE.
    e = parse("BEGIN:VEVENT\r\nUID:b\r\nDTSTART:20261201T100000Z\r\nDTEND:20261201T110000Z\r\nRRULE:FREQ=DAILY;COUNT=5\r\nEXDATE:20261202T100000Z\r\nSUMMARY:S\r\nEND:VEVENT\r\n"
              "BEGIN:VEVENT\r\nUID:b\r\nRECURRENCE-ID:20261203T100000Z\r\nDTSTART:20261203T150000Z\r\nDTEND:20261203T160000Z\r\nSUMMARY:Moved\r\nEND:VEVENT\r\n"
              "BEGIN:VEVENT\r\nUID:b\r\nRECURRENCE-ID:20261204T100000Z\r\nDTSTART:20261204T100000Z\r\nSTATUS:CANCELLED\r\nEND:VEVENT\r\n", utc(2026, 11, 1), utc(2027, 1, 1));
    CHECK(e.size() == 3 && e[1].title == "Moved" && e[1].start == utc(2026, 12, 3, 15) && e[2].start == utc(2026, 12, 5, 10));
    // An alarm inside an event must not overwrite its fields.
    e = parse("BEGIN:VEVENT\r\nUID:c\r\nDTSTART;VALUE=DATE:20261231\r\nSUMMARY:Real\r\nBEGIN:VALARM\r\nSUMMARY:Alarm\r\nDURATION:PT5M\r\nEND:VALARM\r\nEND:VEVENT\r\n", utc(2026, 12, 1), utc(2027, 1, 5));
    CHECK(e.size() == 1 && e[0].title == "Real" && e[0].allDay && e[0].end - e[0].start == 86400);
    CHECK(parse("garbage\r\nBEGIN:VEVENT\r\nDTSTART:xx\r\nRRULE:FREQ=\r\nEND:VEVENT\r\nEND:VEVENT\r\nDTSTART:\r\n", 0, 1).empty());

    IcyFilter f;
    std::string s = "AAAA";
    std::string m = "StreamTitle='It's \xE9t\xE9 - Song';StreamUrl='';"; m.resize((m.size() + 15) / 16 * 16);
    s += (char)(m.size() / 16) + m + "BBBB" + std::string(1, '\0') + "CCCC" + std::string(1, '\0');
    for (size_t step : {1u, 3u, 100u}) {
        f = IcyFilter(); f.reset(4);
        std::string out, t;
        for (size_t i = 0; i < s.size(); i += step) { std::string c = s.substr(i, step); int n = f.feed((uint8_t*)&c[0], c.size()); out += c.substr(0, n); }
        CHECK(out == "AAAABBBBCCCC" && f.takeTitle(t) && t == "It's \xC3\xA9t\xC3\xA9 - Song" && !f.takeTitle(t));
    }
    CHECK(util::naturalCompare("Track 2", "track 10") < 0 && util::naturalCompare("a", "B") < 0);
    CHECK(util::validUtf8("P\xC4\x83""durea") && !util::validUtf8("\xE9t") && util::validUtf8("ok\xC8\x99"));
    std::string cut = "ab\xC8\x99"; util::utf8Truncate(cut, 3); CHECK(cut == "ab");
    CHECK(util::clock(3753000) == "1:02:33" && util::clock(187000) == "3:07");

    // IR waveforms (the device only transmits these, so they are checked here).
    IrSignal nec = ir::encode({IrProto::Nec, 0x04, 0x08});
    CHECK(nec.carrierHz == 38000 && nec.us.size() == 67 && nec.us[0] == 9000 && nec.us[1] == 4500);
    CHECK(nec.us[2] == 560 && nec.us[3] == 560 && nec.us[7] == 1690 && nec.us.back() == 560);   // address bit2 of 0x04 is a 1
    IrSignal necx = ir::encode({IrProto::Nec, 0x20DF, 0x10});
    CHECK(necx.us.size() == 67);                                   // 16-bit address, no complement
    IrSignal sam = ir::encode({IrProto::Samsung, 0x07, 0x02});
    CHECK(sam.us.size() == 67 && sam.us[0] == 4500 && sam.us[1] == 4500);
    IrSignal sony = ir::encode({IrProto::Sony, 0x01, 0x15});
    CHECK(sony.carrierHz == 40000 && sony.repeats == 3 && sony.us.size() == 25 && sony.us[0] == 2400 && sony.us[1] == 600);
    IrSignal rc5 = ir::encode({IrProto::Rc5, 0x00, 0x0C});
    int rsum = 0; for (auto u : rc5.us) rsum += u;
    CHECK(rc5.carrierHz == 36000 && rc5.repeats == 2 && rc5.us.size() >= 10 && rsum > 20000 && rsum < 26000);
    int rn, pn; ir::remotes(rn); ir::powerCodes(pn);
    CHECK(rn == 4 && pn > 15);

    // Equaliser: a bass boost must raise a low tone, a treble cut lower a high one.
    auto rms = [](const int16_t* b, int n) { double s = 0; for (int i = 0; i < n; i++) s += (double)b[i] * b[i]; return sqrt(s / n); };
    auto tone = [](float f, std::vector<int16_t>& v, int n, int sr) { v.resize(n); for (int i = 0; i < n; i++) v[i] = (int16_t)lrintf(8000 * sinf(2 * (float)M_PI * f * i / sr)); };
    const int EN = 8000, ESR = 44100;
    std::vector<int16_t> lo; tone(110, lo, EN, ESR);
    eq::setGains(8, 0, 0); eq::reset();
    std::vector<int16_t> lob = lo; eq::process(lob.data(), EN, ESR);
    CHECK(rms(lob.data() + 2500, 4000) > rms(lo.data() + 2500, 4000) * 1.25);
    std::vector<int16_t> hi; tone(6500, hi, EN, ESR);
    eq::setGains(0, 0, -8); eq::reset();
    std::vector<int16_t> hic = hi; eq::process(hic.data(), EN, ESR);
    CHECK(rms(hic.data() + 2500, 4000) < rms(hi.data() + 2500, 4000) * 0.8);
    // Flat EQ leaves the signal untouched.
    eq::setGains(0, 0, 0);
    CHECK(!eq::active());
    std::vector<int16_t> flat = lo; eq::process(flat.data(), EN, ESR);
    CHECK(flat == lo);

    // --- messaging transports ---
    {
        using namespace messaging;
        std::string ct, b;
        Account dh{Kind::DiscordHook, "D", "https://discord.com/api/webhooks/1/abc", ""};
        b = detail::sendBody(dh, "hi <there>", ct);
        CHECK(detail::sendUrl(dh) == dh.a && ct == "application/json" && b.find("\"content\"") != std::string::npos && b.find("hi <there>") != std::string::npos);
        Account sh{Kind::SlackHook, "S", "https://hooks.slack.com/x", ""};
        b = detail::sendBody(sh, "yo", ct); CHECK(b.find("\"text\"") != std::string::npos);
        Account tg{Kind::Telegram, "T", "123:ABC", "555"};
        CHECK(detail::sendUrl(tg).find("/bot123:ABC/sendMessage") != std::string::npos);
        b = detail::sendBody(tg, "hey", ct); CHECK(b.find("\"chat_id\"") != std::string::npos && b.find("555") != std::string::npos);
        CHECK(detail::pollUrl(tg, 42).find("offset=42") != std::string::npos && detail::pollUrl(tg, 42).find("getUpdates") != std::string::npos);
        Account nt{Kind::Ntfy, "N", "https://ntfy.sh/", "mytopic"};
        CHECK(detail::sendUrl(nt) == "https://ntfy.sh/mytopic");
        b = detail::sendBody(nt, "ping", ct); CHECK(ct == "text/plain" && b == "ping");
        CHECK(detail::pollUrl(nt, 0).find("/mytopic/json?poll=1") != std::string::npos);

        std::vector<Msg> out; long long cur = -1;
        std::string tgBody = "{\"ok\":true,\"result\":[{\"update_id\":10,\"message\":{\"text\":\"hello\",\"from\":{\"first_name\":\"Al\"},\"chat\":{\"id\":555}}},{\"update_id\":11,\"message\":{\"text\":\"skip\",\"from\":{\"first_name\":\"Bo\"},\"chat\":{\"id\":999}}}]}";
        CHECK(detail::parseInbound(Kind::Telegram, tgBody, "555", out, cur));
        CHECK(out.size() == 1 && out[0].text == "hello" && out[0].author == "Al" && cur == 12);

        std::vector<Msg> out2; long long cur2 = 0;
        std::string ntBody = "{\"id\":\"x\",\"time\":100,\"event\":\"open\"}\n{\"id\":\"y\",\"time\":101,\"event\":\"message\",\"message\":\"hi there\",\"title\":\"Srv\"}\n";
        CHECK(detail::parseInbound(Kind::Ntfy, ntBody, "", out2, cur2));
        CHECK(out2.size() == 1 && out2[0].text == "hi there" && out2[0].author == "Srv" && cur2 == 102);
    }
}
int main(int argc, char** argv) {
    std::string cmd = argc > 1 ? argv[1] : "";
    if (cmd == "ics") {                    // ics <file> <from> <to> [zone]
        if (argc > 5) tz::setLocal(argv[5]);
        IcsReader r(atoll(argv[3]), atoll(argv[4]), 0, 100000);
        FILE* f = fopen(argv[2], "rb");
        char b[113]; size_t n;
        while ((n = fread(b, 1, sizeof b, f)) > 0) r.feed(b, n);
        for (auto& e : r.finish()) printf("%lld %lld %s\n", (long long)e.start, (long long)e.end, e.title.c_str());
    } else if (cmd == "demux") {           // demux <in> <out> [seek ms]
        std::string err;
        auto s = FileSource::open(argv[2], err);
        if (!s) { printf("error: %s\n", err.c_str()); return 1; }
        printf("codec=%d ms=%u title=%s artist=%s\n", (int)s->codec, (unsigned)s->durationMs, s->title.c_str(), s->artist.c_str());
        if (argc > 4) printf("seek=%lld\n", (long long)s->seek(atoi(argv[4])));
        FILE* o = fopen(argv[3], "wb");
        uint8_t b[777]; int n;
        while ((n = s->read(b, sizeof b)) > 0) fwrite(b, 1, n, o);
        fclose(o);
    } else if (cmd == "http") {
        Http h;
        h.timeoutMs = 2000;
        for (int i = 2; i < argc; i++) {
            std::string body;
            bool ok = h.get(argv[i], {{"Icy-MetaData", "1"}, {"Authorization", "x"}});
            bool all = ok && h.readAll(body, 1 << 20);
            printf("%d %d %d %zu %08x %s\n", ok, all, h.status(), body.size(), (unsigned)util::hash(body), h.error().c_str());
        }
    } else { unit(); printf(failed ? "%d checks failed\n" : "all checks passed\n", failed); }
    fflush(stdout);
    _Exit(failed ? 1 : 0);
}
