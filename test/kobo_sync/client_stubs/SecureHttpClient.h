#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "Arduino.h"

namespace fakeHttp {

struct Reply {
  int status = 200;
  std::string body;
  std::string syncToken;
  std::string syncHeader;
  std::string setCookie;
  bool aborted = false;
};

struct Request {
  std::string method;
  std::string url;
  std::string body;
  std::vector<std::pair<std::string, std::string>> headers;
};

inline std::vector<Reply> replies;
inline size_t nextReply = 0;
inline std::vector<Request> requests;
inline bool failBegin = false;

inline void reset() {
  replies.clear();
  nextReply = 0;
  requests.clear();
  failBegin = false;
}

inline void reply(const int status, std::string body = "", std::string syncToken = "", std::string syncHeader = "",
                  std::string setCookie = "", const bool aborted = false) {
  replies.push_back(Reply{status, std::move(body), std::move(syncToken), std::move(syncHeader), std::move(setCookie),
                          aborted});
}

}  // namespace fakeHttp

namespace freeink {

class SecureHttpClient {
 public:
  using DataCallback = std::function<bool(const uint8_t* data, size_t len)>;

  void setInsecure() {}
  void setTimeout(uint32_t) {}
  void setUserAgent(const char*) {}
  void setUserAgent(const std::string&) {}

  bool begin(const std::string& url) {
    url_ = url;
    host_ = "127.0.0.1";
    headers_.clear();
    responseHeaders_.clear();
    aborted_ = false;
    return !fakeHttp::failBegin;
  }

  void addHeader(const std::string& name, const std::string& value) { headers_.emplace_back(name, value); }
  const std::string& host() const { return host_; }
  void setResolvedAddress(const IPAddress&) {}

  int GET(const DataCallback& onData, const std::function<bool()>& shouldAbort = nullptr) {
    return send("GET", nullptr, 0, onData, shouldAbort);
  }

  int sendRequest(const char* method, const uint8_t* data, const size_t length, const DataCallback& onData,
                  const std::function<bool()>& shouldAbort = nullptr) {
    return send(method, data, length, onData, shouldAbort);
  }

  const std::string& getHeader(const std::string& name) const {
    static const std::string empty;
    std::string key = name;
    std::transform(key.begin(), key.end(), key.begin(),
                   [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto found = responseHeaders_.find(key);
    return found == responseHeaders_.end() ? empty : found->second;
  }

  bool aborted() const { return aborted_; }

 private:
  int send(const char* method, const uint8_t* data, const size_t length, const DataCallback& onData,
           const std::function<bool()>& shouldAbort) {
    fakeHttp::Request request;
    request.method = method;
    request.url = url_;
    request.headers = headers_;
    if (data != nullptr && length != 0) request.body.assign(reinterpret_cast<const char*>(data), length);
    fakeHttp::requests.push_back(request);

    fakeHttp::Reply reply;
    if (fakeHttp::nextReply < fakeHttp::replies.size()) reply = fakeHttp::replies[fakeHttp::nextReply++];
    if (!reply.syncToken.empty()) responseHeaders_["x-kobo-synctoken"] = reply.syncToken;
    if (!reply.syncHeader.empty()) responseHeaders_["x-kobo-sync"] = reply.syncHeader;
    if (!reply.setCookie.empty()) responseHeaders_["set-cookie"] = reply.setCookie;

    aborted_ = reply.aborted;
    if (aborted_) return reply.status;
    if (shouldAbort != nullptr && shouldAbort()) {
      aborted_ = true;
      return reply.status;
    }
    if (reply.status > 0 && onData != nullptr && !reply.body.empty()) {
      if (!onData(reinterpret_cast<const uint8_t*>(reply.body.data()), reply.body.size())) {
        aborted_ = true;
      }
    }
    return reply.status;
  }

  std::string url_;
  std::string host_;
  std::vector<std::pair<std::string, std::string>> headers_;
  std::map<std::string, std::string> responseHeaders_;
  bool aborted_ = false;
};

}  // namespace freeink
