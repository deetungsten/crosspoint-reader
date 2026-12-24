#pragma once

#include "KoboSyncConfig.h"

#if CROSSPOINT_KOBO_SYNC

namespace kobo {

// calibre-web's HandleStateRequest indexes ContentSourceProgressPercent
// unconditionally, so it must always be present. This firmware tracks only
// whole-book progress; preserve an existing source-specific value from the
// server and fall back to the whole-book percent only when none exists.
inline float contentSourceProgressPercent(const bool hasExisting, const float existing, const float wholeBookPercent) {
  const float value = hasExisting ? existing : wholeBookPercent;
  return value < 0.0f ? 0.0f : (value > 100.0f ? 100.0f : value);
}

}  // namespace kobo

#endif  // CROSSPOINT_KOBO_SYNC
