#include <gtest/gtest.h>

#include <map>

#include "localsend/LocalSendReceiver.h"

using namespace localsend;

namespace {

struct FakeCard : bookpush::Card {
  std::map<std::string, std::string> books;
  std::string part;
  bool open = false;
  bool full = false;
  bool isBook(const std::string& name) override { return name.ends_with(".epub") || name.ends_with(".txt"); }
  bool exists(const std::string& name) override { return books.count(name) != 0; }
  bool begin() override {
    EXPECT_FALSE(open) << "two books at once";
    part.clear();
    return open = true;
  }
  bool write(const uint8_t* data, const size_t len) override {
    if (full) return false;
    part.append(reinterpret_cast<const char*>(data), len);
    return true;
  }
  bool finish(const std::string& name) override {
    books[name] = part;
    open = false;
    return true;
  }
  void discard() override { open = false; }
};

uint32_t counter = 0;
uint32_t nextRandom() { return ++counter * 2654435761u; }

constexpr uint32_t PHONE = 0x0A000005;
constexpr uint32_t LAPTOP = 0x0A000006;

class LocalSend : public testing::Test {
 protected:
  void SetUp() override { r.open({"CrossDeck A1B2", "X4 Pro", "me"}); }

  void feed(const int slot, const std::string& bytes) {
    r.received(slot, reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size(), now);
  }

  // One whole exchange. The answer, or "" when there is none yet.
  std::string ask(const int slot, const std::string& request, const uint32_t peer = PHONE) {
    r.connected(slot, peer, now);
    feed(slot, request);
    return answer(slot);
  }

  std::string answer(const int slot) {
    const std::string out = r.takeOutput(slot);
    if (r.finished(slot)) r.closed(slot);
    return out;
  }

  static std::string post(const std::string& path, const std::string& body) {
    return "POST /api/localsend/v2/" + path + " HTTP/1.1\r\nhost: x\r\ncontent-length: " + std::to_string(body.size()) +
           "\r\n\r\n" + body;
  }

  static std::string chunked(const std::string& path, const std::string& body, const size_t piece) {
    std::string text = "POST /api/localsend/v2/" + path + " HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n";
    for (size_t i = 0; i < body.size(); i += piece) {
      const std::string part = body.substr(i, piece);
      char size[16];
      snprintf(size, sizeof(size), "%zX\r\n", part.size());
      text += size + part + "\r\n";
    }
    return text + "0\r\n\r\n";
  }

  static std::string file(const std::string& id, const std::string& name, const std::string& more = "") {
    return "\"" + id + "\":{\"id\":\"" + id + "\",\"fileName\":\"" + name +
           "\",\"size\":5,\"fileType\":\"application/epub+zip\"" + more + "}";
  }

  static std::string offerOf(const std::string& files, const std::string& who = "phone") {
    return post("prepare-upload", "{\"info\":{\"alias\":\"Nice Orange\",\"version\":\"2.1\",\"fingerprint\":\"" + who +
                                      "\",\"port\":53317,\"protocol\":\"https\"},\"files\":{" + files + "}}");
  }

  static std::string field(const std::string& json, const std::string& key) {
    const size_t at = json.find("\"" + key + "\":\"");
    if (at == std::string::npos) return {};
    const size_t from = at + key.size() + 4;
    return json.substr(from, json.find('"', from) - from);
  }

  std::string upload(const std::string& accepted, const std::string& id) {
    return "upload?sessionId=" + field(accepted, "sessionId") + "&fileId=" + id + "&token=" + field(accepted, id);
  }

  std::string accepted(const std::string& files) {
    EXPECT_EQ(ask(0, offerOf(files)), "");
    r.decide(true, now);
    return answer(0);
  }

  static bool is(const std::string& answer, const int status) {
    return answer.starts_with("HTTP/1.1 " + std::to_string(status) + " ");
  }

  FakeCard card;
  Receiver r{card, nextRandom};
  uint32_t now = 1000;
};

}  // namespace

