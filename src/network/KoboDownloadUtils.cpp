#include "KoboDownloadUtils.h"

#if CROSSPOINT_KOBO_SYNC

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>

#include <cstring>

#include "CrossPointSettings.h"
#include "KoboCredentialStore.h"
#include "KoboDownloadPlan.h"
#include "util/OpdsFilename.h"

namespace kobosync {

std::string downloadDestination(const kobo::Metadata& metadata) {
  const char* folder = SETTINGS.opdsDownloadFolder;
  bool haveFolder = folder[0] != '\0';
  if (haveFolder && !Storage.exists(folder) && !Storage.mkdir(folder)) {
    LOG_ERR("KOBO", "mkdir failed for %s, using SD root", folder);
    haveFolder = false;
  }

  std::string path = haveFolder ? std::string(folder) + '/' : "/";
  path +=
      opdsBookFilename(metadata.author, metadata.title, static_cast<OpdsFilenameFormat>(SETTINGS.opdsFilenameFormat));
  return path;
}

void appendHeaders(std::vector<HttpDownloader::Header>& headers) {
  if (!KOBO_STORE.getCookie().empty()) headers.push_back({"Cookie", KOBO_STORE.getCookie()});
  headers.push_back({"x-kobo-device-id", KOBO_STORE.getDeviceId()});
}

bool heapAllowsTls() {
  return ESP.getFreeHeap() >= HttpDownloader::MIN_TLS_FREE_HEAP &&
         ESP.getMaxAllocHeap() >= HttpDownloader::MIN_TLS_MAX_ALLOC;
}

KoboSyncClient::Error prepareDownload(const KoboBookRecord& record, kobo::Metadata& metadata, std::string& destination,
                                      bool& alreadyDownloaded, const KoboSyncClient::CancelPredicate cancel,
                                      void* cancelContext) {
  alreadyDownloaded = false;
  const auto result = KoboSyncClient::fetchMetadata(record.contentId, metadata, cancel, cancelContext);
  if (result != KoboSyncClient::OK) return result;
  if (metadata.title[0] == '\0') std::memcpy(metadata.title, record.title, sizeof(metadata.title));
  if (metadata.author[0] == '\0') std::memcpy(metadata.author, record.author, sizeof(metadata.author));
  if (metadata.downloadUrl[0] == '\0') return KoboSyncClient::NOT_FOUND;

  const std::string base = downloadDestination(metadata);
  for (unsigned attempt = 0; attempt < 100; attempt++) {
    const std::string candidate = kobo::destinationCandidate(base, record.contentId, attempt);
    if (!Storage.exists(candidate.c_str())) {
      destination = candidate;
      return KoboSyncClient::OK;
    }
    std::string linkedId;
    if (KoboCatalog::contentIdForPath(candidate, linkedId) && linkedId == record.contentId) {
      destination = candidate;
      alreadyDownloaded = true;
      return KoboSyncClient::OK;
    }
  }
  LOG_ERR("KOBO", "No free download destination for %s", record.contentId);
  return KoboSyncClient::SERVER_ERROR;
}

DownloadOutcome classifyMetadataError(const KoboSyncClient::Error error) {
  if (kobo::metadataFailureSkipsBook(error == KoboSyncClient::NOT_FOUND, error == KoboSyncClient::JSON_ERROR)) {
    return DownloadOutcome::Skipped;
  }
  if (error == KoboSyncClient::CANCELLED) return DownloadOutcome::Cancelled;
  return DownloadOutcome::Stop;
}

DownloadOutcome classifyDownloadError(const HttpDownloader::DownloadError error, const bool heapOk) {
  if (error == HttpDownloader::OK) return DownloadOutcome::Downloaded;
  if (error == HttpDownloader::ABORTED) return DownloadOutcome::Cancelled;
  if (error == HttpDownloader::HTTP_ERROR) {
    const int status = HttpDownloader::lastStatus();
    if (heapOk && (status == 404 || status == 410)) return DownloadOutcome::Skipped;
  }
  return DownloadOutcome::Stop;
}

}  // namespace kobosync

#endif  // CROSSPOINT_KOBO_SYNC
