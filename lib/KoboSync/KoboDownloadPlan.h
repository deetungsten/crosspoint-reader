#pragma once

#include <string>

namespace kobo {

// A catalog row needs a transfer unless it was removed, is still a deferred
// shelf stub, or its recorded local file is still on SD. The caller re-checks
// the file at download time because the catalog mapping can be stale.
inline bool needsDownload(const bool removed, const bool hasLocalPath, const bool localFileExists,
                          const bool shelfPending = false) {
  return !removed && !shelfPending && !(hasLocalPath && localFileExists);
}

// Keeps a second book with the same "Author - Title.epub" name from replacing
// the first; the content-id suffix is what the path link uses to tell them
// apart. Higher attempts add a numeric tail so a colliding suffixed file is
// never overwritten.
inline std::string destinationCandidate(const std::string& path, const std::string& contentId,
                                        const unsigned attempt) {
  if (attempt == 0) return path;
  std::string suffix = " [" + contentId.substr(0, 8);
  if (attempt > 1) suffix += "-" + std::to_string(attempt);
  suffix += "]";
  const size_t dot = path.rfind('.');
  if (dot == std::string::npos) return path + suffix;
  return path.substr(0, dot) + suffix + path.substr(dot);
}

inline std::string withContentSuffix(std::string path, const std::string& contentId) {
  return destinationCandidate(path, contentId, 1);
}

inline bool metadataFailureSkipsBook(const bool notFound, const bool badData) { return notFound || badData; }

inline bool shouldOpenShelfForAutoDownload(const bool autoDownload, const bool hasNewBooks,
                                           const bool hasMissingRows) {
  return autoDownload && (hasNewBooks || hasMissingRows);
}

inline bool shouldClearPendingUpload(const bool ok, const bool notFound) { return ok || notFound; }

}  // namespace kobo
