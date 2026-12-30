#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "KoboCatalog.h"
#include "KoboCatalogMerge.h"
#include "KoboSyncFeedSink.h"

namespace {

constexpr const char* ID1 = "11111111-1111-4111-8111-111111111111";
constexpr const char* ID2 = "22222222-2222-4222-8222-222222222222";
constexpr const char* ID3 = "33333333-3333-4333-8333-333333333333";

void copyText(char* dst, const size_t cap, const char* src) {
  std::strncpy(dst, src, cap - 1);
  dst[cap - 1] = '\0';
}

std::string linkFilePath(const std::string& path) {
  char name[64];
  const size_t hash = std::hash<std::string>{}(path);
  std::snprintf(name, sizeof(name), "%s/%08lx.txt", KoboCatalog::LINKS_DIRECTORY, static_cast<unsigned long>(hash));
  return name;
}

KoboBookRecord makeBook(const char* id, const char* title) {
  KoboBookRecord record;
  copyText(record.contentId, sizeof(record.contentId), id);
  copyText(record.title, sizeof(record.title), title);
  return record;
}

kobo::FeedEntry makeState(const char* id, const uint16_t progressBp, const kobo::ReadStatus status,
                          const uint32_t modified) {
  kobo::FeedEntry entry;
  entry.kind = kobo::EntryKind::ReadingState;
  copyText(entry.contentId, sizeof(entry.contentId), id);
  entry.progressBp = progressBp;
  entry.readStatus = status;
  entry.readingStateLastModified = modified;
  return entry;
}

kobo::FeedEntry makeNewBook(const char* id, const char* title) {
  kobo::FeedEntry entry;
  entry.kind = kobo::EntryKind::Book;
  entry.isNew = true;
  copyText(entry.contentId, sizeof(entry.contentId), id);
  copyText(entry.title, sizeof(entry.title), title);
  return entry;
}

class KoboCatalogTest : public ::testing::Test {
 protected:
  void SetUp() override { fake::reset(); }
};

TEST_F(KoboCatalogTest, AppendIsIdempotentForDuplicateContentId) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());

  KoboBookRecord record = makeBook(ID1, "One");
  record.progressBp = 100;
  ASSERT_TRUE(catalog.append(record));

  record = makeBook(ID1, "Two");
  record.progressBp = 200;
  ASSERT_TRUE(catalog.append(record));

  EXPECT_EQ(catalog.count(), 1);
  KoboBookRecord stored;
  ASSERT_TRUE(catalog.findByContentId(ID1, stored));
  EXPECT_STREQ(stored.title, "Two");
  EXPECT_EQ(stored.progressBp, 200);
}

TEST_F(KoboCatalogTest, GrimmoryNumericContentIdCanBeStored) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());

  const char* id = "45";
  ASSERT_TRUE(catalog.append(makeBook(id, "Grimmory")));
  EXPECT_EQ(catalog.count(), 1);

  KoboBookRecord stored;
  ASSERT_TRUE(catalog.findByContentId(id, stored));
  EXPECT_STREQ(stored.title, "Grimmory");
}

TEST_F(KoboCatalogTest, ChangedReadingStateBeforeNewEntitlementReconciles) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  bool catalogWasEmpty = true;

  ASSERT_TRUE(kobo::mergeCatalogEntry(catalog, makeState(ID1, 4200, kobo::ReadStatus::Reading, 100), catalogWasEmpty));
  EXPECT_FALSE(catalogWasEmpty);
  EXPECT_EQ(catalog.count(), 1);

  ASSERT_TRUE(kobo::mergeCatalogEntry(catalog, makeNewBook(ID1, "Book"), catalogWasEmpty));
  EXPECT_EQ(catalog.count(), 1);

  KoboBookRecord stored;
  ASSERT_TRUE(catalog.findByContentId(ID1, stored));
  EXPECT_STREQ(stored.title, "Book");
  EXPECT_EQ(stored.progressBp, 4200);
  EXPECT_EQ(stored.readStatus, static_cast<uint8_t>(kobo::ReadStatus::Reading));
  EXPECT_EQ(stored.lastModified, 100u);
}

