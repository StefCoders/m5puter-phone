#include "http.h"
#include "../core/util.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>

std::string Http::header(const char* n) const { for (auto& h : _res) if (strcasecmp(h.first.c_str(), n) == 0) return h.second; return ""; }
void Http::close() { if (_sock) _sock->close(); _sock.reset(); _peer.clear(); _pos = _len = 0; _done = true; }

int Http::raw(char* buf, int n) {
    if (_pos < _len) { int k = _len - _pos < n ? _len - _pos : n; memcpy(buf, _buf + _pos, k); _pos += k; return k; }
    if (!_sock) return -1;
    int r = _sock->read(buf, n, timeoutMs);
    if (r == 0) { _error = "the server stopped responding"; return -1; }
    return r < 0 ? 0 : r;             // 0 = closed by the server
}
bool Http::lineIn(std::string& out) {
    out.clear();
    while (out.size() < 4096) {
        if (_pos >= _len) {
            _pos = _len = 0;
            int r = _sock ? _sock->read(_buf, sizeof _buf, timeoutMs) : -1;
            if (r <= 0) return false;
            _len = r;
        }
        char c = _buf[_pos++];
        if (c == '\n') { if (!out.empty() && out.back() == '\r') out.pop_back(); return true; }
        out += c;
    }
    return false;
}
bool Http::once(const char* method, const std::string& url, const Headers& hs, const std::string& body) {
    bool tls = util::startsWith(url, "https://");
    if (!tls && !util::startsWith(url, "http://")) return fail("the address must start with http");
    size_t hostAt = tls ? 8 : 7, slash = url.find_first_of("/?", hostAt);
    std::string host = url.substr(hostAt, slash - hostAt), path = slash == std::string::npos ? "/" : url.substr(slash);
    if (path[0] == '?') path = "/" + path;
    size_t frag = path.find('#');
    if (frag != std::string::npos) path.resize(frag);
    size_t at = host.rfind('@');
    if (at != std::string::npos) host = host.substr(at + 1);
    std::string name = host;
    int port = tls ? 443 : 80;
    size_t colon = host.rfind(':');
    if (colon != std::string::npos) { port = atoi(host.c_str() + colon + 1); name = host.substr(0, colon); }
    if (name.empty()) return fail("the address has no server name");

    std::string peer = (tls ? "s" : "p") + name + ":" + std::to_string(port), req = std::string(method) + " " + path + " HTTP/1.1\r\nHost: " + host + "\r\n";
    bool agent = false;
    for (auto& h : hs) { req += h.first + ": " + h.second + "\r\n"; agent |= strcasecmp(h.first.c_str(), "User-Agent") == 0; }
    if (!agent) req += "User-Agent: m5puter/2.0\r\n";
    if (!body.empty() || strcmp(method, "GET")) req += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    req += "Accept: */*\r\n\r\n";

    bool reuse = _sock && _peer == peer && _keep && _done && _sock->connected();
    std::string line;
    for (int attempt = 0;; attempt++) {
        if (!reuse) {
            close();
            _sock = Socket::create();
            if (!_sock->connect(name, port, tls)) return fail("could not reach " + name);
            _peer = peer;
        }
        _pos = _len = 0;
        if (_sock->write(req.data(), req.size()) && (body.empty() || _sock->write(body.data(), body.size())) && lineIn(line)) break;
        // The server may have dropped an idle connection: a GET can safely go again on a new one.
        if (!reuse || attempt || strcmp(method, "GET")) return fail("no answer from " + name);
        reuse = false;
    }
    _res.clear(); _chunked = false; _left = -1; _done = false; _url = url;
    size_t sp = line.find(' ');
    _status = sp == std::string::npos ? 0 : atoi(line.c_str() + sp + 1);
    if (!_status) return fail("unexpected answer from " + name);
    _keep = util::startsWith(line, "HTTP/1.1");
    while (true) {
        if (!lineIn(line)) return fail("the answer was cut short");
        if (line.empty()) break;
        size_t c = line.find(':');
        if (c == std::string::npos) continue;
        std::string k = line.substr(0, c), v = util::trim(line.substr(c + 1));
        if (strcasecmp(k.c_str(), "Transfer-Encoding") == 0 && util::lower(v).find("chunked") != std::string::npos) _chunked = true;
        if (strcasecmp(k.c_str(), "Content-Length") == 0) _left = atoll(v.c_str());
        if (strcasecmp(k.c_str(), "Connection") == 0) _keep = util::lower(v) != "close";
        if (_res.size() < 40) _res.push_back({k, v});
    }
    if (_chunked) _left = 0;
    if (_status == 204 || _status == 304) { _left = 0; _chunked = false; }
    if (!_chunked && _left == 0) _done = true;
    return true;
}
bool Http::request(const char* method, const std::string& url0, const Headers& h, const std::string& body) {
    std::string url = url0;
    _error.clear();
    for (int hop = 0; hop < 6; hop++) {
        if (!once(method, url, h, body)) return false;
        if (_status == 301 || _status == 302 || _status == 303 || _status == 307 || _status == 308) {
            std::string loc = header("Location");
            if (loc.empty()) return fail("bad redirect");
            size_t scheme = url.find("://"), root = url.find('/', scheme + 3);
            std::string origin = url.substr(0, root);
            if (util::startsWith(loc, "//")) loc = url.substr(0, scheme + 1) + loc;
            else if (loc[0] == '/') loc = origin + loc;
            else if (loc.find("://") == std::string::npos) loc = url.substr(0, url.rfind('/') + 1) + loc;
            // Never carry credentials to another server.
            if (loc.compare(0, origin.size(), origin) != 0) for (auto& x : h) if (strcasecmp(x.first.c_str(), "Authorization") == 0) return fail("redirected to another site");
            close();
            url = loc;
            continue;
        }
        if (_status >= 200 && _status < 300) return true;
        _error = _status == 401 || _status == 403 ? "access denied (" + std::to_string(_status) + ")"
               : _status == 404 ? "not found (404)" : "server error " + std::to_string(_status);
        return false;
    }
    return fail("too many redirects");
}
int Http::read(char* buf, int n) {
    if (_done) return 0;
    if (_chunked && _left == 0) {
        std::string l;
        if (!lineIn(l)) return -1;
        if (l.empty() && !lineIn(l)) return -1;          // CRLF after the previous chunk
        _left = strtoll(l.c_str(), nullptr, 16);
        if (_left == 0) { while (lineIn(l) && !l.empty()) {} _done = true; return 0; }
    }
    if (_left > 0 && n > _left) n = (int)_left;
    int r = raw(buf, n);
    if (r < 0) return -1;
    if (r == 0) { bool early = _left > 0 || _chunked; close(); return early ? -1 : 0; }
    if (_left > 0) { _left -= r; if (_left == 0 && !_chunked) _done = true; }
    return r;
}
bool Http::readAll(std::string& out, size_t max) {
    out.clear();
    char b[512];
    int n;
    while ((n = read(b, sizeof b)) > 0) { out.append(b, n); if (out.size() > max) { close(); return false; } }
    return n == 0;
}
void Http::drain() { char b[256]; int budget = 32768, n; while (!_done && budget > 0 && (n = read(b, sizeof b)) > 0) budget -= n; if (!_done) close(); }
