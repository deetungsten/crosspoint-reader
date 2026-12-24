#pragma once

#include "KoboSyncConfig.h"

#if CROSSPOINT_KOBO_SYNC

#include <string>
#include <vector>

#include "KoboCatalog.h"
#include "KoboSyncClient.h"
#include "network/HttpDownloader.h"

namespace kobosync {

enum class DownloadOutcome { Downloaded, Skipped, Stop, Cancelled };

std::string downloadDestination(const kobo::Metadata& metadata);
void appendHeaders(std::vector<HttpDownloader::Header>& headers);
bool heapAllowsTls();
KoboSyncClient::Error prepareDownload(const KoboBookRecord& record, kobo::Metadata& metadata, std::string& destination,
                                      bool& alreadyDownloaded, KoboSyncClient::CancelPredicate cancel = nullptr,
                                      void* cancelContext = nullptr);
DownloadOutcome classifyMetadataError(KoboSyncClient::Error error);
DownloadOutcome classifyDownloadError(HttpDownloader::DownloadError error, bool heapOk);

}  // namespace kobosync

#endif  // CROSSPOINT_KOBO_SYNC