TEST_F(KoboCatalogTest, DuplicateNewEntitlementDoesNotAppendTwice) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  bool catalogWasEmpty = true;

  ASSERT_TRUE(kobo::mergeCatalogEntry(catalog, makeNewBook(ID1, "First"), catalogWasEmpty));
  ASSERT_TRUE(kobo::mergeCatalogEntry(catalog, makeNewBook(ID1, "Second"), catalogWasEmpty));
  EXPECT_EQ(catalog.count(), 1);

  KoboBookRecord stored;
  ASSERT_TRUE(catalog.findByContentId(ID1, stored));
  EXPECT_STREQ(stored.title, "Second");
}

TEST_F(KoboCatalogTest, StaleReadingStateDoesNotOverwriteNewerProgress) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  bool catalogWasEmpty = true;

  ASSERT_TRUE(kobo::mergeCatalogEntry(catalog, makeState(ID1, 5000, kobo::ReadStatus::Reading, 200), catalogWasEmpty));
  ASSERT_TRUE(kobo::mergeCatalogEntry(catalog, makeState(ID1, 1000, kobo::ReadStatus::Finished, 100), catalogWasEmpty));

  KoboBookRecord stored;
  ASSERT_TRUE(catalog.findByContentId(ID1, stored));
  EXPECT_EQ(stored.progressBp, 5000);
  EXPECT_EQ(stored.readStatus, static_cast<uint8_t>(kobo::ReadStatus::Reading));
  EXPECT_EQ(stored.lastModified, 200u);

  // Equal timestamps are not older and apply; lastModified keeps its max.
  ASSERT_TRUE(kobo::mergeCatalogEntry(catalog, makeState(ID1, 5500, kobo::ReadStatus::Finished, 200), catalogWasEmpty));
  ASSERT_TRUE(catalog.findByContentId(ID1, stored));
  EXPECT_EQ(stored.progressBp, 5500);
  EXPECT_EQ(stored.readStatus, static_cast<uint8_t>(kobo::ReadStatus::Finished));
  EXPECT_EQ(stored.lastModified, 200u);

  ASSERT_TRUE(kobo::mergeCatalogEntry(catalog, makeState(ID1, 6000, kobo::ReadStatus::Finished, 300), catalogWasEmpty));
  ASSERT_TRUE(catalog.findByContentId(ID1, stored));
  EXPECT_EQ(stored.progressBp, 6000);
  EXPECT_EQ(stored.lastModified, 300u);
}

TEST_F(KoboCatalogTest, TagForLaterBookIsDeferredUntilEntitlementArrives) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());

  ASSERT_TRUE(catalog.appendShelf(ID2, "Favourites"));
  EXPECT_EQ(catalog.count(), 1);
  KoboBookRecord stored;
  ASSERT_TRUE(catalog.findByContentId(ID2, stored));
  EXPECT_STREQ(stored.shelf, "Favourites");
  EXPECT_NE(stored.flags & kobo_flags::SHELF_PENDING, 0);

  bool catalogWasEmpty = true;
  ASSERT_TRUE(kobo::mergeCatalogEntry(catalog, makeNewBook(ID2, "Later"), catalogWasEmpty));
  EXPECT_EQ(catalog.count(), 1);
  ASSERT_TRUE(catalog.findByContentId(ID2, stored));
  EXPECT_STREQ(stored.title, "Later");
  EXPECT_STREQ(stored.shelf, "Favourites");
  EXPECT_EQ(stored.flags & kobo_flags::SHELF_PENDING, 0);
}

TEST_F(KoboCatalogTest, GrimmoryNumericContentIdRoundTripsPathLink) {
  const char* id = "45";
  ASSERT_TRUE(KoboCatalog::setPathLink("/Books/Grimmory.epub", id));

  std::string resolved;
  ASSERT_TRUE(KoboCatalog::contentIdForPath("/Books/Grimmory.epub", resolved));
  EXPECT_EQ(resolved, id);
}

