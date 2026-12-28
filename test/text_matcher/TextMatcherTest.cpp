#include "TextMatcher.h"

#include <Utf8.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "ChapterTextSearch.h"

namespace {

struct Hit {
  uint32_t offset;
  uint32_t end;
  std::string text;
};

struct Search {
  std::vector<Hit> hits;
  size_t most = 1000;
  TextMatcher matcher;
  uint32_t offset = 0;

  explicit Search(const std::string& query) : matcher(query, &Search::found, this) { matcher.begin(); }
  static bool found(void* context, const uint32_t offset, const uint32_t end, const std::string& text) {
    auto& self = *static_cast<Search*>(context);
    self.hits.push_back({offset, end, text});
    return self.hits.size() < self.most;
  }
  Search& read(const std::string& text) {
    const auto* s = reinterpret_cast<const unsigned char*>(text.c_str());
    while (*s != 0) matcher.letter(utf8NextCodepoint(&s), offset++);
    return *this;
  }
  Search& gap() {
    matcher.gap();
    return *this;
  }
  std::vector<Hit>& done() {
    matcher.end();
    return hits;
  }
};

std::vector<Hit> in(const std::string& text, const std::string& query) { return Search(query).read(text).done(); }

}  // namespace

TEST(TextMatcher, FindsWordsWithoutCaseAccentsOrPunctuation) {
  EXPECT_EQ(in("The naïve Café-Owner spoke.", "cafe owner").size(), 1u);
  EXPECT_EQ(in("The naive cafe owner spoke.", "NAÏVE café").size(), 1u);
  EXPECT_EQ(in("“Mr. Darcy’s aunt”", "mr darcy").size(), 1u);
  EXPECT_EQ(in("It was Darcy’s.", "darcy's").size(), 1u);
  EXPECT_EQ(in("Die Straße", "strasse").size(), 1u);
  EXPECT_EQ(in("Анна Каренина", "анна").size(), 1u);
}

TEST(TextMatcher, MatchesBeginWithAWord) {
  EXPECT_EQ(in("Joanna met Anna and Annabel.", "anna").size(), 1u);  // the two are in one piece of text
  EXPECT_TRUE(in("Joanna", "anna").empty());
  EXPECT_EQ(in("我们在北京见面", "北京").size(), 1u);
}

TEST(TextMatcher, OffsetIsTheFirstLetter) {
  const auto hits = in("One two  three", "three");
  ASSERT_EQ(hits.size(), 1u);
  EXPECT_EQ(hits[0].offset, 9u);
  EXPECT_EQ(hits[0].end, 14u);
}

TEST(TextMatcher, PassesOverWhatIsNotDrawn) {
  const auto hits = in("at mid\u00ADnight", "midnight");
  ASSERT_EQ(hits.size(), 1u);
  EXPECT_EQ(hits[0].text, "at midnight");
  EXPECT_EQ(in("cafe\u0301 noir", "café noir").size(), 1u);
}

TEST(TextMatcher, ParagraphsKeepWordsApart) {
  EXPECT_TRUE(Search("onetwo").read("one").gap().read("two").done().empty());
  EXPECT_EQ(Search("one two").read("one").gap().read("two").done().size(), 1u);
  EXPECT_EQ(Search("zanzibar").read("Zanzi").read("bar").done().size(), 1u);
}

TEST(TextMatcher, OverlappingBeginnings) {
  EXPECT_EQ(in("tom tom tommy", "tom tommy").size(), 1u);
  EXPECT_EQ(in("a a a b", "a a b").size(), 1u);
}

TEST(TextMatcher, ShowsSomeOfTheTextAround) {
  std::string text;
  for (int i = 0; i < 500; ++i) text += "word" + std::to_string(i) + " ";
  const auto hits = in(text, "word300");
  ASSERT_EQ(hits.size(), 1u);
  EXPECT_EQ(hits[0].text.rfind("...word298 word299 word300 word301", 0), 0u) << hits[0].text;
  EXPECT_LT(hits[0].text.size(), 3 + TextMatcher::BEFORE + 2 * TextMatcher::AFTER);
  EXPECT_NE(hits[0].text.back(), ' ');
  EXPECT_EQ(in("Short.", "short")[0].text, "Short.");
}

TEST(TextMatcher, LongTextWithoutSpacesIsCutBetweenLetters) {
  std::string text;
  for (int i = 0; i < 700; ++i) text += "あ";
  const auto hits = in(text + "北京" + text, "北京");
  ASSERT_EQ(hits.size(), 1u);
  const auto* s = reinterpret_cast<const unsigned char*>(hits[0].text.c_str());
  while (*s != 0) EXPECT_NE(utf8NextCodepoint(&s), 0xFFFDu);
}

TEST(TextMatcher, StopsWhenToldTo) {
  Search search("word");
  search.most = 2;
  for (int i = 0; i < 50; ++i) search.read("word and then a good many others that are not it, all in a row, until it comes. ");
  EXPECT_EQ(search.done().size(), 2u);
  EXPECT_TRUE(search.matcher.stopped());
}

TEST(TextMatcher, NothingToLookFor) {
  EXPECT_FALSE(Search("").matcher.valid());
  EXPECT_FALSE(Search(" ... ").matcher.valid());
  EXPECT_TRUE(in("a b c", "?!").empty());
  EXPECT_TRUE(Search(std::string(200, 'x')).matcher.valid());
}

namespace {
std::vector<Hit> inChapter(const std::string& html, const std::string& query, const size_t piece = 7) {
  Search search(query);
  ChapterTextSearch text(search.matcher);
  for (size_t at = 0; at < html.size(); at += piece) {
    if (!text.feed(html.data() + at, std::min(piece, html.size() - at))) break;
  }
  EXPECT_TRUE(text.finish());
  return search.hits;
}
}  // namespace

TEST(ChapterTextSearch, SeesTheTextAsItIsRead) {
  const std::string html =
      "<!DOCTYPE html PUBLIC \"-//W3C//DTD XHTML 1.1//EN\" \"xhtml11.dtd\">"
      "<html><head><title>Anna</title><style>anna {}</style></head><body><h1>One</h1>"
      "<p>It was <i>Zanzi</i><b>bar</b> at mid&shy;night,&nbsp;said Anna.</p><p>End</p></body></html>";
  EXPECT_EQ(inChapter(html, "zanzibar at midnight said").size(), 1u);
  EXPECT_EQ(inChapter(html, "anna").size(), 1u);
  EXPECT_TRUE(inChapter(html, "oneit").empty());
  const auto hits = inChapter(html, "zanzibar");
  ASSERT_EQ(hits.size(), 1u);
  EXPECT_EQ(hits[0].offset, 10u);  // "One" and "It was " come before
  EXPECT_EQ(hits[0].end, 18u);
}
