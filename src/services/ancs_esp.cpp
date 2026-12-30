#ifdef ESP_PLATFORM
#include "ancs.h"
#include "ble.h"
#include "../core/settings.h"
#include "../hal/hal.h"
#include "../net/jobs.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <host/ble_hs.h>
#include <host/ble_gap.h>
#include <host/ble_gatt.h>
#include <host/ble_uuid.h>
#include <host/ble_sm.h>
#include <host/ble_store.h>
#include <services/gap/ble_svc_gap.h>
#include <os/os_mbuf.h>
#include <Arduino.h>
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <deque>
#include <map>
#include <mutex>
#include <atomic>
#include <cstring>

// Crash breadcrumb across a panic-reboot (see tool_btremote).
RTC_NOINIT_ATTR static uint32_t gAncsMagic;
RTC_NOINIT_ATTR static uint8_t  gAncsStage;
static const uint32_t kMagic = 0xA11C5BEEu;

namespace ancs {
namespace {

// --- ANCS UUIDs, as NimBLE 128-bit (bytes least-significant first) ----------
// Service 7905F431-B5CE-4E99-A40F-4B1E122D00D0
const ble_uuid128_t UUID_ANCS = BLE_UUID128_INIT(
    0xd0,0x00,0x2d,0x12,0x1e,0x4b,0x0f,0xa4,0x99,0x4e,0xce,0xb5,0x31,0xf4,0x05,0x79);
// Notification Source 9FBF120D-6301-42D9-8C58-25E699A21DBD (notify)
const ble_uuid128_t UUID_NS = BLE_UUID128_INIT(
    0xbd,0x1d,0xa2,0x99,0xe6,0x25,0x58,0x8c,0xd9,0x42,0x01,0x63,0x0d,0x12,0xbf,0x9f);
// Control Point 69D1D8F3-45E1-49A8-9821-9BBDFDAAD9D9 (write)
const ble_uuid128_t UUID_CP = BLE_UUID128_INIT(
    0xd9,0xd9,0xaa,0xfd,0xbd,0x9b,0x21,0x98,0xa8,0x49,0xe1,0x45,0xf3,0xd8,0xd1,0x69);
// Data Source 22EAC6E9-24D6-4BB5-BE44-B36ACE7C7BFB (notify)
const ble_uuid128_t UUID_DS = BLE_UUID128_INIT(
    0xfb,0x7b,0x7c,0xce,0x6a,0xb3,0x44,0xbe,0xb5,0x4b,0xd6,0x24,0xe9,0xc6,0xea,0x22);

// --- shared state (guarded by mx) -------------------------------------------
std::mutex mx;
std::atomic<bool> gWant{false};      // user wants ANCS on
std::atomic<bool> gUp{false};        // BLE stack is initialized and owned by us
std::atomic<int>  gState{0};         // 0 off,1 adv,2 connected,3 ready
std::atomic<int>  gVer{0};
std::deque<Note>  gList;             // newest first
std::map<uint32_t,uint8_t> gPendCat; // UID -> category awaiting attributes
std::deque<std::pair<std::string,uint8_t>> gToasts;
std::atomic<bool> gCall{false};
std::string gCallLabel;
bool gSuspended = false;

// connection + handles (radio task only, except conn_handle read in UI)
std::atomic<uint16_t> gConn{BLE_HS_CONN_HANDLE_NONE};
uint16_t hSvcStart = 0, hSvcEnd = 0;
uint16_t hNS = 0, hCP = 0, hDS = 0;        // characteristic value handles
uint16_t hNScccd = 0, hDScccd = 0;         // their CCCDs

const char* gStatus = "Off";
void setStatus(const char* s) { gStatus = s; }
void stage(uint8_t s) { gAncsMagic = kMagic; gAncsStage = s; }

// Diagnostics shown on-screen so lifecycle issues are visible without serial.
std::atomic<int> dConn{0}, dDisc{0}, dReason{0}, dEnc{-9}, dSvc{0}, dChr{0}, dSub{0}, dNS{0}, dDS{0};
std::atomic<int> dWr{0};             // last subscribe-write ATT status
struct ble_gap_event_listener gListener;
bool gListenerReg = false;

void pushNote(Note n) {
    std::lock_guard<std::mutex> l(mx);
    gList.push_front(std::move(n));
    while (gList.size() > 24) gList.pop_back();
    gVer++;
}
void pushToast(const std::string& t, uint8_t cat) {
    std::lock_guard<std::mutex> l(mx);
    gToasts.push_back({t, cat});
    if (gToasts.size() > 6) gToasts.pop_front();
}

// --- forward decls -----------------------------------------------------------
int  gapCb(struct ble_gap_event* ev, void* arg);
void startAdvertising();
int  subWriteCb(uint16_t conn, const struct ble_gatt_error* err, struct ble_gatt_attr* attr, void* arg);

// Ask the phone for a notification's app id, title and message.
void requestAttributes(uint32_t uid) {
    if (!hCP) return;
    uint8_t cmd[12];
    int i = 0;
    cmd[i++] = 0x00;                         // CommandID: GetNotificationAttributes
    cmd[i++] = uid & 0xFF; cmd[i++] = (uid >> 8) & 0xFF;
    cmd[i++] = (uid >> 16) & 0xFF; cmd[i++] = (uid >> 24) & 0xFF;
    cmd[i++] = 0x00;                         // AttributeID 0: AppIdentifier
    cmd[i++] = 0x01; cmd[i++] = 0x20; cmd[i++] = 0x00;   // 1: Title, max 32
    cmd[i++] = 0x03; cmd[i++] = 0x40; cmd[i++] = 0x00;   // 3: Message, max 64
    ble_gattc_write_flat(gConn.load(), hCP, cmd, i, nullptr, nullptr);
}

// --- Data Source parser (GetNotificationAttributes response) ----------------
void onDataSource(const uint8_t* d, int n) {
    if (n < 5 || d[0] != 0x00) return;
    uint32_t uid = d[1] | d[2] << 8 | d[3] << 16 | (uint32_t)d[4] << 24;
    std::string app, title, msg;
    int p = 5;
    while (p + 3 <= n) {
        uint8_t attr = d[p];
        uint16_t len = d[p + 1] | d[p + 2] << 8;
        p += 3;
        if (p + len > n) len = n - p;        // truncated packet: take what we have
        std::string v((const char*)d + p, len);
        p += len;
        if (attr == 0) app = v;
        else if (attr == 1) title = v;
        else if (attr == 3) msg = v;
    }
    uint8_t cat = Other;
    { std::lock_guard<std::mutex> l(mx); auto it = gPendCat.find(uid);
      if (it != gPendCat.end()) { cat = it->second; gPendCat.erase(it); } }

    if (cat == IncomingCall) {
        std::lock_guard<std::mutex> l(mx);
        gCall = true;
        gCallLabel = !title.empty() ? title : (!app.empty() ? app : "Incoming call");
        gVer++;
        return;
    }
    Note note;
    note.uid = uid; note.category = cat; note.app = app;
    note.title = title; note.message = msg; note.at = hal::ms();
    pushNote(note);
    std::string t = !title.empty() ? title : app;
    if (!msg.empty()) { if (!t.empty()) t += ": "; t += msg; }
    if (t.empty()) t = "New notification";
    pushToast(t, cat);
}

// --- Notification Source parser (8-byte events) -----------------------------
void onNotificationSource(const uint8_t* d, int n) {
    if (n < 8) return;
    uint8_t evt = d[0];          // 0 added, 1 modified, 2 removed
    uint8_t cat = d[2];
    uint32_t uid = d[4] | d[5] << 8 | d[6] << 16 | (uint32_t)d[7] << 24;
    if (evt == 2) {              // removed
        if (cat == IncomingCall) { std::lock_guard<std::mutex> l(mx); gCall = false; gVer++; }
        return;
    }
    if (cat == IncomingCall && evt == 0) {   // ring immediately, refine label when attrs arrive
        std::lock_guard<std::mutex> l(mx);
        gCall = true; if (gCallLabel.empty()) gCallLabel = "Incoming call"; gVer++;
    }
    { std::lock_guard<std::mutex> l(mx); gPendCat[uid] = cat; }
    requestAttributes(uid);
}

// --- GATT discovery chain ----------------------------------------------------
void writeCccd(uint16_t cccd, int step) {
    uint8_t v[2] = {0x01, 0x00};
    dSub++;
    ble_gattc_write_flat(gConn.load(), cccd, v, 2, subWriteCb, (void*)(intptr_t)step);
}
// Subscribe NS, then (on its write completing) DS - one GATT op at a time.
int subWriteCb(uint16_t conn, const struct ble_gatt_error* err, struct ble_gatt_attr* attr, void* arg) {
    int step = (int)(intptr_t)arg;
    if (err) dWr = err->status;
    if (step == 0 && hDScccd) writeCccd(hDScccd, 1);
    else { gState = 3; setStatus("Ready"); }
    return 0;
}
void beginSubscribe() {
    if (hNScccd) writeCccd(hNScccd, 0);
    else if (hDScccd) writeCccd(hDScccd, 1);
    else setStatus("No CCCD found");
}
int dscCb(uint16_t ch, const struct ble_gatt_error* err, uint16_t chrValHandle,
          const struct ble_gatt_dsc* dsc, void* arg) {
    if (err && err->status == 0 && dsc) {
        if (ble_uuid_u16(&dsc->uuid.u) == 0x2902) {       // CCCD, assign by handle position
            if (dsc->handle > hDS) hDScccd = dsc->handle;
            else if (dsc->handle > hNS) hNScccd = dsc->handle;
        }
    } else if (err && err->status == BLE_HS_EDONE) {
        beginSubscribe();                                  // one sweep done; subscribe in order
    }
    return 0;
}
int chrCb(uint16_t ch, const struct ble_gatt_error* err, const struct ble_gatt_chr* chr, void* arg) {
    if (err && err->status == 0 && chr) {
        if (ble_uuid_cmp(&chr->uuid.u, &UUID_NS.u) == 0) { hNS = chr->val_handle; dChr++; }
        else if (ble_uuid_cmp(&chr->uuid.u, &UUID_CP.u) == 0) { hCP = chr->val_handle; dChr++; }
        else if (ble_uuid_cmp(&chr->uuid.u, &UUID_DS.u) == 0) { hDS = chr->val_handle; dChr++; }
    } else if (err && err->status == BLE_HS_EDONE) {
        // One descriptor sweep across the whole service (two concurrent GATT
        // procedures are illegal - the second returns EBUSY).
        ble_gattc_disc_all_dscs(ch, hNS, hSvcEnd, dscCb, nullptr);
    }
    return 0;
}
int svcCb(uint16_t ch, const struct ble_gatt_error* err, const struct ble_gatt_svc* svc, void* arg) {
    if (err && err->status == 0 && svc) {
        hSvcStart = svc->start_handle; hSvcEnd = svc->end_handle; dSvc++;
    } else if (err && err->status == BLE_HS_EDONE) {
        if (hSvcStart) ble_gattc_disc_all_chrs(ch, hSvcStart, hSvcEnd, chrCb, nullptr);
        else { setStatus("No ANCS - allow notifications on iPhone"); }
    }
    return 0;
}

// --- GAP events --------------------------------------------------------------
int gapCb(struct ble_gap_event* ev, void* arg) {
    switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (ev->connect.status == 0) {
            if (gConn == ev->connect.conn_handle) return 0;   // dedupe (listener + adv cb)
            gConn = ev->connect.conn_handle;
            dConn++;
            hSvcStart = hSvcEnd = hNS = hCP = hDS = hNScccd = hDScccd = 0;
            gState = 2; setStatus("Pairing\xE2\x80\xA6");
            ble_gattc_exchange_mtu(gConn.load(), nullptr, nullptr);
            ble_gap_security_initiate(gConn.load());   // ask iPhone to bond
        } else {
            startAdvertising();                         // connection failed, re-advertise
        }
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        if (gConn == BLE_HS_CONN_HANDLE_NONE) return 0;        // dedupe
        dDisc++; dReason = ev->disconnect.reason;
        gConn = BLE_HS_CONN_HANDLE_NONE;
        hSvcStart = hSvcEnd = hNS = hCP = hDS = hNScccd = hDScccd = 0;
        { std::lock_guard<std::mutex> l(mx); gCall = false; gPendCat.clear(); gVer++; }
        if (gWant && !gSuspended) startAdvertising();
        return 0;
    case BLE_GAP_EVENT_ENC_CHANGE:
        dEnc = ev->enc_change.status;
        if (ev->enc_change.status == 0 && !hSvcStart) {  // bonded + encrypted, once
            setStatus("Finding notifications\xE2\x80\xA6");
            ble_gattc_disc_svc_by_uuid(gConn.load(), &UUID_ANCS.u, svcCb, nullptr);
        }
        return 0;
    case BLE_GAP_EVENT_NOTIFY_RX: {
        uint16_t h = ev->notify_rx.attr_handle;
        if (h != hNS && h != hDS) return 0;
        int len = OS_MBUF_PKTLEN(ev->notify_rx.om);
        if (len <= 0 || len > 512) return 0;
        uint8_t buf[512];
        if (os_mbuf_copydata(ev->notify_rx.om, 0, len, buf) != 0) return 0;
        if (h == hNS) { dNS++; onNotificationSource(buf, len); }
        else { dDS++; onDataSource(buf, len); }
        return 0;
    }
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        // A stale bond from a previous session: drop it and pair again.
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(ev->repeat_pairing.conn_handle, &desc) == 0)
            ble_store_util_delete_peer(&desc.peer_id_addr);
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    default: return 0;
    }
}

