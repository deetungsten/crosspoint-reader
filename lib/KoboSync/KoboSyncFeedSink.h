#pragma once

#include "KoboSyncConfig.h"

#if CROSSPOINT_KOBO_SYNC

#include "KoboCatalog.h"
#include "KoboCatalogMerge.h"
#include "KoboSyncClient.h"
#include "KoboSyncTypes.h"

namespace kobo {

// Applies one feed entry to the catalog and reports storage failures so the
// parser stops and the sync can fail without advancing the server cursor.
struct FeedSink {
  KoboCatalog* catalog = nullptr;
  KoboSyncClient::SyncStats* stats = nullptr;
  bool catalogWasEmpty = false;
  bool storageFailed = false;

  bool onEntry(const FeedEntry& entry) {
    if (catalog == nullptr || storageFailed) return false;
    if (entry.kind == EntryKind::Tag) {
      if (!catalog->appendShelf(entry.contentId, entry.tagName)) {
        storageFailed = true;
        return false;
      }
      if (catalog->count() > 0) catalogWasEmpty = false;
      if (stats) stats->tags++;
      return true;
    }

    if (!mergeCatalogEntry(*catalog, entry, catalogWasEmpty)) {
      storageFailed = true;
      return false;
    }
    if (stats) {
      if (entry.kind == EntryKind::Book) {
        stats->books++;
      } else {
        stats->readingStates++;
      }
    }
    return true;
  }
};

}  // namespace kobo

#endif  // CROSSPOINT_KOBO_SYNC
