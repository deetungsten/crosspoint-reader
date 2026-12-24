#include "KoboSyncService.h"

#if CROSSPOINT_KOBO_SYNC

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFi.h>

#include <cstring>
#include <new>
#include <string>
#include <utility>
#include <vector>

#include "CrossPointSettings.h"
#include "KoboCatalog.h"
#include "KoboCredentialStore.h"
#include "KoboDownloadPlan.h"
#include "KoboDownloadUtils.h"
#include "KoboPreSleepSync.h"
#include "KoboSyncDns.h"
#include "network/HttpDownloader.h"
#include "util/TaskWatchdog.h"

namespace {

struct CancelPoll {
  KoboSyncService::CancelPredicate user = nullptr;
  void* context = nullptr;
};

// The abort callback fires during feed paging; feeding the watchdog there keeps
// a long page fetch from looking like a hung task.
bool pollCancel(void* raw) {
  resetTaskWatchdogIfSubscribed();
  auto* poll = static_cast<CancelPoll*>(raw);
  return poll->user != nullptr && poll->user(poll->context);
}

// Mirrors KoboShelfActivity::downloadAutoRecord(): permanent per-book failures
// are skipped, systemic failures stop the batch, and a missing local path link
// is still recorded when the file landed.
kobosync::DownloadOutcome downloadRecord(KoboCatalog& catalog, const KoboBookRecord& record,
                                         const KoboSyncService::ProgressCallback& progress, const size_t done,
                                         const size_t total, const KoboSyncService::CancelPredicate cancel,
                                         void* cancelContext) {
  kobo::Metadata metadata;
  std::string destination;
  bool alreadyDownloaded = false;
  const auto prepared =
      kobosync::prepareDownload(record, metadata, destination, alreadyDownloaded, cancel, cancelContext);
  if (prepared != KoboSyncClient::OK) {
    LOG_ERR("KOBO", "Pre-sleep metadata failed for %s: %d", record.contentId, static_cast<int>(prepared));
    return kobosync::classifyMetadataError(prepared);
  }
  if (alreadyDownloaded) {
    catalog.setLocalPath(record.contentId, destination.c_str());
    return kobosync::DownloadOutcome::Skipped;
  }

  if (progress) progress(metadata.title, done, total);
  if (cancel != nullptr && cancel(cancelContext)) return kobosync::DownloadOutcome::Cancelled;
  if (!kobosync::heapAllowsTls()) {
    LOG_ERR("KOBO", "Low heap for pre-sleep download (%u free, %u max block)", ESP.getFreeHeap(),
            ESP.getMaxAllocHeap());
    return kobosync::DownloadOutcome::Stop;
  }

  std::vector<HttpDownloader::Header> headers;
  kobosync::appendHeaders(headers);
  // Release the catalog's SD handles while TLS owns its record buffers, as the
  // shelf does before each transfer.
  catalog.close();
  bool downloadCancelled = false;
  const auto downloaded = HttpDownloader::downloadToFile(
      metadata.downloadUrl, destination,
      [&](size_t, size_t) {
        resetTaskWatchdogIfSubscribed();
        if (cancel != nullptr && cancel(cancelContext)) downloadCancelled = true;
      },
      &downloadCancelled, "", "", headers);
  if (!catalog.isOpen() && !catalog.open()) {
    LOG_ERR("KOBO", "Cannot reopen catalog after pre-sleep download");
    return kobosync::DownloadOutcome::Stop;
  }

  if (downloaded != HttpDownloader::OK) {
    LOG_ERR("KOBO", "Pre-sleep download failed for %s: %d", record.contentId, static_cast<int>(downloaded));
    return kobosync::classifyDownloadError(downloaded, kobosync::heapAllowsTls());
  }

  if (!KoboCatalog::setPathLink(destination, record.contentId)) {
    LOG_ERR("KOBO", "Could not record path link for %s", record.contentId);
  }
  catalog.setLocalPath(record.contentId, destination.c_str());
  return kobosync::DownloadOutcome::Downloaded;
}

void runDownloads(KoboCatalog& catalog, const KoboSyncService::ProgressCallback& progress,
                  const KoboSyncService::CancelPredicate cancel, void* cancelContext,
                  KoboSyncService::Result& result) {
  uint16_t total = 0;
  for (uint16_t i = 0; i < catalog.count(); i++) {
    KoboBookRecord record;
    if (!catalog.readAt(i, record)) continue;
    const bool hasPath = record.localPath[0] != '\0';
    const bool pending = (record.flags & kobo_flags::SHELF_PENDING) != 0;
    if (kobo::needsDownload((record.flags & kobo_flags::REMOVED) != 0, hasPath,
                            hasPath && Storage.exists(record.localPath), pending)) {
      total++;
    }
  }
  if (total == 0) return;

  size_t done = 0;
  for (uint16_t i = 0; i < catalog.count(); i++) {
    if (cancel != nullptr && cancel(cancelContext)) {
      result.cancelled = true;
      return;
    }
    if (!catalog.isOpen() && !catalog.open()) {
      result.downloadsIncomplete = true;
      return;
    }
    KoboBookRecord record;
    if (!catalog.readAt(i, record)) continue;
    const bool hasPath = record.localPath[0] != '\0';
    const bool pending = (record.flags & kobo_flags::SHELF_PENDING) != 0;
    if (!kobo::needsDownload((record.flags & kobo_flags::REMOVED) != 0, hasPath,
                             hasPath && Storage.exists(record.localPath), pending)) {
      continue;
    }

    const auto outcome = downloadRecord(catalog, record, progress, done, total, cancel, cancelContext);
    resetTaskWatchdogIfSubscribed();
    if (outcome == kobosync::DownloadOutcome::Cancelled) {
      result.cancelled = true;
      return;
    }
    if (outcome == kobosync::DownloadOutcome::Stop) {
      result.downloadsIncomplete = true;
      return;
    }
    if (outcome == kobosync::DownloadOutcome::Skipped) {
      result.skipped++;
      done++;
      continue;
    }
    done++;
    result.downloaded++;
  }
}

}  // namespace

