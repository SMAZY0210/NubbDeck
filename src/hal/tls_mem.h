// HTTPS (mbedTLS) memory: large blocks in PSRAM, so a fetch doesn't need a big free block of
// internal RAM. Call first thing in setup(), before any connection is made.
#pragma once

void tlsMemBegin();
