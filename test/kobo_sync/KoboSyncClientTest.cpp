#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "HalStorage.h"
#include "KoboCatalog.h"
#include "KoboCredentialStore.h"
#include "KoboSyncClient.h"
#include "KoboSyncDns.h"
#include "KoboSyncTypes.h"
#include "SecureHttpClient.h"

namespace kobo {

bool resolveHost(const char*, uint32_t, uint32_t, DnsCancelPredicate, void*, IPAddress& out) {
  out = IPAddress(127, 0, 0, 1);
  return true;
}

}  // namespace kobo

namespace {

constexpr const char* ID1 = "11111111-1111-4111-8111-111111111111";

std::string newBookFeed(const char* id, const char* title) {
  return std::string("[{\"NewEntitlement\":{\"BookEntitlement\":{\"Id\":\"") + id +
         "\"},\"BookMetadata\":{\"Title\":\"" + title + "\"}}}]";
}

void resetClientState() {
  fake::reset();
  fakeHttp::reset();
  KOBO_STORE.clearCredentials();
  KOBO_STORE.setEndpoint("http://sync.test");
  KOBO_STORE.setAuthToken("token");
  KOBO_STORE.setCookie("");
  KOBO_STORE.clearSyncState();
  KOBO_STORE.clearPendingUpload();
}

class KoboSyncClientTest : public ::testing::Test {
 protected:
  void SetUp() override { resetClientState(); }
};

TEST_F(KoboSyncClientTest, FlushPendingProgressPutsWhenStateGetIsNotFound) {
  KOBO_STORE.queueProgressUpload(ID1, 4200, static_cast<uint8_t>(kobo::ReadStatus::Reading));
  fakeHttp::reply(404);
  fakeHttp::reply(200, "{}");

  EXPECT_EQ(KoboSyncClient::flushPendingProgress(), KoboSyncClient::OK);
  ASSERT_EQ(fakeHttp::requests.size(), 2u);
  EXPECT_EQ(fakeHttp::requests[0].method, "GET");
  EXPECT_NE(fakeHttp::requests[0].url.find("/state"), std::string::npos);
  EXPECT_EQ(fakeHttp::requests[1].method, "PUT");
  EXPECT_NE(fakeHttp::requests[1].url.find("/state"), std::string::npos);
  EXPECT_NE(fakeHttp::requests[1].body.find("ContentSourceProgressPercent"), std::string::npos);
  EXPECT_FALSE(KOBO_STORE.hasPendingUpload());
}

TEST_F(KoboSyncClientTest, FlushPendingProgressClearsOnlyWhenPutReturnsNotFound) {
  KOBO_STORE.queueProgressUpload(ID1, 4200, static_cast<uint8_t>(kobo::ReadStatus::Reading));
  fakeHttp::reply(404);
  fakeHttp::reply(404);

  EXPECT_EQ(KoboSyncClient::flushPendingProgress(), KoboSyncClient::NOT_FOUND);
  ASSERT_EQ(fakeHttp::requests.size(), 2u);
  EXPECT_EQ(fakeHttp::requests[1].method, "PUT");
  EXPECT_FALSE(KOBO_STORE.hasPendingUpload());
}

TEST_F(KoboSyncClientTest, FlushPendingProgressKeepsQueueOnFetchError) {
  KOBO_STORE.queueProgressUpload(ID1, 4200, static_cast<uint8_t>(kobo::ReadStatus::Reading));
  fakeHttp::reply(500);

  EXPECT_EQ(KoboSyncClient::flushPendingProgress(), KoboSyncClient::SERVER_ERROR);
  ASSERT_EQ(fakeHttp::requests.size(), 1u);
  EXPECT_EQ(fakeHttp::requests[0].method, "GET");
  EXPECT_TRUE(KOBO_STORE.hasPendingUpload());
}

TEST_F(KoboSyncClientTest, SyncCatalogDoesNotAdvanceTokenWhenCatalogSyncFails) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  fakeHttp::reply(200, "[]", "next-token");
  fake::failSyncPath = KoboCatalog::CATALOG_PATH;

  KoboSyncClient::SyncStats stats;
  EXPECT_EQ(KoboSyncClient::syncCatalog(catalog, stats), KoboSyncClient::STORAGE_ERROR);
  EXPECT_TRUE(KOBO_STORE.getLastSyncToken().empty());
}

TEST_F(KoboSyncClientTest, SyncCatalogDoesNotAdvanceTokenWhenMapSyncFails) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  fakeHttp::reply(200, newBookFeed(ID1, "One"), "next-token");
  fake::failSyncPath = KoboCatalog::MAP_PATH;

  KoboSyncClient::SyncStats stats;
  EXPECT_EQ(KoboSyncClient::syncCatalog(catalog, stats), KoboSyncClient::STORAGE_ERROR);
  EXPECT_TRUE(KOBO_STORE.getLastSyncToken().empty());
}

TEST_F(KoboSyncClientTest, SyncCatalogDoesNotAdvanceTokenWhenRecoveredMapSyncFails) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  fakeHttp::reply(200, "[]", "next-token");
  fake::failSyncPath = KoboCatalog::MAP_PATH;

  KoboSyncClient::SyncStats stats;
  EXPECT_EQ(KoboSyncClient::syncCatalog(catalog, stats), KoboSyncClient::STORAGE_ERROR);
  EXPECT_TRUE(KOBO_STORE.getLastSyncToken().empty());
}

TEST_F(KoboSyncClientTest, SyncCatalogPreservesOriginalErrorWhenSyncAlsoFails) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  fakeHttp::reply(200, "[tru]", "next-token");
  fake::failSyncPath = KoboCatalog::CATALOG_PATH;

  KoboSyncClient::SyncStats stats;
  EXPECT_EQ(KoboSyncClient::syncCatalog(catalog, stats), KoboSyncClient::JSON_ERROR);
  EXPECT_TRUE(KOBO_STORE.getLastSyncToken().empty());
}

TEST_F(KoboSyncClientTest, SyncCatalogAdvancesTokenWhenFinishSyncSucceeds) {
  KoboCatalog catalog;
  ASSERT_TRUE(catalog.open());
  fakeHttp::reply(200, newBookFeed(ID1, "One"), "next-token");

  KoboSyncClient::SyncStats stats;
  EXPECT_EQ(KoboSyncClient::syncCatalog(catalog, stats), KoboSyncClient::OK);
  EXPECT_EQ(KOBO_STORE.getLastSyncToken(), "next-token");
  EXPECT_EQ(catalog.count(), 1);
}

}  // namespace
