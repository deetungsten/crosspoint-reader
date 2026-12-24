#pragma once

#include "KoboSyncConfig.h"

#if CROSSPOINT_KOBO_SYNC

#include <cstring>

#include "KoboCatalog.h"
#include "KoboSyncTypes.h"

namespace kobo {

inline void copyCatalogField(char* dst, const size_t cap, const char* src, const size_t len) {
  if (cap == 0) return;
  size_t n = len < cap - 1 ? len : cap - 1;
  if (n < len) {
    while (n > 0 && (static_cast<unsigned char>(src[n]) & 0xC0) == 0x80) n--;
  }
  memcpy(dst, src, n);
  dst[n] = '\0';
}

inline bool readingStateIsNotOlder(const uint32_t entryModified, const uint32_t rowModified) {
  return rowModified == 0 || entryModified >= rowModified;
}

// Applies one book/reading-state feed entry to the catalog. A NewEntitlement
// may repeat an id already present as a tag stub or an earlier reading state,
// so the first-sync fast path only applies to a truly empty catalog and append
// itself is idempotent.
inline bool mergeCatalogEntry(KoboCatalog& catalog, const FeedEntry& entry, bool& catalogWasEmpty) {
  if (catalogWasEmpty && catalog.count() > 0) catalogWasEmpty = false;

  KoboBookRecord record;
  const bool isNewBook = entry.kind == EntryKind::Book && entry.isNew && catalogWasEmpty;
  const bool exists = !isNewBook && catalog.findByContentId(entry.contentId, record);
  if (!exists) {
    record = KoboBookRecord{};
    copyCatalogField(record.contentId, sizeof(record.contentId), entry.contentId, strlen(entry.contentId));
  }

  if (entry.kind == EntryKind::Book) {
    if (entry.title[0] != '\0') copyCatalogField(record.title, sizeof(record.title), entry.title, strlen(entry.title));
    if (entry.author[0] != '\0') {
      copyCatalogField(record.author, sizeof(record.author), entry.author, strlen(entry.author));
    }
    if (entry.series[0] != '\0') {
      copyCatalogField(record.series, sizeof(record.series), entry.series, strlen(entry.series));
    }
    if (entry.isNew) record.flags |= kobo_flags::NEW_SINCE_SYNC;
    if (entry.isRemoved) {
      record.flags |= kobo_flags::REMOVED;
    } else {
      record.flags &= static_cast<uint8_t>(~kobo_flags::REMOVED);
    }
    record.flags &= static_cast<uint8_t>(~kobo_flags::SHELF_PENDING);
  }

  const bool hasState =
      entry.readingStateLastModified != 0 || entry.progressBp != 0 || entry.readStatus != ReadStatus::Unread;
  if (hasState) {
    if (readingStateIsNotOlder(entry.readingStateLastModified, record.lastModified)) {
      record.progressBp = entry.progressBp;
      record.readStatus = static_cast<uint8_t>(entry.readStatus);
    }
    if (entry.readingStateLastModified > record.lastModified) record.lastModified = entry.readingStateLastModified;
  }

  const bool stored = isNewBook ? catalog.append(record) : catalog.upsert(record);
  if (stored && catalogWasEmpty) catalogWasEmpty = false;
  return stored;
}

}  // namespace kobo

#endif  // CROSSPOINT_KOBO_SYNC