TEST_F(KoboCatalogTest, MovePathLinkMovesLinkAndRemovesOld) {
  ASSERT_TRUE(KoboCatalog::setPathLink("/Books/Old.epub", ID1));

  std::string contentId;
  ASSERT_TRUE(KoboCatalog::movePathLink("/Books/Old.epub", "/Read/Old.epub", contentId));
  EXPECT_EQ(contentId, ID1);

  std::string resolved;
  EXPECT_FALSE(KoboCatalog::contentIdForPath("/Books/Old.epub", resolved));
  ASSERT_TRUE(KoboCatalog::contentIdForPath("/Read/Old.epub", resolved));
  EXPECT_EQ(resolved, ID1);

  EXPECT_TRUE(KoboCatalog::removePathLink("/Read/Old.epub"));
  EXPECT_FALSE(KoboCatalog::contentIdForPath("/Read/Old.epub", resolved));
}

TEST_F(KoboCatalogTest, MovePathLinkRollsBackWhenOldLinkCannotBeRemoved) {
  ASSERT_TRUE(KoboCatalog::setPathLink("/Books/Old.epub", ID1));
  fake::failRemove = 0;

  std::string contentId;
  EXPECT_FALSE(KoboCatalog::movePathLink("/Books/Old.epub", "/Read/Old.epub", contentId));
  EXPECT_TRUE(contentId.empty());

  std::string resolved;
  EXPECT_TRUE(KoboCatalog::contentIdForPath("/Books/Old.epub", resolved));
  EXPECT_EQ(resolved, ID1);
  EXPECT_FALSE(KoboCatalog::contentIdForPath("/Read/Old.epub", resolved));
}

TEST_F(KoboCatalogTest, MovePathLinkWithoutSourceLinkDoesNothing) {
  std::string contentId;
  EXPECT_FALSE(KoboCatalog::movePathLink("/Books/Missing.epub", "/Read/Missing.epub", contentId));
  EXPECT_TRUE(contentId.empty());
  EXPECT_FALSE(KoboCatalog::contentIdForPath("/Read/Missing.epub", contentId));
}

TEST_F(KoboCatalogTest, PendingDownloadIgnoresDeferredShelfStub) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  ASSERT_TRUE(catalog.appendShelf(ID2, "Favourites"));
  EXPECT_FALSE(catalog.hasPendingDownload());

  bool catalogWasEmpty = true;
  ASSERT_TRUE(kobo::mergeCatalogEntry(catalog, makeNewBook(ID1, "Book"), catalogWasEmpty));
  EXPECT_TRUE(catalog.hasPendingDownload());

  fake::add("/Books/Book.epub", "epub");
  ASSERT_TRUE(catalog.setLocalPath(ID1, "/Books/Book.epub"));
  EXPECT_FALSE(catalog.hasPendingDownload());
}

TEST_F(KoboCatalogTest, FailedHeaderWriteRollsBackAppendedRow) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  fake::failWrite = 1;  // record write succeeds; catalog header write fails

  EXPECT_FALSE(catalog.append(makeBook(ID1, "One")));
  EXPECT_EQ(catalog.count(), 0);
}

TEST_F(KoboCatalogTest, FailedAppendWithFailedRollbackStaysHiddenAfterReopen) {
  {
    KoboCatalog catalog;
    ASSERT_TRUE(catalog.open());
    ASSERT_TRUE(catalog.append(makeBook(ID1, "One")));
  }
  {
    KoboCatalog catalog;
    ASSERT_TRUE(catalog.open());
    fake::failWrite = 1;    // record write succeeds; catalog header write fails
    fake::failTruncate = 0; // rollback truncate also fails
    EXPECT_FALSE(catalog.append(makeBook(ID2, "Two")));
    EXPECT_EQ(catalog.count(), 1);
  }

  KoboCatalog reopened;
  ASSERT_TRUE(reopened.open());
  EXPECT_EQ(reopened.count(), 1);
  KoboBookRecord stored;
  EXPECT_FALSE(reopened.findByContentId(ID2, stored));
  ASSERT_TRUE(reopened.findByContentId(ID1, stored));
  EXPECT_STREQ(stored.title, "One");
}

TEST_F(KoboCatalogTest, SetPathLinkWriteFailureKeepsExistingMapping) {
  ASSERT_TRUE(KoboCatalog::setPathLink("/Books/Book.epub", ID1));
  fake::failWrite = 0;

  EXPECT_FALSE(KoboCatalog::setPathLink("/Books/Book.epub", ID2));
  std::string resolved;
  ASSERT_TRUE(KoboCatalog::contentIdForPath("/Books/Book.epub", resolved));
  EXPECT_EQ(resolved, ID1);
  EXPECT_FALSE(Storage.exists((linkFilePath("/Books/Book.epub") + ".tmp").c_str()));
}

