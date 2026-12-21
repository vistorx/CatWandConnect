#include "tls_memory.h"

#include <esp_heap_caps.h>
#include <mbedtls/platform.h>

#include "../log.h"

namespace {

void* psramCalloc(size_t count, size_t size) {
  void* block = heap_caps_calloc(count, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  // PSRAM full: fall back to the internal RAM, as mbedTLS did before.
  if (block == nullptr) block = heap_caps_calloc(count, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return block;
}

void psramFree(void* block) { heap_caps_free(block); }

}  // namespace

void tlsMemoryInPsram() {
  if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) == 0) return;
  if (mbedtls_platform_set_calloc_free(psramCalloc, psramFree) == 0) logLine("TLS buffers in PSRAM");
}
