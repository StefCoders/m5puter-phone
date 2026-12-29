#pragma once
// RAM coordination for the one-TLS-at-a-time, no-PSRAM reality of this board.
//
// A TLS session needs two contiguous 16 KB mbedTLS record buffers, and the
// prebuilt SDK gives no way to shrink them. Alongside a radio decoder + Wi-Fi a
// fragmented heap often can't produce them, and on a critically low heap the
// Wi-Fi/TLS stack can abort the whole device rather than fail. So:
//  - leaving the radio page stops the stream (see radio app), freeing its RAM;
//  - tlsTake/tlsGive still serialise TLS to one session at a time, and an HTTPS
//    stream yields its slot to a waiter (gTlsWaiters) as a backstop;
//  - heapCanTls() lets a connect bail out cleanly instead of crashing when the
//    contiguous RAM for a session simply isn't there.
#include <cstdint>
#include <atomic>
namespace net {
    extern std::atomic<int> gTlsWaiters;   // callers blocked acquiring the TLS token
    bool tlsTake(uint32_t waitMs);         // acquire the one TLS token (false on timeout)
    void tlsGive();                        // release it
    bool heapCanTls();                     // enough contiguous RAM to open a TLS session?
    void netBusy(bool on);                 // bracket every connection; frees/recaptures the TLS reservation
    void netReserveBoot();                 // grab the reservation once from the clean boot heap
    int tlsReservedKB();                    // KB currently held in reserve for TLS (0 while in use)
}
