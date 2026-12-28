#pragma once
// One TLS session barely fits in RAM beside the audio decoder on this no-PSRAM
// board: each mbedTLS session needs two fixed 16 KB record buffers, and the
// prebuilt SDK gives no way to shrink them. So TLS is gated to one session at a
// time. An HTTPS radio stream holds the token while it plays and releases it
// the moment a foreground request (messaging) needs it, then reconnects - the
// alternative is that the second TLS allocation fails and the request can't
// even resolve its host. HTTP streams never take the token, so messaging works
// alongside them freely.
#include <cstdint>
#include <atomic>
namespace net {
    extern std::atomic<int> gTlsWaiters;   // callers currently blocked acquiring TLS
    bool tlsTake(uint32_t waitMs);         // acquire the one TLS token (false on timeout)
    void tlsGive();                        // release it
}
