#include <HalStorage.h>
#include <Mobi.h>
#include <gtest/gtest.h>

#include <random>
#include <string>
#include <vector>

namespace {
constexpr char BOOK[] = "/book.mobi";
constexpr char EPUB[] = "/book.epub";

void put16(std::string& to, const size_t at, const uint32_t value) {
  to[at] = static_cast<char>(value >> 8);
  to[at + 1] = static_cast<char>(value);
}
void put32(std::string& to, const size_t at, const uint32_t value) {
  put16(to, at, value >> 16);
  put16(to, at + 2, value);
}

// A book in the old format, without compression.
std::string makeBook(const std::string& html, const bool utf8, const uint16_t compression = 1,
                     const uint16_t encryption = 0) {
  std::vector<std::string> records(1);
  for (size_t at = 0; at < html.size(); at += 4096) records.push_back(html.substr(at, 4096));
  std::string& head = records[0];
  head.assign(16 + 232, '\0');
  put16(head, 0, compression);
  put32(head, 4, html.size());
  put16(head, 8, records.size() - 1);
  put16(head, 10, 4096);
  put16(head, 12, encryption);
  head.replace(16, 4, "MOBI");
  put32(head, 20, 232);
  put32(head, 28, utf8 ? 65001 : 1252);
  put32(head, 36, 6);
  for (const size_t at : {108, 112, 0xF4}) put32(head, at, 0xFFFFFFFF);
  const std::string title = "Salt & Stone";
  put32(head, 84, head.size());
  put32(head, 88, title.size());
  head[95] = 7;
  head += title;
  records.push_back("end");

  std::string book(78 + records.size() * 8 + 2, '\0');
  book.replace(60, 8, "BOOKMOBI");
  put16(book, 76, records.size());
  size_t at = book.size();
  for (size_t i = 0; i < records.size(); ++i) {
    put32(book, 78 + i * 8, at);
    at += records[i].size();
  }
  for (const auto& record : records) book += record;
  return book;
}

mobi::Result convert(const std::string& book) {
  Storage.files.clear();
  Storage.files[BOOK] = std::make_shared<std::string>(book);
  return mobi::toEpub(BOOK, EPUB);
}

// The files are stored as they are, so they can be cut out.
std::string page(const std::string& name) {
  const std::string& epub = *Storage.files.at(EPUB);
  const size_t at = epub.find(name + "<?xml");
  if (at == std::string::npos) return {};
  const std::string text = epub.substr(at + name.size());
  const size_t body = text.find("<body>") + 6;
  return text.substr(body, text.find("</body>") - body);
}
}  // namespace

TEST(Mobi, CleansOldHtml) {
  ASSERT_EQ(convert(makeBook("<html><head><guide></guide></head><body><P align=center>A & B<P>One <i>two <b>three</i> "
                             "four</b><br>five <!-- no > no -->six < seven</body></html>",
                             true)),
            mobi::Result::Ok);
  EXPECT_EQ(page("t0000.xhtml"),
            "<p style=\"text-align:center;\">A &amp; B</p><p>One <i>two <b>three</b></i><b> four</b><br/>five six &lt; "
            "seven</p>");
}

TEST(Mobi, ClosesRowsAndEntries) {
  ASSERT_EQ(convert(makeBook("<ul><li>a<li>b</ul><table><tr><td>1<td>2<tr><td>3</table>", true)), mobi::Result::Ok);
  EXPECT_EQ(page("t0000.xhtml"),
            "<ul><li>a</li><li>b</li></ul><table><tr><td>1</td><td>2</td></tr><tr><td>3</td></tr></table>");
}

TEST(Mobi, ReadsTheWindowsCodePage) {
  ASSERT_EQ(convert(makeBook("<p>M\xFCller\x92s \x80 5 &#146;</p>", false)), mobi::Result::Ok);
  EXPECT_EQ(page("t0000.xhtml"), "<p>Müller’s € 5 ’</p>");
}

TEST(Mobi, DropsWhatIsNoUtf8) {
  ASSERT_EQ(convert(makeBook("<p>a\xC3 b\xFF\x01\xE2\x82\xAC</p>", true)), mobi::Result::Ok);
  EXPECT_EQ(page("t0000.xhtml"), "<p>a? b?€</p>");
}

TEST(Mobi, SplitsChaptersAndKeepsLinks) {
  const std::string first = "<b><p>One <a filepos=0000000090>on</a></p>";
  std::string html = first + "<mbp:pagebreak/><mbp:pagebreak/><p>";
  html.resize(90, '.');
  html += "Two</p></b>";
  ASSERT_EQ(convert(makeBook(html, true)), mobi::Result::Ok);
  EXPECT_NE(page("t0000.xhtml").find("<a href=\"t0001.xhtml#p5a\">on</a>"), std::string::npos);
  EXPECT_NE(page("t0001.xhtml").find("<a id=\"p5a\"></a>Two</p></b>"), std::string::npos);
  EXPECT_EQ(page("t0002.xhtml"), "");
}

TEST(Mobi, TakesPalmDocApart) {
  // Plain letters, a copy of three from six back, and a letter with a space before it.
  ASSERT_EQ(convert(makeBook("<p>abcabc\x80\x30\xE4</p>", true, 2)), mobi::Result::Ok);
  EXPECT_EQ(page("t0000.xhtml"), "<p>abcabcabc d</p>");
}

TEST(Mobi, SaysWhatIsWrong) {
  EXPECT_EQ(convert(makeBook("<p>a</p>", true, 1, 2)), mobi::Result::Protected);
  mobi::Info info;
  EXPECT_EQ(mobi::readInfo(BOOK, info), mobi::Result::Ok);
  EXPECT_EQ(info.title, "Salt & Stone");
  EXPECT_EQ(info.language, "de");
  EXPECT_EQ(convert("PK, not a book"), mobi::Result::NotMobi);
  EXPECT_EQ(Storage.files.size(), 1u);
}

TEST(Mobi, SurvivesDamage) {
  const std::string whole = makeBook("<html><body><p>a &amp; b<a filepos=9>c</a><mbp:pagebreak/><p>d", true, 2);
  std::mt19937 random(1);
  for (int i = 0; i < 3000; ++i) {
    std::string book = whole;
    for (int k = 0; k < 4; ++k) book[random() % book.size()] = static_cast<char>(random());
    if (i % 5 == 0) book.resize(random() % book.size());
    const bool good = convert(book) == mobi::Result::Ok;
    EXPECT_EQ(Storage.files.count(EPUB), good ? 1u : 0u);
    EXPECT_EQ(Storage.files.size(), good ? 2u : 1u);
  }
}