TEST_F(KoboCatalogTest, SetPathLinkCloseFailureKeepsExistingMapping) {
  ASSERT_TRUE(KoboCatalog::setPathLink("/Books/Book.epub", ID1));
  const std::string temporary = linkFilePath("/Books/Book.epub") + ".tmp";
  fake::failClosePath = temporary;

  EXPECT_FALSE(KoboCatalog::setPathLink("/Books/Book.epub", ID2));
  std::string resolved;
  ASSERT_TRUE(KoboCatalog::contentIdForPath("/Books/Book.epub", resolved));
  EXPECT_EQ(resolved, ID1);
  EXPECT_FALSE(Storage.exists(temporary.c_str()));
}

TEST_F(KoboCatalogTest, SetPathLinkReplaceFailureKeepsExistingMapping) {
  ASSERT_TRUE(KoboCatalog::setPathLink("/Books/Book.epub", ID1));
  fake::failRename = 0;

  EXPECT_FALSE(KoboCatalog::setPathLink("/Books/Book.epub", ID2));
  std::string resolved;
  ASSERT_TRUE(KoboCatalog::contentIdForPath("/Books/Book.epub", resolved));
  EXPECT_EQ(resolved, ID1);
  EXPECT_FALSE(Storage.exists((linkFilePath("/Books/Book.epub") + ".tmp").c_str()));
}

TEST_F(KoboCatalogTest, MovePathLinkWriteFailureKeepsOldLink) {
  ASSERT_TRUE(KoboCatalog::setPathLink("/Books/Old.epub", ID1));
  fake::failWrite = 0;

  std::string contentId;
  EXPECT_FALSE(KoboCatalog::movePathLink("/Books/Old.epub", "/Read/Old.epub", contentId));
  EXPECT_TRUE(contentId.empty());
  std::string resolved;
  ASSERT_TRUE(KoboCatalog::contentIdForPath("/Books/Old.epub", resolved));
  EXPECT_EQ(resolved, ID1);
  EXPECT_FALSE(KoboCatalog::contentIdForPath("/Read/Old.epub", resolved));
}

TEST_F(KoboCatalogTest, MovePathLinkCloseFailureKeepsOldLink) {
  ASSERT_TRUE(KoboCatalog::setPathLink("/Books/Old.epub", ID1));
  const std::string temporary = linkFilePath("/Read/Old.epub") + ".tmp";
  fake::failClosePath = temporary;

  std::string contentId;
  EXPECT_FALSE(KoboCatalog::movePathLink("/Books/Old.epub", "/Read/Old.epub", contentId));
  EXPECT_TRUE(contentId.empty());
  std::string resolved;
  ASSERT_TRUE(KoboCatalog::contentIdForPath("/Books/Old.epub", resolved));
  EXPECT_EQ(resolved, ID1);
  EXPECT_FALSE(KoboCatalog::contentIdForPath("/Read/Old.epub", resolved));
}

TEST_F(KoboCatalogTest, MovePathLinkReplaceFailureKeepsOldLink) {
  ASSERT_TRUE(KoboCatalog::setPathLink("/Books/Old.epub", ID1));
  fake::failRename = 0;

  std::string contentId;
  EXPECT_FALSE(KoboCatalog::movePathLink("/Books/Old.epub", "/Read/Old.epub", contentId));
  EXPECT_TRUE(contentId.empty());
  std::string resolved;
  ASSERT_TRUE(KoboCatalog::contentIdForPath("/Books/Old.epub", resolved));
  EXPECT_EQ(resolved, ID1);
  EXPECT_FALSE(KoboCatalog::contentIdForPath("/Read/Old.epub", resolved));
}

