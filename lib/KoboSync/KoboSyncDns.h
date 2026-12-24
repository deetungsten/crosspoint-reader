#pragma once

#include "KoboSyncConfig.h"

#if CROSSPOINT_KOBO_SYNC

#include <Arduino.h>
#include <cstdint>

namespace kobo {

using DnsCancelPredicate = bool (*)(void*);

// Resolve without blocking the application task past budgetMs. The callback
// owns a refcounted lookup record after an in-progress lwIP request.
bool resolveHost(const char* hostname, uint32_t start, uint32_t budgetMs, DnsCancelPredicate cancel,
                 void* cancelContext, IPAddress& out);

}  // namespace kobo

#endif  // CROSSPOINT_KOBO_SYNC
