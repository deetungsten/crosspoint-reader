#pragma once

#include "KoboSyncConfig.h"

#if CROSSPOINT_KOBO_SYNC

#include <StreamingJsonParser.h>

#include <cstddef>
#include <cstdint>

#include "KoboSyncTypes.h"

// Streaming parser for calibre-web's `/v1/library/sync` response: a JSON array
// of entitlements, reading states and tags. It keeps one bounded FeedEntry and
// emits it as soon as the containing object closes. Tag items spill to a
// temporary file because calibre-web writes Items before the Tag Name.
class KoboFeedParser {
 public:
  // Returning false aborts the feed with hasError() set.
  using EntryCallback = bool (*)(void* ctx, const kobo::FeedEntry& entry);

  KoboFeedParser(EntryCallback callback, void* context);
  ~KoboFeedParser();
  KoboFeedParser(const KoboFeedParser&) = delete;
  KoboFeedParser& operator=(const KoboFeedParser&) = delete;

  void reset();
  void feed(const char* data, size_t len);
  bool finished() const { return done; }
  bool hasError() const { return parser.hasError() || tagError || callbackError; }
  uint32_t entryCount() const { return entries; }

 private:
  enum class Ctx : uint8_t {
    None,
    TopArray,
    // calibre-web wraps every item: {"NewEntitlement": {...}}. The wrapper
    // names the entry kind; its single child object holds the payload.
    Wrapper,
    Entry,
    BookEntitlement,
    BookMetadata,
    ReadingState,
    Bookmark,
    Location,
    StatusInfo,
    Statistics,
    Series,
    DownloadUrls,
    DownloadUrl,
    Contributors,
    Tag,
    TagItems,
    TagItem,
    Other,
  };

  struct Frame {
    Ctx ctx = Ctx::None;
    char key[40] = {};
  };

  static constexpr uint8_t MAX_DEPTH = 16;

  static void sOnKey(void* ctx, const char* key, size_t len);
  static void sOnString(void* ctx, const char* value, size_t len);
  static void sOnNumber(void* ctx, const char* value, size_t len);
  static void sOnBool(void* ctx, bool value);
  static void sOnNull(void* ctx);
  static void sOnObjectStart(void* ctx);
  static void sOnObjectEnd(void* ctx);
  static void sOnArrayStart(void* ctx);
  static void sOnArrayEnd(void* ctx);

  void setKey(const char* key, size_t len);
  bool keyIs(const char* key) const;
  Ctx childContext(Ctx parent, const char* key) const;
  void push(Ctx ctx);
  void pop();
  void beginEntry(const char* key, size_t len);
  void emitEntry();
  bool beginTagBuffer();
  bool appendTagItem(const char* id);
  void discardTagBuffer();
  void failTagBuffer();
  void emitTagItems();
  void appendAuthor(const char* value, size_t len);

  StreamingJsonParser parser;
  EntryCallback callback;
  void* callbackContext;
  Frame frames[MAX_DEPTH];
  uint8_t depth = 0;
  kobo::FeedEntry entry;
  char pendingUrl[kobo::URL_MAX] = {};
  char pendingFormat[kobo::FORMAT_MAX] = {};
  uint32_t pendingSize = 0;
  char itemId[kobo::CONTENT_ID_MAX] = {};
  // Items precede Name in calibre-web's Tag objects. Spill them to a temporary
  // file and replay them when the Tag closes; memory use stays fixed even for
  // a shelf with thousands of books. Storage failure is a sync error, never a
  // silent loss of shelf membership.
  size_t tagItemCount = 0;
  bool tagError = false;
  bool callbackError = false;
  uint32_t entries = 0;
  bool progressSet = false;
  bool done = false;
};

#endif  // CROSSPOINT_KOBO_SYNC
