#include "KoboSyncActionActivity.h"

#include "KoboSyncConfig.h"

#if CROSSPOINT_KOBO_SYNC

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>

#include <cstdio>

#include "KoboCatalog.h"
#include "KoboCredentialStore.h"
#include "KoboDownloadPlan.h"
#include "KoboSyncClient.h"
#include "MappedInputManager.h"
#include "activities/library/KoboShelfActivity.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/KoboSyncService.h"
#include "util/TaskWatchdog.h"

void KoboSyncActionActivity::onEnter() {
  Activity::onEnter();
  state = State::RUNNING;
  statusMessage = tr(STR_KOBO_SYNCING);

  if (WiFi.status() == WL_CONNECTED) {
    requestUpdate();
    return;
  }

  shouldTearDownWifiOnExit = true;
  launchWifiSelection();
}

void KoboSyncActionActivity::onExit() {
  Activity::onExit();
  // Release a radio this activity brought up without rebooting. WIFI_OFF also
  // tears down the driver heap, which the removed restart used to reclaim.
  if (shouldTearDownWifiOnExit && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
}

void KoboSyncActionActivity::launchWifiSelection() {
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) { onWifiSelectionComplete(!result.isCancelled); });
}

void KoboSyncActionActivity::onWifiSelectionComplete(const bool connected) {
  if (!connected) {
    state = State::FAILED;
    statusMessage = tr(STR_WIFI_CONN_FAILED);
    requestUpdate(true);
    return;
  }
  state = State::RUNNING;
  requestUpdate(true);
}

void KoboSyncActionActivity::runAction() {
  if (WiFi.status() != WL_CONNECTED) {
    state = State::FAILED;
    statusMessage = tr(STR_WIFI_CONN_FAILED);
    requestUpdate(true);
    return;
  }

  const auto result = KoboSyncService::runFullSync(/*headless=*/false, {}, pollSyncCancel, this);
  if (result.error == KoboSyncClient::OK) {
    char message[64];
    snprintf(message, sizeof(message), tr(STR_KOBO_BOOKS_SYNCED), static_cast<unsigned>(result.books));
    statusMessage = message;
    state = State::SUCCESS;
  } else {
    state = State::FAILED;
    statusMessage = result.catalogOpenFailed ? tr(STR_MEMORY_ERROR) : KoboSyncClient::errorString(result.error);
    LOG_ERR("KOBO", "Settings action failed: %s", statusMessage.c_str());
  }
  requestUpdate(true);

  // New rows or previously-missing catalog files are waiting on SD; hand off
  // to the shelf so the shared download screen can show per-book progress. The
  // success screen stays underneath.
  bool hasMissingRows = false;
  if (result.error == KoboSyncClient::OK && KOBO_STORE.getAutoDownload() && result.books == 0) {
    KoboCatalog catalog;
    if (catalog.open()) {
      hasMissingRows = catalog.hasPendingDownload();
      catalog.close();
    }
  }
  if (result.error == KoboSyncClient::OK &&
      kobo::shouldOpenShelfForAutoDownload(KOBO_STORE.getAutoDownload(), result.books > 0, hasMissingRows)) {
    auto shelf = makeUniqueNoThrow<KoboShelfActivity>(renderer, mappedInput, /*resumeDownloads=*/true);
    if (!shelf) {
      LOG_ERR("KOBO", "OOM: Kobo shelf for auto-download");
      return;
    }
    activityManager.pushActivity(std::move(shelf));
  }
}

bool KoboSyncActionActivity::pollSyncCancel(void* user) {
  auto* self = static_cast<KoboSyncActionActivity*>(user);
  resetTaskWatchdogIfSubscribed();
  self->mappedInput.update(true);
  return self->mappedInput.wasPressed(MappedInputManager::Button::Back) ||
         self->mappedInput.wasReleased(MappedInputManager::Button::Back) || self->mappedInput.wasHomeGesture();
}

void KoboSyncActionActivity::loop() {
  if (state == State::RUNNING) {
    // Paint the status line before the blocking network call; without this the
    // screen would still show the settings list while TLS runs.
    requestUpdateAndWait();
    runAction();
    return;
  }

  int tapX = 0;
  int tapY = 0;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(tapX, tapY)) {
    finishAction();
  }
}

void KoboSyncActionActivity::finishAction() {
  if (returnToHome) {
    // The manager maps the current activity name to the Kobo Sync Home row.
    onGoHome();
  } else {
    finish();
  }
}

void KoboSyncActionActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_KOBO_SYNC));

  const int midY = renderer.getScreenHeight() / 2;
  if (state == State::RUNNING) {
    renderer.drawCenteredText(UI_12_FONT_ID, midY, statusMessage.c_str(), true, EpdFontFamily::BOLD);
  } else if (state == State::SUCCESS) {
    renderer.drawCenteredText(UI_12_FONT_ID, midY - 12, tr(STR_KOBO_SYNC_COMPLETE), true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, midY + 18, statusMessage.c_str());
  } else {
    renderer.drawCenteredText(UI_12_FONT_ID, midY - 12, tr(STR_KOBO_SYNC_FAILED), true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, midY + 18, statusMessage.c_str());
  }

  if (state != State::RUNNING) {
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }
  renderer.displayBuffer();
}

#endif  // CROSSPOINT_KOBO_SYNC