void startAdvertising() {
    ble_gap_adv_stop();
    // Security: Just Works bonding so iOS exposes ANCS after pairing.
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    // Advertising payload: flags + complete name + 128-bit ANCS solicitation.
    // All in the main packet (30 bytes) so iOS shows "m5puter" without a scan
    // response and knows we want its notifications.
    static const char* kName = "m5puter";
    int nl = strlen(kName);
    uint8_t adv[31]; int a = 0;
    adv[a++] = 2;  adv[a++] = 0x01; adv[a++] = 0x06;          // Flags: LE General + BR/EDR off
    adv[a++] = nl + 1; adv[a++] = 0x09; memcpy(adv + a, kName, nl); a += nl;  // Complete name
    adv[a++] = 17; adv[a++] = 0x15;                            // 128-bit Service Solicitation
    memcpy(adv + a, UUID_ANCS.value, 16); a += 16;
    stage(4);
    ble_gap_adv_set_data(adv, a);

    uint8_t own = 0;
    ble_hs_id_infer_auto(0, &own);
    struct ble_gap_adv_params p; memset(&p, 0, sizeof p);
    p.conn_mode = BLE_GAP_CONN_MODE_UND;
    p.disc_mode = BLE_GAP_DISC_MODE_GEN;
    stage(5);
    // Events are handled by the global listener (gapCb); adv cb is a no-op so a
    // connection taken over by the shim's path is still seen by us.
    int rc = ble_gap_adv_start(own, nullptr, BLE_HS_FOREVER, &p,
                               [](struct ble_gap_event*, void*) { return 0; }, nullptr);
    if (rc == 0) { gState = 1; setStatus("Waiting for iPhone\xE2\x80\xA6"); gAncsMagic = 0; }
    else { gState = 0; setStatus("Advertise failed"); }
}

