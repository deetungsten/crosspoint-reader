#include <gtest/gtest.h>

#include "Logging/UrlRedaction.h"

TEST(UrlRedaction, RedactsKoboAuthTokenSegment) {
  EXPECT_EQ(redactUrlForLog("http://192.168.1.50:8083/kobo/secret-token/v1/library/sync"),
            "http://192.168.1.50:8083/kobo/<redacted>/v1/library/sync");
  EXPECT_EQ(redactUrlForLog("https://books.example.com/kobo/token"), "https://books.example.com/kobo/<redacted>");
  EXPECT_EQ(redactUrlForLog("https://books.example.com/kobo/token?x=1"),
            "https://books.example.com/kobo/<redacted>?x=1");
}

TEST(UrlRedaction, LeavesOtherUrlsAlone) {
  EXPECT_EQ(redactUrlForLog("http://192.168.1.50:8083/opds/feed"), "http://192.168.1.50:8083/opds/feed");
  EXPECT_EQ(redactUrlForLog(""), "");
  EXPECT_EQ(redactUrlForLog("https://example.com/notkobo/token"), "https://example.com/notkobo/token");
}