TEST_F(LocalSend, SaysWhoItIs) {
  const std::string hello = announcement({"CrossDeck A1B2", "X4 Pro", "me"}, true);
  EXPECT_NE(hello.find("\"alias\":\"CrossDeck A1B2\""), std::string::npos);
  EXPECT_NE(hello.find("\"protocol\":\"http\""), std::string::npos);
  EXPECT_NE(hello.find("\"port\":53317"), std::string::npos);
  EXPECT_NE(hello.find("\"announce\":true"), std::string::npos);

  const std::string got = ask(0, post("register", "{\"alias\":\"Phone\"}"));
  EXPECT_TRUE(is(got, 200));
  EXPECT_EQ(field(got, "alias"), "CrossDeck A1B2");
  EXPECT_EQ(field(got, "fingerprint"), "me");
  EXPECT_TRUE(is(ask(0, "GET /api/localsend/v2/info HTTP/1.1\r\n\r\n"), 200));
  EXPECT_TRUE(is(ask(0, "GET / HTTP/1.1\r\n\r\n"), 404));
}

TEST_F(LocalSend, AnswersOthersButNotItselfOrAnswers) {
  const Identity me{"a", "b", "me"};
  const auto wants = [&](const std::string& m) { return wantsAnswer(me, m.data(), m.size()); };
  EXPECT_TRUE(wants(announcement({"x", "y", "other"}, true)));
  EXPECT_FALSE(wants(announcement({"x", "y", "other"}, false)));
  EXPECT_FALSE(wants(announcement(me, true)));
  EXPECT_FALSE(wants("not json"));
}

TEST_F(LocalSend, TakesABookOnceItIsAllowed) {
  EXPECT_EQ(ask(0, offerOf(file("f1", "Dune.epub"))), "");
  EXPECT_EQ(r.phase(), Receiver::Phase::Asking);
  EXPECT_EQ(r.sender(), "Nice Orange");
  EXPECT_EQ(r.name(), "");
  r.decide(true, now);
  const std::string ok = answer(0);
  ASSERT_TRUE(is(ok, 200));
  EXPECT_EQ(r.phase(), Receiver::Phase::Receiving);
  EXPECT_EQ(r.name(), "Dune.epub");
  EXPECT_TRUE(is(ask(1, chunked(upload(ok, "f1"), "hello", 2)), 200));
  EXPECT_EQ(card.books["Dune.epub"], "hello");
  EXPECT_EQ(r.outcome(), Receiver::Outcome::Received);
  EXPECT_EQ(r.phase(), Receiver::Phase::Waiting);
}

TEST_F(LocalSend, ReadsRequestsCutAnywhere) {
  const std::string book(700, 'x');
  for (const size_t cut : {1, 2, 3, 7, 100}) {
    SCOPED_TRACE(cut);
    card.books.clear();
    r.open({"a", "b", "me"});
    const std::string offer = offerOf(file("f1", "a.epub") + "," + file("f2", "b.epub"));
    r.connected(0, PHONE, now);
    for (size_t i = 0; i < offer.size(); i += cut) feed(0, offer.substr(i, cut));
    r.decide(true, now);
    const std::string ok = answer(0);
    for (const bool pieces : {true, false}) {
      const std::string id = pieces ? "f1" : "f2";
      const std::string request = pieces ? chunked(upload(ok, id), book, 300) : post(upload(ok, id), book);
      r.connected(1, PHONE, now);
      for (size_t i = 0; i < request.size(); i += cut) feed(1, request.substr(i, cut));
      EXPECT_TRUE(is(answer(1), 200));
    }
    EXPECT_EQ(card.books["a.epub"], book);
    EXPECT_EQ(card.books["b.epub"], book);
  }
}

TEST_F(LocalSend, SaysNo) {
  ask(0, offerOf(file("f1", "Dune.epub")));
  r.decide(false, now);
  EXPECT_TRUE(is(answer(0), 403));
  EXPECT_EQ(r.outcome(), Receiver::Outcome::Declined);
  EXPECT_EQ(r.phase(), Receiver::Phase::Waiting);
}

TEST_F(LocalSend, AsksOnlyOncePerSender) {
  std::string ok = accepted(file("f1", "a.epub"));
  ask(1, post(upload(ok, "f1"), "hello"));
  EXPECT_TRUE(is(ask(0, offerOf(file("f2", "b.epub"))), 200));
  // Another device with the same claim, and the same address with another one.
  r.open({"a", "b", "me"});
  accepted(file("f3", "c.epub"));
  r.closed(0);
  now += SESSION_MS;
  r.tick(now);
  EXPECT_EQ(ask(0, offerOf(file("f4", "d.epub")), LAPTOP), "");
  r.closed(0);
  EXPECT_EQ(ask(0, offerOf(file("f4", "d.epub"), "somebody else")), "");
}

