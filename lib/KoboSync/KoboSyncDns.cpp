#include "KoboSyncDns.h"

#if CROSSPOINT_KOBO_SYNC

#include <esp_err.h>
#include <esp_task_wdt.h>
#include <lwip/dns.h>
#include <lwip/ip_addr.h>
#include <lwip/priv/tcpip_priv.h>

#include <atomic>
#include <cstring>
#include <new>

#include "KoboPreSleepSync.h"

namespace kobo {
namespace {

constexpr size_t DNS_HOSTNAME_BUFFER_SIZE = 256;

struct DnsLookup {
  // The polling caller and lwIP's callback each own one reference. A timeout
  // therefore cannot leave the callback with a dangling stack or heap pointer.
  std::atomic<int> refs{2};
  std::atomic<bool> completed{false};
  std::atomic<bool> found{false};
  ip_addr_t address{};
  char hostname[DNS_HOSTNAME_BUFFER_SIZE]{};
};

void resetDnsWatchdog() {
  if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_reset();
}

void releaseDnsLookup(DnsLookup* lookup) {
  if (lookup->refs.fetch_sub(1, std::memory_order_acq_rel) == 1) delete lookup;
}

void dnsCallback(const char* /*name*/, const ip_addr_t* ipaddr, void* arg) {
  auto* lookup = static_cast<DnsLookup*>(arg);
  if (ipaddr != nullptr) {
    lookup->address = *ipaddr;
    lookup->found.store(true, std::memory_order_release);
  }
  lookup->completed.store(true, std::memory_order_release);
  releaseDnsLookup(lookup);
}

struct DnsApiCall {
  tcpip_api_call_data base;
  const char* hostname;
  ip_addr_t* address;
  dns_found_callback callback;
  void* callbackArgument;
  u8_t addressType;
};

err_t startDnsApiCall(tcpip_api_call_data* raw) {
  auto* call = reinterpret_cast<DnsApiCall*>(raw);
  return dns_gethostbyname_addrtype(call->hostname, call->address, call->callback, call->callbackArgument,
                                    call->addressType);
}

}  // namespace

bool resolveHost(const char* hostname, const uint32_t start, const uint32_t budgetMs,
                 const DnsCancelPredicate cancel, void* cancelContext, IPAddress& out) {
  if (hostname == nullptr || hostname[0] == '\0') return false;
  IPAddress literal;
  if (literal.fromString(hostname)) {
    out = literal;
    return true;
  }

  const size_t hostnameLen = strlen(hostname);
  if (hostnameLen >= DNS_HOSTNAME_BUFFER_SIZE) return false;
  auto* lookup = new (std::nothrow) DnsLookup();
  if (!lookup) return false;
  memcpy(lookup->hostname, hostname, hostnameLen + 1);
  DnsApiCall call{{}, lookup->hostname, &lookup->address, dnsCallback, lookup, LWIP_DNS_ADDRTYPE_IPV4_IPV6};
  const err_t err = tcpip_api_call(startDnsApiCall, &call.base);
  if (err == ERR_OK) {
    out = IPAddress(&lookup->address);
    releaseDnsLookup(lookup);
    releaseDnsLookup(lookup);
    return true;
  }
  if (err != ERR_INPROGRESS) {
    releaseDnsLookup(lookup);
    releaseDnsLookup(lookup);
    return false;
  }

  while (!lookup->completed.load(std::memory_order_acquire)) {
    resetDnsWatchdog();
    if (cancel != nullptr && cancel(cancelContext)) {
      releaseDnsLookup(lookup);
      return false;
    }
    if (probeBudgetExpired(start, millis(), budgetMs)) {
      releaseDnsLookup(lookup);
      return false;
    }
    delay(10);
  }
  const bool found = lookup->found.load(std::memory_order_acquire);
  if (found) out = IPAddress(&lookup->address);
  releaseDnsLookup(lookup);
  return found;
}

}  // namespace kobo

#endif  // CROSSPOINT_KOBO_SYNC
