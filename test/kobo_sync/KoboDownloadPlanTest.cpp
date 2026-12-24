#include <gtest/gtest.h>

#include "KoboDownloadPlan.h"

TEST(KoboDownloadPlan, RemovedBookIsSkipped) {
  EXPECT_FALSE(kobo::needsDownload(true, false, false));
  EXPECT_FALSE(kobo::needsDownload(true, true, true));
}

TEST(KoboDownloadPlan, DownloadedBookWithFileIsSkipped) {
  EXPECT_FALSE(kobo::needsDownload(false, true, true));
}

TEST(KoboDownloadPlan, DownloadedBookWithMissingFileIsFetchedAgain) {
  EXPECT_TRUE(kobo::needsDownload(false, true, false));
}

TEST(KoboDownloadPlan, BookWithoutLocalPathIsFetched) {
  EXPECT_TRUE(kobo::needsDownload(false, false, false));
  EXPECT_TRUE(kobo::needsDownload(false, false, true));
}

TEST(KoboDownloadPlan, ContentSuffixKeepsExtension) {
  EXPECT_EQ(kobo::withContentSuffix("/Books/Author - Title.epub", "12345678-aaaa-bbbb-cccc-ddddeeeeffff"),
            "/Books/Author - Title [12345678].epub");
}

TEST(KoboDownloadPlan, ContentSuffixWithoutExtensionIsAppended) {
  EXPECT_EQ(kobo::withContentSuffix("/Books/Title", "12345678-aaaa"), "/Books/Title [12345678]");
}

TEST(KoboDownloadPlan, ContentSuffixUsesFirstEightContentIdChars) {
  EXPECT_EQ(kobo::withContentSuffix("a.b.epub", "short"), "a.b [short].epub");
}

TEST(KoboDownloadPlan, DeferredShelfStubIsNotDownloaded) {
  EXPECT_FALSE(kobo::needsDownload(false, false, false, true));
}

TEST(KoboDownloadPlan, DestinationCandidatesNeverRepeat) {
  const std::string base = "/Books/Author - Title.epub";
  const std::string id = "12345678-aaaa-bbbb-cccc-ddddeeeeffff";
  EXPECT_EQ(kobo::destinationCandidate(base, id, 0), base);
  EXPECT_EQ(kobo::destinationCandidate(base, id, 1), "/Books/Author - Title [12345678].epub");
  EXPECT_EQ(kobo::destinationCandidate(base, id, 2), "/Books/Author - Title [12345678-2].epub");
  EXPECT_NE(kobo::destinationCandidate(base, id, 2), kobo::destinationCandidate(base, id, 1));
}

TEST(KoboDownloadPlan, OversizeMetadataIsPerBookSkip) {
  EXPECT_TRUE(kobo::metadataFailureSkipsBook(false, true));
  EXPECT_TRUE(kobo::metadataFailureSkipsBook(true, false));
  EXPECT_FALSE(kobo::metadataFailureSkipsBook(false, false));
}

TEST(KoboDownloadPlan, SyncNowResumesMissingRowsWithZeroNewBooks) {
  EXPECT_TRUE(kobo::shouldOpenShelfForAutoDownload(true, false, true));
  EXPECT_TRUE(kobo::shouldOpenShelfForAutoDownload(true, true, false));
  EXPECT_FALSE(kobo::shouldOpenShelfForAutoDownload(false, true, true));
  EXPECT_FALSE(kobo::shouldOpenShelfForAutoDownload(true, false, false));
}

TEST(KoboDownloadPlan, PendingUploadClearsOnlyOnSuccessOrMissingBook) {
  EXPECT_TRUE(kobo::shouldClearPendingUpload(true, false));
  EXPECT_TRUE(kobo::shouldClearPendingUpload(false, true));
  EXPECT_FALSE(kobo::shouldClearPendingUpload(false, false));
}
