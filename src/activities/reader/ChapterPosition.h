#pragma once

// Position within the current chapter for reader chrome (menu header, go-to
// percent, progress sync). The section is released while child screens are
// up, so EpubReaderActivity::chapterPosition() falls back to the values cached
// before that reset; this type only carries the numbers and their display
// rules, so cached numeric position/display values mirror the live position.
// A book-end result additionally requires bookEndConfirmed; an estimated cached
// total alone is not confirmation.
struct ChapterPosition {
  int pageIndex = 0;              // 0-based page within the chapter
  int totalPages = 0;             // best-known chapter page count, 0 while unknown
  bool bookEndConfirmed = false;  // live fully laid-out final page of the book

  // 1-based page number as shown to the reader.
  constexpr int displayPage() const { return pageIndex + 1; }
  constexpr bool hasTotal() const { return totalPages > 0; }
  // Fraction at the end of the current page, matching the reader chrome.
  constexpr float pageEndFraction() const {
    if (!hasTotal()) return 0.0f;
    const float fraction = static_cast<float>(pageIndex + 1) / static_cast<float>(totalPages);
    return fraction > 1.0f ? 1.0f : fraction;
  }
  constexpr bool isLastPage() const { return hasTotal() && pageIndex >= totalPages - 1; }
  // Last page of the book's final spine, only when a live fully laid-out page
  // confirmed the end; an estimated cached total is not proof.
  constexpr bool isLastPageOfBook(const int spineIndex, const int spineCount) const {
    return bookEndConfirmed && spineCount > 0 && spineIndex == spineCount - 1 && isLastPage();
  }
};

// Shared whole-book progress conversion for the reader chrome, screenshot
// percent, close-time queue, and sync upload. Only a confirmed book-end
// position reports 100%; rounding or an estimated last page caps at 99% so the
// finished threshold is not reached early.
namespace book_progress {

inline constexpr int percentFromFraction(const float fraction, const bool atBookEnd) {
  if (atBookEnd) return 100;
  const float clamped = fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
  const int percent = static_cast<int>(clamped * 100.0f + 0.5f);
  return percent > 99 ? 99 : percent;
}

inline constexpr int basisPointsFromFraction(const float fraction, const bool atBookEnd) {
  if (atBookEnd) return 10000;
  const float clamped = fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
  const int basisPoints = static_cast<int>(clamped * 10000.0f + 0.5f);
  return basisPoints > 9900 ? 9900 : basisPoints;
}

}  // namespace book_progress
