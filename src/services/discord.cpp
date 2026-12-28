#include "discord.h"
#include <ArduinoJson.h>
#include "../core/settings.h"
#include "../core/tz.h"
#include "../core/util.h"
#include "../hal/hal.h"
#include "../net/http.h"
#include "../net/jobs.h"
#include "../net/wifi.h"
#include <algorithm>
#include <functional>
#include <memory>
#include <stdlib.h>
#include <string.h>

namespace discord {
static constexpr size_t kKeep = 40, kMaxChannels = 80;
static std::vector<Channel> chans;
static std::vector<Message> msgs;
static int cur = -1, ver = 0;
static bool working = false;
static std::string err, me, meId;
static uint32_t polledAt = 0, pollGap = 4000, quietSince = 0;
static std::unique_ptr<Http> http;        // used only inside jobs

bool configured() { return !settings::get("discord_token").empty(); }
const std::vector<Channel>& channels() { return chans; }
const std::vector<Message>& messages() { return msgs; }
int current() { return cur; }
bool loading() { return working; }
std::string error() { return err; }
std::string botName() { return me; }
int version() { return ver; }

struct In {                                // feeds ArduinoJson from the socket
    Http& h;
    char buf[256];
    int pos = 0, len = 0;
    int peek() { if (pos >= len) { len = h.read(buf, sizeof buf); pos = 0; if (len <= 0) { len = 0; return -1; } } return (uint8_t)buf[pos]; }
    int read() { int c = peek(); if (c >= 0) pos++; return c; }
    size_t readBytes(char* o, size_t n) { size_t i = 0; for (int c; i < n && (c = read()) >= 0; i++) o[i] = (char)c; return i; }
};
// Reads a JSON array one object at a time, so only one is ever in memory.
static bool eachObject(Http& h, const JsonDocument& filter, const std::function<void(JsonDocument&)>& fn) {
    In in{h, {}, 0, 0};
    int c;
    auto next = [&] { do c = in.read(); while (c == ' ' || c == '\n' || c == '\r' || c == '\t'); return c; };
    if (next() != '[') return false;
    while (true) {
        do c = in.peek(); while ((c == ' ' || c == '\n') && in.read() >= 0);
        if (c == ']') { in.read(); break; }
        JsonDocument doc;
        if (deserializeJson(doc, in, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(20))) return false;
        fn(doc);
        next();
        if (c == ']') break;
        if (c != ',') return false;
    }
    h.drain();
    return true;
}
static std::string base() { return settings::get("discord_api", "https://discord.com/api/v10"); }

struct Call { std::string token, base; };
static Call call() { return {settings::get("discord_token"), base()}; }
static bool api(const Call& c, const char* method, const std::string& path, const std::string& body, std::string& error, uint32_t* retryMs = nullptr) {
    if (!wifi::ensure()) { error = "Could not connect to Wi-Fi"; return false; }
    if (!http) http.reset(new Http);
    Http::Headers h = {{"Authorization", "Bot " + c.token}, {"User-Agent", "DiscordBot (https://github.com/StefCoders/m5puter-phone, 2.0)"}};
    if (!body.empty()) h.push_back({"Content-Type", "application/json"});
    if (http->request(method, c.base + path, h, body)) return true;
    int s = http->status();
    if (s == 429 && retryMs) *retryMs = (uint32_t)(atof(http->header("Retry-After").c_str()) * 1000) + 1000;
    error = s == 401 ? "Discord did not accept the bot token" : s == 403 ? "The bot is not allowed to do that here"
          : s == 429 ? "Discord asked us to slow down" : "Discord: " + http->error();
    http->drain();
    return false;
}

static int64_t parseTime(const char* s) {
    Civil c;
    if (!s || sscanf(s, "%d-%d-%dT%d:%d:%d", &c.year, &c.month, &c.day, &c.hour, &c.min, &c.sec) != 6) return 0;
    return tz::secondsOf(c);
}
static std::string readable(const std::string& s, JsonDocument& d) {
    std::string o;
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '<') {
            size_t e = s.find('>', i);
            if (e != std::string::npos && e - i < 60) {
                std::string t = s.substr(i + 1, e - i - 1);
                if (t.size() > 1 && t[0] == '@' && t[1] != '&') {
                    std::string id = t.substr(t[1] == '!' ? 2 : 1), name = "someone";
                    for (JsonObject m : d["mentions"].as<JsonArray>()) if (id == (m["id"] | "")) name = m["global_name"] | (m["username"] | "someone");
                    o += "@" + name; i = e + 1; continue;
                }
                if (t[0] == '#' || t[0] == '@') { o += t[0] == '#' ? "#channel" : "@role"; i = e + 1; continue; }
                size_t a = t.find(':'), b = t.rfind(':');
                if (a != std::string::npos && b > a && (t[0] == ':' || t[0] == 'a')) { o += t.substr(a, b - a + 1); i = e + 1; continue; }
            }
        }
        uint32_t cp = util::utf8At(s, i);
        size_t n = util::utf8Next(s, i);
        // The fonts hold no emoji, so the common ones become text and the rest a mark.
        if (cp >= 0x1F000) {
            static const struct { uint32_t cp; const char* t; } kMap[] = {
                {0x1F600, ":D"}, {0x1F601, ":D"}, {0x1F602, "xD"}, {0x1F603, ":D"}, {0x1F604, ":D"}, {0x1F605, ":')"}, {0x1F606, "xD"}, {0x1F609, ";)"},
                {0x1F60A, ":)"}, {0x1F60D, "<3"}, {0x1F60E, "B)"}, {0x1F618, ":*"}, {0x1F61B, ":P"}, {0x1F61C, ";P"}, {0x1F622, ":'("}, {0x1F62D, ":'("},
                {0x1F62E, ":o"}, {0x1F642, ":)"}, {0x1F641, ":("}, {0x1F643, "(:"}, {0x1F44D, "+1"}, {0x1F44E, "-1"}, {0x1F494, "</3"}, {0x1F499, "<3"}, {0x1F923, "xD"}};
            const char* r = cp >= 0x1F3FB && cp <= 0x1F3FF ? "" : "\xE2\x80\xA2";
            for (auto& m : kMap) if (m.cp == cp) r = m.t;
            o += r;
        } else if (cp == 0x2764) o += "<3";
        else if (cp != 0xFE0F && cp != 0x200D) o.append(s, i, n - i);
        i = n;
    }
    return o;
}
static Message toMessage(JsonDocument& d) {
    Message m;
    m.id = d["id"] | "";
    m.author = d["author"]["global_name"] | (d["author"]["username"] | "?");
    m.mine = !meId.empty() && meId == (d["author"]["id"] | "");
    m.text = readable(d["content"] | "", d);
    m.time = parseTime(d["timestamp"] | "");
    size_t files = d["attachments"].size();
    if (files) m.text += (m.text.empty() ? "" : "\n") + std::string("[") + std::to_string(files) + (files == 1 ? " file]" : " files]");
    if (m.text.empty()) m.text = d["embeds"].size() ? "[link preview]" : "[no text]";
    util::utf8Truncate(m.text, 700);
    return m;
}
static JsonDocument messageFilter() {
    JsonDocument f;
    f["id"] = f["content"] = f["timestamp"] = true;
    f["author"]["id"] = f["author"]["username"] = f["author"]["global_name"] = true;
    f["mentions"][0]["id"] = f["mentions"][0]["username"] = f["mentions"][0]["global_name"] = true;
    f["attachments"][0]["id"] = true;
    f["embeds"][0]["type"] = true;
    return f;
}

