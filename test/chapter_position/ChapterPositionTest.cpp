#include <gtest/gtest.h>

#include "KoboSync/KoboSyncTypes.h"
#include "src/activities/reader/ChapterPosition.h"

// The reader menu header and the go-to-percent seed read a ChapterPosition
// while the section may be released (#3434). A position rebuilt from the
// cached 0-based page and total must render exactly like the live one.

TEST(ChapterPositionTest, DisplayPageIsOneBased) {
  EXPECT_EQ((ChapterPosition{0, 48}).displayPage(), 1);
  EXPECT_EQ((ChapterPosition{10, 48}).displayPage(), 11);
  EXPECT_EQ((ChapterPosition{47, 48}).displayPage(), 48);
}

TEST(ChapterPositionTest, CachedPositionKeepsChapterClause) {
  // nextPageNumber / cachedChapterTotalPageCount as saved before a child
  // screen released the section. The header only shows "Chapter: X/Y" when a
  // total is known, so this is the guard that #3434 tripped.
  const ChapterPosition cached{10, 48};
  EXPECT_TRUE(cached.hasTotal());
  EXPECT_EQ(cached.displayPage(), 11);
  EXPECT_EQ(cached.totalPages, 48);
}

TEST(ChapterPositionTest, UnknownTotalHasNoFraction) {
  const ChapterPosition unknown{5, 0};
  EXPECT_FALSE(unknown.hasTotal());
  EXPECT_FLOAT_EQ(unknown.pageEndFraction(), 0.0f);
  EXPECT_FALSE(unknown.isLastPage());
  EXPECT_FALSE((ChapterPosition{}).hasTotal());
}

TEST(ChapterPositionTest, LastPageUsesPageEndFraction) {
  const ChapterPosition last{99, 100};
  EXPECT_TRUE(last.isLastPage());
  EXPECT_FLOAT_EQ(last.pageEndFraction(), 1.0f);
  EXPECT_FALSE((ChapterPosition{98, 100}).isLastPage());
  EXPECT_FLOAT_EQ((ChapterPosition{98, 100}).pageEndFraction(), 0.99f);
  EXPECT_FLOAT_EQ((ChapterPosition{0, 10}).pageEndFraction(), 0.1f);
}

TEST(ChapterPositionTest, CachedLastPageRecognizesBookEnd) {
  const ChapterPosition last{99, 100, true};
  EXPECT_TRUE(last.isLastPageOfBook(2, 3));
  EXPECT_FALSE(last.isLastPageOfBook(1, 3));
  EXPECT_FALSE((ChapterPosition{98, 100, true}).isLastPageOfBook(2, 3));
  EXPECT_FALSE((ChapterPosition{5, 0, true}).isLastPageOfBook(2, 3));
  EXPECT_FALSE(last.isLastPageOfBook(0, 0));
}

TEST(ChapterPositionTest, UnconfirmedEstimatedLastPageIsNotBookEnd) {
  const ChapterPosition estimated{99, 100};
  EXPECT_FALSE(estimated.isLastPageOfBook(2, 3));
}

TEST(ChapterPositionTest, PageEndProgressCapsUntilConfirmedBookEnd) {
  EXPECT_EQ(book_progress::percentFromFraction(0.425f, false), 43);
  EXPECT_EQ(book_progress::basisPointsFromFraction(0.425f, false), 4250);
  EXPECT_EQ(book_progress::percentFromFraction(1.0f, false), 99);
  EXPECT_EQ(book_progress::basisPointsFromFraction(1.0f, false), 9900);
  EXPECT_LT(book_progress::basisPointsFromFraction(1.0f, false), kobo::FINISHED_BASIS_POINTS);
  EXPECT_EQ(kobo::readStatusFor(book_progress::basisPointsFromFraction(1.0f, false)), kobo::ReadStatus::Reading);
  EXPECT_EQ(book_progress::percentFromFraction(1.0f, true), 100);
  EXPECT_EQ(book_progress::basisPointsFromFraction(1.0f, true), 10000);
  EXPECT_EQ(kobo::readStatusFor(book_progress::basisPointsFromFraction(1.0f, true)), kobo::ReadStatus::Finished);
}

TEST(ChapterPositionTest, PageEndFractionMatchesDisplayedAndQueuedBasis) {
  const ChapterPosition position{24, 100};
  EXPECT_FLOAT_EQ(position.pageEndFraction(), 0.25f);
  EXPECT_EQ(book_progress::percentFromFraction(position.pageEndFraction(), false), 25);
  EXPECT_EQ(book_progress::basisPointsFromFraction(position.pageEndFraction(), false), 2500);
}

TEST(ChapterPositionTest, EvaluatesAtCompileTime) {
  static_assert(ChapterPosition{10, 48}.displayPage() == 11);
  static_assert(ChapterPosition{10, 48}.hasTotal());
  static_assert(!ChapterPosition{10, 0}.hasTotal());
  static_assert(ChapterPosition{47, 48}.isLastPage());
  static_assert(!ChapterPosition{46, 48}.isLastPage());
}
