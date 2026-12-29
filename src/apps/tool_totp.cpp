#include "tools.h"
#include "../core/storage.h"
#include "../core/util.h"
#include "../hal/hal.h"
#include <vector>
#include <string.h>
#include <stdio.h>

// A TOTP authenticator (RFC 6238, SHA-1, 6 digits, 30 s). SHA-1/HMAC are
// implemented here so it needs no crypto library and stays testable on the PC.
// Secrets are kept in /totp/accounts.txt on the card (one "name\tsecret" line).
namespace {
void sha1(const uint8_t* data, size_t len, uint8_t out[20]) {
  uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
  uint64_t ml = (uint64_t)len * 8;
  std::vector<uint8_t> m(data, data + len);
  m.push_back(0x80);
  while (m.size() % 64 != 56) m.push_back(0);
  for (int i = 7; i >= 0; i--) m.push_back((ml >> (i * 8)) & 0xFF);
  for (size_t off = 0; off < m.size(); off += 64) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++)
      w[i] = (m[off + i * 4] << 24) | (m[off + i * 4 + 1] << 16) | (m[off + i * 4 + 2] << 8) | m[off + i * 4 + 3];
    for (int i = 16; i < 80; i++) { uint32_t v = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]; w[i] = (v << 1) | (v >> 31); }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
      uint32_t f, k;
      if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
      else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
      else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
      else { f = b ^ c ^ d; k = 0xCA62C1D6; }
      uint32_t t = ((a << 5) | (a >> 27)) + f + e + k + w[i];
      e = d; d = c; c = (b << 30) | (b >> 2); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
  }
  for (int i = 0; i < 5; i++) { out[i * 4] = h[i] >> 24; out[i * 4 + 1] = h[i] >> 16; out[i * 4 + 2] = h[i] >> 8; out[i * 4 + 3] = h[i]; }
}
void hmac_sha1(const uint8_t* key, size_t kl, const uint8_t* msg, size_t ml, uint8_t out[20]) {
  uint8_t k[64] = { 0 };
  if (kl > 64) sha1(key, kl, k); else memcpy(k, key, kl);
  uint8_t ipad[64], opad[64];
  for (int i = 0; i < 64; i++) { ipad[i] = k[i] ^ 0x36; opad[i] = k[i] ^ 0x5c; }
  std::vector<uint8_t> inner(ipad, ipad + 64); inner.insert(inner.end(), msg, msg + ml);
  uint8_t ih[20]; sha1(inner.data(), inner.size(), ih);
  std::vector<uint8_t> outer(opad, opad + 64); outer.insert(outer.end(), ih, ih + 20);
  sha1(outer.data(), outer.size(), out);
}
std::vector<uint8_t> base32(const std::string& s) {
  std::vector<uint8_t> out; int buf = 0, bits = 0;
  for (char c : s) {
    int v;
    if (c >= 'A' && c <= 'Z') v = c - 'A';
    else if (c >= 'a' && c <= 'z') v = c - 'a';
    else if (c >= '2' && c <= '7') v = c - '2' + 26;
    else continue;
    buf = (buf << 5) | v; bits += 5;
    if (bits >= 8) { bits -= 8; out.push_back((buf >> bits) & 0xFF); }
  }
  return out;
}
}

// Exposed for the test harness.
std::string totpCode(const std::string& secret, int64_t epoch) {
  auto key = base32(secret);
  if (key.empty()) return "------";
  uint64_t T = (uint64_t)(epoch / 30);
  uint8_t msg[8];
  for (int i = 7; i >= 0; i--) { msg[i] = T & 0xFF; T >>= 8; }
  uint8_t h[20];
  hmac_sha1(key.data(), key.size(), msg, 8, h);
  int o = h[19] & 0x0F;
  uint32_t bin = ((h[o] & 0x7F) << 24) | (h[o + 1] << 16) | (h[o + 2] << 8) | h[o + 3];
  char b[8]; snprintf(b, sizeof b, "%06u", (unsigned)(bin % 1000000));
  return b;
}

class TotpTool : public Tool {
  struct Acct { std::string name, secret; };
  std::vector<Acct> _acc;
  List _list;

  static std::string file() { return "/totp/accounts.txt"; }
  void load() {
    _acc.clear();
    std::string body;
    if (storage::readAll(file(), body, 8192)) {
      size_t a = 0;
      while (a < body.size()) {
        size_t e = body.find('\n', a);
        if (e == std::string::npos) e = body.size();
        std::string line = body.substr(a, e - a);
        size_t tab = line.find('\t');
        if (tab != std::string::npos) _acc.push_back({ util::trim(line.substr(0, tab)), util::trim(line.substr(tab + 1)) });
        a = e + 1;
      }
    }
    _list.setCount(_acc.size());
  }
  void save() {
    std::string body;
    for (auto& a : _acc) body += a.name + "\t" + a.secret + "\n";
    storage::makeDirs("/totp");
    storage::writeAll(file(), body);
  }
public:
  const char* name() const override { return "Authenticator"; }
  Icon icon() const override { return Icon::Lock; }
  const char* blurb() const override { return "2FA codes (TOTP)"; }
  const char* help() const override { return "A\tAdd account\nX\tRemove\nDel\tBack\n"; }
  bool animating() const override { return true; }
  void open() override { load(); }
  void tick() override { shell::dirty(); }
  bool key(const Key& k) override {
    if (_list.key(k, _list.rowsIn(112))) return true;
    if (k.is('a')) {
      shell::Prompt pn; pn.title = "Account name"; pn.hint = "e.g. GitHub"; pn.maxLen = 40;
      shell::prompt(pn, [this](const std::string& nm) {
        std::string name = util::trim(nm);
        if (name.empty()) return;
        shell::Prompt ps; ps.title = "Secret key"; ps.hint = "base32"; ps.maxLen = 128; ps.secret = true;
        shell::prompt(ps, [this, name](const std::string& sec) {
          std::string s = util::trim(sec);
          if (base32(s).empty()) { shell::toast("That secret isn't valid base32", Icon::TriangleAlert); return; }
          _acc.push_back({ name, s }); _list.setCount(_acc.size()); save();
        });
      });
      return true;
    }
    if (k.is('x') && _list.sel >= 0 && _list.sel < (int)_acc.size()) {
      int i = _list.sel;
      shell::confirm("Remove account?", _acc[i].name, "Remove", [this, i] {
        _acc.erase(_acc.begin() + i); _list.setCount(_acc.size()); save();
      });
      return true;
    }
    if (k.code == K::Back) return false;
    return true;
  }
  void draw(Gfx& g) override {
    int64_t now = hal::epoch();
    if (!now) { ui::empty(g, Icon::Clock, "Waiting for time", "Codes need the clock. Join Wi-Fi so it can sync."); return; }
    if (_acc.empty()) { ui::empty(g, Icon::Lock, "No accounts", "Press A to add one with its base32 secret."); return; }
    int secsLeft = 30 - (int)(now % 30);
    _list.rowH = 30;
    _list.draw(g, shell::TOP + 2, 108, [&](int i) {
      Row r;
      std::string code = totpCode(_acc[i].secret, now);
      r.title = code.substr(0, 3) + " " + code.substr(3);
      r.sub = _acc[i].name;
      r.right = std::to_string(secsLeft) + "s";
      r.icon = Icon::Lock;
      return r;
    });
    g.rect(0, Gfx::H - 2, Gfx::W * secsLeft / 30, 2, secsLeft <= 5 ? TH.bad : TH.accent);
  }
};
Tool* totpTool() { static TotpTool t; return &t; }