void loadChannels() {
    if (working || !configured()) return;
    working = true; err.clear(); ver++;
    struct R { std::vector<Channel> c; std::string e, name, id; };
    auto r = std::make_shared<R>();
    Call c = call();
    jobs::run([=] {
        if (!api(c, "GET", "/users/@me", "", r->e)) return;
        std::string body;
        JsonDocument d;
        if (!http->readAll(body, 8192) || deserializeJson(d, body)) { r->e = "Discord sent an answer we could not read"; return; }
        r->name = d["username"] | "bot"; r->id = d["id"] | "";
        if (!api(c, "GET", "/users/@me/guilds", "", r->e)) return;
        std::vector<std::pair<std::string, std::string>> servers;
        JsonDocument gf; gf["id"] = gf["name"] = true;
        if (!eachObject(*http, gf, [&](JsonDocument& g) { if (servers.size() < 10) servers.push_back({g["id"] | "", g["name"] | ""}); })) { r->e = "Could not read the server list"; return; }
        JsonDocument cf; cf["id"] = cf["name"] = cf["type"] = cf["position"] = true;
        for (auto& s : servers) {
            if (!api(c, "GET", "/guilds/" + s.first + "/channels", "", r->e)) return;
            std::vector<std::pair<int, Channel>> found;
            eachObject(*http, cf, [&](JsonDocument& x) {
                int t = x["type"] | -1;
                if ((t == 0 || t == 5) && found.size() + r->c.size() < kMaxChannels) found.push_back({x["position"] | 0, {x["id"] | "", x["name"] | "", s.second}});
            });
            std::stable_sort(found.begin(), found.end(), [](const std::pair<int, Channel>& a, const std::pair<int, Channel>& b) { return a.first < b.first; });
            for (auto& f : found) r->c.push_back(f.second);
        }
        if (servers.empty()) r->e = "Invite the bot to a server first";
    }, [=] {
        working = false; ver++;
        err = r->e;
        if (!r->id.empty()) { me = r->name; meId = r->id; }
        if (err.empty()) chans = std::move(r->c);
    });
}
static void fetch() {
    if (working || cur < 0) return;
    working = true; ver++;
    struct R { std::vector<Message> m; std::string e; uint32_t wait = 0; };
    auto r = std::make_shared<R>();
    Call c = call();
    std::string id = chans[cur].id, after = msgs.empty() ? "" : msgs.back().id;
    int forChannel = cur;
    jobs::run([=] {
        std::string p = "/channels/" + id + "/messages?limit=" + (after.empty() ? "20" : "30&after=" + after);
        if (api(c, "GET", p, "", r->e, &r->wait)
            && !eachObject(*http, messageFilter(), [&](JsonDocument& d) { r->m.push_back(toMessage(d)); }))
            r->e = "Could not read the messages";
        if (http) http->close();           // always release the shared TLS slot when the job ends
    }, [=] {
        working = false; ver++;
        polledAt = hal::ms();
        if (cur != forChannel) return;
        err = r->e;
        // Check less often while the channel is quiet: 4 s at first, up to 20 s.
        if (!r->m.empty()) quietSince = hal::ms();
        uint32_t q = hal::ms() - quietSince;
        pollGap = r->wait ? r->wait : q < 60000 ? 4000 : q < 300000 ? 10000 : 20000;
        for (size_t i = r->m.size(); i-- > 0;) {        // newest first on the wire
            bool have = false;
            for (auto& x : msgs) have |= x.id == r->m[i].id;
            if (!have) msgs.push_back(std::move(r->m[i]));
        }
        if (msgs.size() > kKeep) msgs.erase(msgs.begin(), msgs.end() - kKeep);
    });
}
void openChannel(int i) { cur = i; msgs.clear(); err.clear(); quietSince = hal::ms(); working = false; wifi::hold(2, true); fetch(); }
void closeChannel() { cur = -1; msgs.clear(); err.clear(); wifi::hold(2, false); }
void poll() { if (cur >= 0 && !working && hal::ms() - polledAt > pollGap) fetch(); }
void send(const std::string& text) {
    if (cur < 0) return;
    struct R { std::string e; };
    auto r = std::make_shared<R>();
    Call c = call();
    std::string id = chans[cur].id;
    JsonDocument d;
    d["content"] = text;
    d["allowed_mentions"]["parse"].to<JsonArray>().add("users");
    std::string body;
    serializeJson(d, body);
    jobs::run([=] { if (api(c, "POST", "/channels/" + id + "/messages", body, r->e)) http->drain(); if (http) http->close(); },
              [=] { if (!r->e.empty()) { err = "Not sent. " + r->e; ver++; } else { quietSince = hal::ms(); polledAt = 0; pollGap = 0; fetch(); } });
}
void disconnect() { closeChannel(); jobs::run([] { http.reset(); }); }
}