TEST_F(LocalSend, TakesOnlyBooks) {
  EXPECT_TRUE(is(ask(0, offerOf(file("f1", "cat.png"))), 403));
  EXPECT_EQ(r.outcome(), Receiver::Outcome::NoBooks);
  // A message.
  EXPECT_TRUE(is(ask(0, offerOf(file("f1", "x.txt", ",\"preview\":\"hi there\""))), 403));
  // The book of a mixed lot.
  const std::string ok = accepted(file("f1", "cat.png") + "," + file("f2", "trip/Dune.epub"));
  EXPECT_EQ(field(ok, "f1"), "");
  EXPECT_NE(field(ok, "f2"), "");
  EXPECT_TRUE(is(ask(1, post(upload(ok, "f2"), "hello")), 200));
  EXPECT_EQ(card.books.count("Dune.epub"), 1u);
}

TEST_F(LocalSend, KeepsTheBookThatIsThere) {
  card.books["Dune.epub"] = "mine";
  EXPECT_TRUE(is(ask(0, offerOf(file("f1", "Dune.epub"))), 204));
  EXPECT_EQ(r.outcome(), Receiver::Outcome::OnCard);
  accepted(file("f1", "Dune.epub") + "," + file("f2", "New.epub") + "," + file("f3", "other/NEW.epub"));
  EXPECT_EQ(r.books(), 1u);
  EXPECT_EQ(r.onCard(), 2u);
  EXPECT_EQ(card.books["Dune.epub"], "mine");
}

TEST_F(LocalSend, NamesStayInTheFolder) {
  EXPECT_EQ(cardName("../../.crosspoint/wifi.txt"), "wifi.txt");
  EXPECT_EQ(cardName("a\\b.epub"), "b.epub");
  EXPECT_EQ(cardName("Who? Me: a \"tale\".epub"), "Who_ Me_ a _tale_.epub");
  EXPECT_EQ(cardName(".hidden.epub"), "hidden.epub");
  EXPECT_EQ(cardName(".."), "");
  EXPECT_EQ(cardName("a/"), "");
  const std::string longName = cardName(std::string(299, 'a') + "\xC3\xA9.epub");
  EXPECT_LE(longName.size(), bookpush::MAX_NAME);
  EXPECT_TRUE(longName.ends_with("a.epub"));
  std::string accents = "x";
  for (int i = 0; i < 200; i++) accents += "\xC3\xA9";
  EXPECT_TRUE(cardName(accents + ".epub").ends_with("\xC3\xA9.epub"));
}

TEST_F(LocalSend, UploadsNeedTheirKey) {
  const std::string ok = accepted(file("f1", "a.epub"));
  const std::string good = upload(ok, "f1");
  EXPECT_TRUE(is(ask(1, post(good + "0", "hello")), 403));
  EXPECT_TRUE(is(ask(1, post(good, "hello"), LAPTOP), 403));
  EXPECT_TRUE(is(ask(1, post("upload?sessionId=1&fileId=f1", "hello")), 400));
  EXPECT_TRUE(card.books.empty());
  EXPECT_TRUE(is(ask(1, post(good, "hello")), 200));
  EXPECT_TRUE(is(ask(1, post(good, "again")), 403));
  EXPECT_EQ(card.books["a.epub"], "hello");
}

TEST_F(LocalSend, SecondUploadWaitsForTheFirst) {
  const std::string ok = accepted(file("f1", "a.epub") + "," + file("f2", "b.epub"));
  const std::string one = post(upload(ok, "f1"), "hello");
  const std::string two = post(upload(ok, "f2"), "world");
  r.connected(1, PHONE, now);
  feed(1, one.substr(0, one.size() - 2));
  r.connected(2, PHONE, now);
  feed(2, two.substr(0, two.size() - 5));  // its head only
  EXPECT_FALSE(r.wants(2));
  now += QUIET_MS - 1;
  r.tick(now);
  feed(1, one.substr(one.size() - 2));
  EXPECT_TRUE(is(answer(1), 200));
  EXPECT_TRUE(r.wants(2));
  now += QUIET_MS - 1;
  r.tick(now);
  feed(2, "world");
  EXPECT_TRUE(is(answer(2), 200));
  EXPECT_EQ(card.books["b.epub"], "world");
}