bool KoboSyncService::probeEndpoint(const uint32_t budgetMs, const CancelPredicate cancel, void* cancelContext) {
  const kobo::EndpointAddress address = kobo::parseEndpointAddress(KOBO_STORE.getBaseUrl());
  if (!address.valid) {
    LOG_ERR("KOBO", "Pre-sleep probe: invalid endpoint");
    return false;
  }

  const uint32_t start = millis();
  if (cancel != nullptr && cancel(cancelContext)) return false;
  if (kobo::remainingProbeBudgetMs(start, millis(), budgetMs) == 0) return false;

  IPAddress ip;
  if (!kobo::resolveHost(address.host.c_str(), start, budgetMs, cancel, cancelContext, ip)) {
    LOG_DBG("KOBO", "Pre-sleep probe %s:%u failed", address.host.c_str(), static_cast<unsigned>(address.port));
    return false;
  }

  bool reachable = false;
  while (!kobo::probeBudgetExpired(start, millis(), budgetMs)) {
    resetTaskWatchdogIfSubscribed();
    if (cancel != nullptr && cancel(cancelContext)) break;
    const uint32_t timeout = kobo::nextProbeAttemptTimeoutMs(start, millis(), budgetMs);
    if (timeout == 0) break;
    WiFiClient client;
    const uint32_t attemptStart = millis();
    const int connected = client.connect(ip, address.port, static_cast<int32_t>(timeout));
    client.stop();
    if (connected == 1) {
      if (cancel != nullptr && cancel(cancelContext)) break;
      reachable = !kobo::probeBudgetExpired(start, millis(), budgetMs);
      break;
    }
    // A quick failure (for example connection refused) is not worth retrying;
    // a timeout gets another bounded attempt while the total budget lasts.
    const uint32_t attemptElapsed = static_cast<uint32_t>(millis() - attemptStart);
    if (attemptElapsed + 50 < timeout) break;
  }
  resetTaskWatchdogIfSubscribed();
  LOG_DBG("KOBO", "Pre-sleep probe %s:%u %s", address.host.c_str(), static_cast<unsigned>(address.port),
          reachable ? "ok" : "failed");
  return reachable;
}

KoboSyncService::Result KoboSyncService::runFullSync(const bool headless, const ProgressCallback& progress,
                                                     const CancelPredicate cancel, void* cancelContext) {
  Result result;
  if (!KOBO_STORE.hasCredentials()) {
    result.error = KoboSyncClient::NO_CREDENTIALS;
    return result;
  }

  // The last reading position matters more than the catalog, so upload it
  // before the feed on the sleep path. A failure is not fatal: syncCatalog
  // retries the queue at the end, and a deleted book must not block the rest of
  // the sync. The UI path keeps its existing post-feed flush.
  CancelPoll poll{cancel, cancelContext};
  if (headless) {
    const auto flushed = KoboSyncClient::flushPendingProgress(pollCancel, &poll);
    if (flushed != KoboSyncClient::OK) {
      LOG_ERR("KOBO", "Pre-sleep pending position failed: %d", static_cast<int>(flushed));
    }
  }

  if (cancel != nullptr && cancel(cancelContext)) {
    result.error = KoboSyncClient::CANCELLED;
    result.cancelled = true;
    return result;
  }

  KoboCatalog catalog;
  if (!catalog.open()) {
    result.error = KoboSyncClient::LOW_MEMORY;
    result.catalogOpenFailed = true;
    return result;
  }

  KoboSyncClient::SyncStats stats;
  result.error = KoboSyncClient::syncCatalog(catalog, stats, pollCancel, &poll);
  result.books = stats.books;
  if (result.error == KoboSyncClient::CANCELLED) result.cancelled = true;
  if (result.error != KoboSyncClient::OK) {
    catalog.close();
    return result;
  }

  if (headless && KOBO_STORE.getAutoDownload()) runDownloads(catalog, progress, pollCancel, &poll, result);

  catalog.close();
  return result;
}

#endif  // CROSSPOINT_KOBO_SYNC
