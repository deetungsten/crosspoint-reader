#pragma once

#include "KoboSyncConfig.h"

#if CROSSPOINT_KOBO_SYNC

#include <cstdint>
#include <string>

#include "KoboCatalog.h"
#include "KoboSyncTypes.h"

// HTTP client for calibre-web's Kobo integration.
//
// Routes (all under <endpoint>/kobo/<auth-token>):
//   GET  /v1/library/sync                incremental catalog feed
//   GET  /v1/library/<uuid>/metadata     fresh download link
//   GET  /v1/library/<uuid>/state        reading position
//   PUT  /v1/library/<uuid>/state        upload reading position
//   GET  /<uuid>/<w>/<h>/false/image.jpg cover image
class KoboSyncClient {
 public:
  enum Error {
    OK = 0,
    NO_CREDENTIALS,
    NETWORK_ERROR,
    AUTH_FAILED,
    SERVER_ERROR,
    JSON_ERROR,
    NOT_FOUND,
    LOW_MEMORY,
    CANCELLED,
    STORAGE_ERROR,
  };

  struct SyncStats {
    uint16_t books = 0;
    uint16_t readingStates = 0;
    uint16_t tags = 0;
    uint16_t pages = 0;
  };

  // Called while a request is in flight, so a caller can abort without owning
  // the blocking network call. C function pointer keeps this allocation-free on
  // the C3's small heap.
  using CancelPredicate = bool (*)(void*);

  // Pull every page of the incremental feed into `catalog`. The new sync token
  // is persisted only after the whole paging sequence succeeds, so an
  // interrupted sync repeats the same page set next time.
  static Error syncCatalog(KoboCatalog& catalog, SyncStats& stats, CancelPredicate cancelPredicate = nullptr,
                           void* cancelContext = nullptr, uint32_t requestTimeoutMs = 0, uint32_t totalBudgetMs = 0);

  static Error fetchMetadata(const std::string& contentId, kobo::Metadata& out,
                             CancelPredicate cancelPredicate = nullptr, void* cancelContext = nullptr);
  static Error fetchReadingState(const std::string& contentId, kobo::ReadingState& out,
                                 CancelPredicate cancelPredicate = nullptr, void* cancelContext = nullptr);
  // When existingState is null the current server state is fetched first so an
  // existing ContentSourceProgressPercent can be preserved; without one the
  // whole-book progress is sent as the documented fallback.
  static Error putReadingState(const std::string& contentId, float progressPercent, kobo::ReadStatus status,
                               const std::string& location, CancelPredicate cancelPredicate = nullptr,
                               void* cancelContext = nullptr, const kobo::ReadingState* existingState = nullptr);
  // Uploads a position queued by the reader on close. Flushed after a
  // successful catalog sync so leaving a book never blocks on TLS.
  static Error flushPendingProgress(CancelPredicate cancelPredicate = nullptr, void* cancelContext = nullptr);

  static const char* errorString(Error error);

  static int lastHttpCode;
};

#endif  // CROSSPOINT_KOBO_SYNC
