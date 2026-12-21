#pragma once

// On boards with PSRAM, TLS (mbedTLS) takes its buffers from PSRAM instead of
// the internal RAM it uses by default in Arduino-ESP32. Each TLS session needs
// about 40 KB; Remote access keeps several open (NetBird: management, signal,
// relay), which the internal RAM can't hold next to the web server. Call once,
// at boot, before any TLS connection.
void tlsMemoryInPsram();