// Both the head of the second upload and its first bytes can arrive in one piece.
TEST_F(LocalSend, SecondUploadInOnePieceWaitsToo) {
  const std::string ok = accepted(file("f1", "a.epub") + "," + file("f2", "b.epub"));
  const std::string one = post(upload(ok, "f1"), "hello");
  r.connected(1, PHONE, now);
  feed(1, one.substr(0, one.size() - 2));
  r.connected(2, PHONE, now);
  feed(2, post(upload(ok, "f2"), "world"));
  feed(1, one.substr(one.size() - 2));
  r.tick(now);
  EXPECT_TRUE(is(answer(1), 200));
  EXPECT_TRUE(is(answer(2), 200));
  EXPECT_EQ(card.books["a.epub"], "hello");
  EXPECT_EQ(card.books["b.epub"], "world");
}

TEST_F(LocalSend, HalfABookIsThrownAway) {
  const std::string ok = accepted(file("f1", "a.epub"));
  const std::string request = chunked(upload(ok, "f1"), "hello", 5);
  r.connected(1, PHONE, now);
  feed(1, request.substr(0, request.size() - 5));
  r.closed(1);
  EXPECT_FALSE(card.open);
  EXPECT_TRUE(card.books.empty());
  EXPECT_TRUE(is(ask(1, request), 200));  // and may be sent again
}

TEST_F(LocalSend, CancelEndsIt) {
  const std::string ok = accepted(file("f1", "a.epub"));
  EXPECT_TRUE(is(ask(1, post("cancel?sessionId=" + field(ok, "sessionId"), ""), LAPTOP), 200));
  EXPECT_EQ(r.phase(), Receiver::Phase::Receiving);
  EXPECT_TRUE(is(ask(1, post("cancel?sessionId=" + field(ok, "sessionId"), "")), 200));
  EXPECT_EQ(r.phase(), Receiver::Phase::Waiting);
  EXPECT_EQ(r.outcome(), Receiver::Outcome::Stopped);
  EXPECT_TRUE(is(ask(1, post(upload(ok, "f1"), "hello")), 403));
}

TEST_F(LocalSend, OneSenderAtATime) {
  ask(0, offerOf(file("f1", "a.epub")));
  EXPECT_TRUE(is(ask(1, offerOf(file("f2", "b.epub"), "laptop"), LAPTOP), 409));
  r.closed(0);  // gave up waiting
  EXPECT_EQ(r.phase(), Receiver::Phase::Waiting);
  accepted(file("f1", "a.epub"));
  EXPECT_TRUE(is(ask(1, offerOf(file("f2", "b.epub"), "laptop"), LAPTOP), 409));
  now += SESSION_MS;
  r.tick(now);
  EXPECT_EQ(ask(1, offerOf(file("f2", "b.epub"), "laptop"), LAPTOP), "");
  EXPECT_EQ(r.phase(), Receiver::Phase::Asking);
}

TEST_F(LocalSend, AFullCardIsAnError) {
  const std::string ok = accepted(file("f1", "a.epub"));
  card.full = true;
  EXPECT_TRUE(is(ask(1, post(upload(ok, "f1"), "hello")), 500));
  EXPECT_FALSE(card.open);
  ask(1, post("cancel?sessionId=" + field(ok, "sessionId"), ""));
  EXPECT_EQ(r.outcome(), Receiver::Outcome::CardError);
}

TEST_F(LocalSend, RefusesWhatIsTooBigOrBroken) {
  EXPECT_TRUE(is(ask(0, std::string(MAX_HEAD + 10, 'a')), 400));
  EXPECT_TRUE(is(ask(0, "POST /api/localsend/v2/prepare-upload HTTP/1.1\r\ncontent-length: 40000\r\n\r\n" +
                            std::string(40000, ' ')),
                 413));
  EXPECT_EQ(r.outcome(), Receiver::Outcome::TooMany);
  EXPECT_TRUE(is(ask(0, post("prepare-upload", "{")), 400));
  EXPECT_TRUE(is(ask(0, "POST /api/localsend/v2/register HTTP/1.1\r\ncontent-length: 1\r\ntransfer-encoding: "
                        "chunked\r\n\r\n"),
                 400));
  EXPECT_TRUE(is(ask(0, "POST /api/localsend/v2/register HTTP/1.1\r\ntransfer-encoding: chunked\r\n\r\nzz\r\n"), 400));
  r.connected(0, PHONE, now);
  now += QUIET_MS;
  r.tick(now);
  EXPECT_TRUE(is(answer(0), 400));
}