TEST_F(KoboCatalogTest, MovePathLinkToExistingSameBookKeepsBothOnRemoveFailure) {
  ASSERT_TRUE(KoboCatalog::setPathLink("/Books/Old.epub", ID1));
  ASSERT_TRUE(KoboCatalog::setPathLink("/Read/Old.epub", ID1));
  fake::failRemove = 0;

  std::string contentId;
  EXPECT_FALSE(KoboCatalog::movePathLink("/Books/Old.epub", "/Read/Old.epub", contentId));
  EXPECT_TRUE(contentId.empty());
  std::string resolved;
  ASSERT_TRUE(KoboCatalog::contentIdForPath("/Books/Old.epub", resolved));
  EXPECT_EQ(resolved, ID1);
  ASSERT_TRUE(KoboCatalog::contentIdForPath("/Read/Old.epub", resolved));
  EXPECT_EQ(resolved, ID1);
}

TEST_F(KoboCatalogTest, MovePathLinkDoesNotOverwriteAnotherBooksDestination) {
  ASSERT_TRUE(KoboCatalog::setPathLink("/Books/Old.epub", ID1));
  ASSERT_TRUE(KoboCatalog::setPathLink("/Read/Other.epub", ID2));

  std::string contentId;
  EXPECT_FALSE(KoboCatalog::movePathLink("/Books/Old.epub", "/Read/Other.epub", contentId));
  EXPECT_TRUE(contentId.empty());

  std::string resolved;
  ASSERT_TRUE(KoboCatalog::contentIdForPath("/Books/Old.epub", resolved));
  EXPECT_EQ(resolved, ID1);
  ASSERT_TRUE(KoboCatalog::contentIdForPath("/Read/Other.epub", resolved));
  EXPECT_EQ(resolved, ID2);
}

TEST_F(KoboCatalogTest, ClearNewFlagsStopsWritingAfterFailure) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  KoboBookRecord first = makeBook(ID1, "One");
  first.flags |= kobo_flags::NEW_SINCE_SYNC;
  KoboBookRecord second = makeBook(ID2, "Two");
  second.flags |= kobo_flags::NEW_SINCE_SYNC;
  KoboBookRecord third = makeBook(ID3, "Three");
  third.flags |= kobo_flags::NEW_SINCE_SYNC;
  ASSERT_TRUE(catalog.append(first));
  ASSERT_TRUE(catalog.append(second));
  ASSERT_TRUE(catalog.append(third));

  fake::writesByPath.clear();
  fake::failWrite = 1;  // first clear succeeds; the second fails
  EXPECT_FALSE(catalog.clearNewFlags());
  EXPECT_EQ(fake::writesByPath[KoboCatalog::CATALOG_PATH], 2u);

  KoboBookRecord stored;
  ASSERT_TRUE(catalog.findByContentId(ID1, stored));
  EXPECT_EQ(stored.flags & kobo_flags::NEW_SINCE_SYNC, 0);
  ASSERT_TRUE(catalog.findByContentId(ID3, stored));
  EXPECT_NE(stored.flags & kobo_flags::NEW_SINCE_SYNC, 0);
}

TEST_F(KoboCatalogTest, FeedSinkStopsAfterMergeStorageFailure) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  kobo::FeedSink sink;
  KoboSyncClient::SyncStats stats;
  sink.catalog = &catalog;
  sink.stats = &stats;
  sink.catalogWasEmpty = true;

  fake::failWrite = 0;
  EXPECT_FALSE(sink.onEntry(makeNewBook(ID1, "One")));
  EXPECT_TRUE(sink.storageFailed);
  EXPECT_EQ(catalog.count(), 0);
  EXPECT_EQ(stats.books, 0u);

  // A later entry must not attempt another write after the failure.
  fake::writesByPath.clear();
  EXPECT_FALSE(sink.onEntry(makeNewBook(ID2, "Two")));
  EXPECT_EQ(catalog.count(), 0);
  EXPECT_EQ(fake::writesByPath[KoboCatalog::CATALOG_PATH], 0u);
}