void setupJob() {
    delay(250);                              // let any prior teardown settle
    if (!gUp) {
        size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT);
        if (largest < 20000 || hal::freeHeap() < 48000) {
            setStatus("Low memory - reboot first"); gState = 0; gAncsMagic = 0; return;
        }
        stage(1); ble::release();
        stage(2); BLEDevice::init("m5puter");
        // A proper peripheral: register + start the standard GAP/GATT services
        // so iOS can discover us and complete pairing (ANCS won't flow without).
        stage(6);
        BLEDevice::createServer();
        ble_svc_gap_device_name_set("m5puter");
        ble_gatts_start();
        // Global GAP listener: receives connect / enc / notify for every
        // connection, even one the shim's server path owns.
        if (!gListenerReg) { ble_gap_event_listener_register(&gListener, gapCb, nullptr); gListenerReg = true; }
        gUp = true;
    }
    stage(3);
    startAdvertising();
}

} // namespace

void begin() {
    if (gAncsMagic != kMagic) gAncsStage = 0;   // clean boot
    gWant = settings::getInt("ancs_on", 0) != 0;
    if (gWant) { gSuspended = false; jobs::run([] { setupJob(); }); }
}
void enable(bool on) {
    gWant = on; settings::setInt("ancs_on", on ? 1 : 0);
    if (on) { gSuspended = false; jobs::run([] { setupJob(); }); }
    else {
        jobs::run([] {
            ble_gap_adv_stop();
            if (gConn != BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(gConn.load(), BLE_ERR_REM_USER_CONN_TERM);
            BLEDevice::deinit(false);
            gUp = false; gState = 0; setStatus("Off"); gAncsMagic = 0;
        });
    }
}
void forgetPairings() {
    jobs::run([] { ble_store_clear(); });    // wipe stored bonds so iOS can re-pair clean
}
bool enabled() { return gWant; }
int  state() { return gState; }
const char* status() { return gStatus; }
uint8_t crashStage() { return (gAncsMagic == kMagic) ? gAncsStage : 0; }
std::string debug() {
    char b[110];
    snprintf(b, sizeof b, "con%d dis%d rsn%d enc%d wr%d / svc%d chr%d sub%d / ns%d ds%d",
             dConn.load(), dDisc.load(), dReason.load(), dEnc.load(), dWr.load(),
             dSvc.load(), dChr.load(), dSub.load(), dNS.load(), dDS.load());
    return b;
}

void tick() {}   // events are delivered on the radio task; UI reads via list()/poll

std::vector<Note> list() { std::lock_guard<std::mutex> l(mx); return {gList.begin(), gList.end()}; }
int  version() { return gVer; }
void clear() { std::lock_guard<std::mutex> l(mx); gList.clear(); gVer++; }

bool callRinging() { return gCall; }
std::string callLabel() { std::lock_guard<std::mutex> l(mx); return gCallLabel; }
void dismissCall() { gCall = false; gVer++; }

bool popToast(std::string& text, uint8_t& cat) {
    std::lock_guard<std::mutex> l(mx);
    if (gToasts.empty()) return false;
    text = gToasts.front().first; cat = gToasts.front().second;
    gToasts.pop_front();
    return true;
}

void suspend() {
    if (!gWant) return;
    gSuspended = true;
    jobs::run([] {
        ble_gap_adv_stop();
        if (gConn != BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(gConn.load(), BLE_ERR_REM_USER_CONN_TERM);
        BLEDevice::deinit(false);            // fully release so the scanner/remote own BLE
        gUp = false; gState = 0; setStatus("Paused");
    });
}
void resume() {
    if (!gWant || !gSuspended) return;
    gSuspended = false;
    jobs::run([] { setupJob(); });
}

}
#endif
