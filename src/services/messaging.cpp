#include "messaging.h"
#include <ArduinoJson.h>
#include "../core/settings.h"
#include "../core/storage.h"
#include "../core/util.h"
#include "../net/http.h"
#include "../net/wifi.h"
#include <memory>
#include <stdlib.h>

namespace messaging {

static std::vector<Account> gAccounts;
static std::vector<long long> gCursor;        // per-account poll cursor
static std::unique_ptr<Http> http;
// Messaging shares one TLS slot with the radio (see net/tlsgate.h). Keep-alive
// would pin that slot open between polls and starve an HTTPS stream, so every
// send/poll closes its connection on the way out, freeing the slot at once.
namespace { struct HttpCloser { Http* h; ~HttpCloser() { if (h) h->close(); } }; }

// ---- kind metadata -------------------------------------------------------
struct KindInfo { Kind kind; const char* key; const char* name; const char* tag; bool recv; bool target; const char* primary; const char* targetLbl; };
static const KindInfo kKinds[] = {
    { Kind::DiscordHook, "discord",  "Discord webhook", "Webhook - send only", false, false, "Webhook URL", "" },
    { Kind::SlackHook,   "slack",    "Slack webhook",   "Webhook - send only", false, false, "Webhook URL", "" },
    { Kind::Webhook,     "webhook",  "Generic webhook", "JSON POST - send only", false, false, "POST URL", "" },
    { Kind::Telegram,    "telegram", "Telegram bot",    "Bot - two-way",       true,  true,  "Bot token", "Chat ID" },
    { Kind::Ntfy,        "ntfy",     "ntfy topic",      "Pub/sub - two-way",   true,  true,  "Server URL", "Topic" },
};
static const KindInfo& info(Kind k) { for (auto& i : kKinds) if (i.kind == k) return i; return kKinds[0]; }
const char* kindName(Kind k) { return info(k).name; }
const char* kindTag(Kind k) { return info(k).tag; }
bool canReceive(Kind k) { return info(k).recv; }
bool needsTarget(Kind k) { return info(k).target; }
const char* targetLabel(Kind k) { return info(k).targetLbl; }
const char* primaryLabel(Kind k) { return info(k).primary; }
int kindCount() { return (int)(sizeof kKinds / sizeof kKinds[0]); }
Kind kindAt(int i) { return kKinds[i < 0 || i >= kindCount() ? 0 : i].kind; }

// ---- config file ---------------------------------------------------------
// /phone/messaging.txt, one account per line:  type | name | a | b
static std::string path() { return "/phone/messaging.txt"; }

void reload() {
    gAccounts.clear();
    std::string txt;
    storage::readAll(path(), txt, 8192);
    size_t i = 0;
    while (i < txt.size()) {
        size_t nl = txt.find('\n', i);
        std::string line = txt.substr(i, nl == std::string::npos ? std::string::npos : nl - i);
        i = nl == std::string::npos ? txt.size() : nl + 1;
        line = util::trim(line);
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> f;
        size_t p = 0;
        while (true) {
            size_t bar = line.find('|', p);
            f.push_back(util::trim(line.substr(p, bar == std::string::npos ? std::string::npos : bar - p)));
            if (bar == std::string::npos) break;
            p = bar + 1;
        }
        if (f.size() < 3) continue;
        Account acc;
        bool known = false;
        for (auto& ki : kKinds) if (f[0] == ki.key) { acc.kind = ki.kind; known = true; break; }
        if (!known) continue;
        acc.name = f[1];
        acc.a = f[2];
        acc.b = f.size() > 3 ? f[3] : "";
        if (acc.a.empty()) continue;
        gAccounts.push_back(acc);
    }
    gCursor.assign(gAccounts.size(), -1);
}

const std::vector<Account>& accounts() {
    static bool once = false;
    if (!once) { once = true; reload(); }
    return gAccounts;
}

static const char* keyOf(Kind k) { return info(k).key; }

void append(const Account& a) {
    accounts();
    std::string txt;
    storage::readAll(path(), txt, 8192);
    if (!txt.empty() && txt.back() != '\n') txt += '\n';
    txt += std::string(keyOf(a.kind)) + " | " + a.name + " | " + a.a;
    if (!a.b.empty()) txt += " | " + a.b;
    txt += '\n';
    storage::makeDirs("/phone");
    storage::writeAll(path(), txt);
    reload();
}

void removeAt(int idx) {
    accounts();
    if (idx < 0 || idx >= (int)gAccounts.size()) return;
    std::string txt;
    for (int i = 0; i < (int)gAccounts.size(); i++) {
        if (i == idx) continue;
        auto& a = gAccounts[i];
        txt += std::string(keyOf(a.kind)) + " | " + a.name + " | " + a.a;
        if (!a.b.empty()) txt += " | " + a.b;
        txt += '\n';
    }
    storage::writeAll(path(), txt);
    reload();
}

// ---- URL + body builders (pure) -----------------------------------------
namespace detail {

static std::string tgBase() { return settings::get("telegram_api", "https://api.telegram.org"); }
static std::string trimSlash(std::string s) { while (!s.empty() && s.back() == '/') s.pop_back(); return s; }

std::string sendUrl(const Account& a) {
    switch (a.kind) {
        case Kind::DiscordHook:
        case Kind::SlackHook:
        case Kind::Webhook:   return a.a;
        case Kind::Telegram:  return tgBase() + "/bot" + a.a + "/sendMessage";
        case Kind::Ntfy:      return trimSlash(a.a) + "/" + a.b;
    }
    return a.a;
}

std::string sendBody(const Account& a, const std::string& text, std::string& ct) {
    ct = "application/json";
    JsonDocument d;
    switch (a.kind) {
        case Kind::DiscordHook: d["content"] = text; break;
        case Kind::SlackHook:   d["text"] = text; break;
        case Kind::Webhook:     d["text"] = text; d["content"] = text; break;
        case Kind::Telegram:    d["chat_id"] = a.b; d["text"] = text; break;
        case Kind::Ntfy:        ct = "text/plain"; return text;
    }
    std::string out;
    serializeJson(d, out);
    return out;
}

std::string pollUrl(const Account& a, long long cursor) {
    if (a.kind == Kind::Telegram) {
        std::string u = tgBase() + "/bot" + a.a + "/getUpdates?timeout=0&limit=20&allowed_updates=%5B%22message%22%5D";
        if (cursor >= 0) u += "&offset=" + std::to_string(cursor);
        return u;
    }
    if (a.kind == Kind::Ntfy) {
        std::string u = trimSlash(a.a) + "/" + a.b + "/json?poll=1";
        u += cursor > 0 ? "&since=" + std::to_string(cursor) : "&since=12h";
        return u;
    }
    return "";
}

bool parseInbound(Kind kind, const std::string& body, const std::string& chatFilter,
                  std::vector<Msg>& out, long long& cursor) {
    if (kind == Kind::Telegram) {
        JsonDocument d;
        if (deserializeJson(d, body)) return false;
        if (!(d["ok"] | false)) return false;
        for (JsonObject u : d["result"].as<JsonArray>()) {
            long long id = u["update_id"] | 0;
            if (id >= cursor) cursor = id + 1;
            JsonObject m = u["message"];
            if (m.isNull()) continue;
            const char* txt = m["text"] | "";
            if (!*txt) continue;
            if (!chatFilter.empty()) {
                std::string cid = m["chat"]["id"].is<long long>() ? std::to_string((long long)m["chat"]["id"]) : (m["chat"]["id"] | "");
                if (cid != chatFilter) continue;
            }
            Msg msg;
            msg.author = m["from"]["first_name"] | (m["from"]["username"] | "?");
            msg.text = txt;
            util::utf8Truncate(msg.text, 700);
            out.push_back(msg);
        }
        return true;
    }
    if (kind == Kind::Ntfy) {
        size_t i = 0;
        while (i < body.size()) {
            size_t nl = body.find('\n', i);
            std::string line = body.substr(i, nl == std::string::npos ? std::string::npos : nl - i);
            i = nl == std::string::npos ? body.size() : nl + 1;
            line = util::trim(line);
            if (line.empty()) continue;
            JsonDocument d;
            if (deserializeJson(d, line)) continue;
            long long t = d["time"] | 0;
            if (t >= cursor) cursor = t + 1;
            if (std::string(d["event"] | "") != "message") continue;
            const char* txt = d["message"] | "";
            if (!*txt) continue;
            Msg msg;
            const char* title = d["title"] | "";
            msg.author = *title ? title : "ntfy";
            msg.text = txt;
            util::utf8Truncate(msg.text, 700);
            out.push_back(msg);
        }
        return true;
    }
    return false;
}
}  // namespace detail

// ---- networked send / poll ----------------------------------------------
static bool ok2xx(int s) { return s >= 200 && s < 300; }

bool send(const Account& a, const std::string& text, std::string& err) {
    if (util::trim(text).empty()) { err = "Nothing to send"; return false; }
    if (!wifi::ensure()) { err = "Could not connect to Wi-Fi"; return false; }
    if (!http) http.reset(new Http);
    HttpCloser hc{http.get()};
    std::string ct, body = detail::sendBody(a, text, ct);
    Http::Headers h = { { "Content-Type", ct }, { "User-Agent", "m5puter/2.0" } };
    if (!http->request("POST", detail::sendUrl(a), h, body)) { err = kindName(a.kind) + std::string(": ") + http->error(); return false; }
    int s = http->status();
    http->drain();
    if (!ok2xx(s)) {
        err = s == 401 || s == 403 ? "The server rejected the token or URL"
            : s == 404 ? "That webhook or chat was not found"
            : s == 429 ? "Rate limited - slow down" : kindName(a.kind) + std::string(" returned ") + std::to_string(s);
        return false;
    }
    return true;
}

bool poll(int idx, std::vector<Msg>& out, std::string& err) {
    accounts();
    if (idx < 0 || idx >= (int)gAccounts.size()) return false;
    const Account& a = gAccounts[idx];
    if (!canReceive(a.kind)) return true;
    if (!wifi::ensure()) { err = "Could not connect to Wi-Fi"; return false; }
    if (!http) http.reset(new Http);
    HttpCloser hc{http.get()};
    long long cur = gCursor[idx];
    if (!http->request("GET", detail::pollUrl(a, cur), { { "User-Agent", "m5puter/2.0" } }, "")) { err = http->error(); return false; }
    if (!ok2xx(http->status())) { err = kindName(a.kind) + std::string(" returned ") + std::to_string(http->status()); http->drain(); return false; }
    std::string body;
    http->readAll(body, 32768);
    long long newCur = cur;
    if (!detail::parseInbound(a.kind, body, a.kind == Kind::Telegram ? a.b : "", out, newCur)) { err = "Could not read the reply"; return false; }
    gCursor[idx] = newCur;
    return true;
}
}  // namespace messaging