TEST_F(KoboCatalogTest, FeedSinkStopsAfterTagStorageFailure) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  kobo::FeedSink sink;
  KoboSyncClient::SyncStats stats;
  sink.catalog = &catalog;
  sink.stats = &stats;
  sink.catalogWasEmpty = true;

  kobo::FeedEntry tag;
  tag.kind = kobo::EntryKind::Tag;
  copyText(tag.contentId, sizeof(tag.contentId), ID1);
  copyText(tag.tagName, sizeof(tag.tagName), "Favourites");

  fake::failWrite = 1;  // record write succeeds; catalog header write fails
  EXPECT_FALSE(sink.onEntry(tag));
  EXPECT_TRUE(sink.storageFailed);
  EXPECT_EQ(catalog.count(), 0);
  EXPECT_EQ(stats.tags, 0u);

  fake::writesByPath.clear();
  EXPECT_FALSE(sink.onEntry(makeNewBook(ID2, "Two")));
  EXPECT_EQ(fake::writesByPath[KoboCatalog::CATALOG_PATH], 0u);
}

TEST_F(KoboCatalogTest, RecoveredHeaderWriteFailureFailsOpen) {
  {
    KoboCatalog catalog;
    ASSERT_TRUE(catalog.open());
    ASSERT_TRUE(catalog.append(makeBook(ID1, "One")));
    ASSERT_TRUE(catalog.append(makeBook(ID2, "Two")));
  }
  auto& bytes = fake::files[KoboCatalog::CATALOG_PATH]->bytes;
  const uint32_t staleCount = 5;
  std::memcpy(bytes.data() + 8, &staleCount, sizeof(staleCount));

  fake::failWrite = 0;
  KoboCatalog reopened;
  EXPECT_FALSE(reopened.open());
  EXPECT_FALSE(reopened.isOpen());
}

TEST_F(KoboCatalogTest, HeaderRewriteSyncFailureFailsOpen) {
  {
    KoboCatalog catalog;
    ASSERT_TRUE(catalog.open());
    ASSERT_TRUE(catalog.append(makeBook(ID1, "One")));
    ASSERT_TRUE(catalog.append(makeBook(ID2, "Two")));
  }
  auto& bytes = fake::files[KoboCatalog::CATALOG_PATH]->bytes;
  const uint32_t staleCount = 5;
  std::memcpy(bytes.data() + 8, &staleCount, sizeof(staleCount));

  fake::failSyncPath = KoboCatalog::CATALOG_PATH;
  KoboCatalog reopened;
  EXPECT_FALSE(reopened.open());
  EXPECT_FALSE(reopened.isOpen());
}

TEST_F(KoboCatalogTest, FinishSyncReportsCatalogSyncFailure) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  ASSERT_TRUE(catalog.append(makeBook(ID1, "One")));
  fake::failSyncPath = KoboCatalog::CATALOG_PATH;

  EXPECT_FALSE(catalog.finishSync());
}

TEST_F(KoboCatalogTest, FinishSyncReportsMapSyncFailure) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  ASSERT_TRUE(catalog.append(makeBook(ID1, "One")));
  fake::failSyncPath = KoboCatalog::MAP_PATH;

  EXPECT_FALSE(catalog.finishSync());
}

TEST_F(KoboCatalogTest, FinishSyncSucceedsWhenBothFilesSync) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  ASSERT_TRUE(catalog.append(makeBook(ID1, "One")));

  EXPECT_TRUE(catalog.finishSync());
}

TEST_F(KoboCatalogTest, HeaderCountAboveUint16MaxIsClamped) {
  EXPECT_EQ(KoboCatalog::clampCatalogCount(5), 5u);
  EXPECT_EQ(KoboCatalog::clampCatalogCount(70000), UINT16_MAX);
}

TEST_F(KoboCatalogTest, StaleHeaderCountIsAuthoritative) {
  {
    KoboCatalog catalog;
    ASSERT_TRUE(catalog.open());
    ASSERT_TRUE(catalog.append(makeBook(ID1, "One")));
    ASSERT_TRUE(catalog.append(makeBook(ID2, "Two")));
  }
  auto& bytes = fake::files[KoboCatalog::CATALOG_PATH]->bytes;
  const uint32_t staleCount = 1;
  std::memcpy(bytes.data() + 8, &staleCount, sizeof(staleCount));

  KoboCatalog reopened;
  ASSERT_TRUE(reopened.open());
  EXPECT_EQ(reopened.count(), 1);
  KoboBookRecord stored;
  ASSERT_TRUE(reopened.findByContentId(ID1, stored));
  EXPECT_STREQ(stored.title, "One");
  EXPECT_FALSE(reopened.findByContentId(ID2, stored));
}

}  // namespace
