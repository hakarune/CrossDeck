// Host tests for the network request text checks (spec.md 4.3, Network).
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

#include "deck_http.h"

static int failures = 0;

#define CHECK(cond)                                                       \
  do {                                                                    \
    if (!(cond)) {                                                        \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                         \
    }                                                                     \
  } while (0)

static bool parse(const std::string& text, bool allow_post_put = true, DeckHttpRequest* keep = nullptr) {
  static std::unique_ptr<DeckHttpRequest> req;
  req = std::make_unique<DeckHttpRequest>();
  const bool ok = deck_parse_http_request(text.data(), static_cast<uint32_t>(text.size()), allow_post_put, *req);
  if (keep && ok) *keep = *req;
  return ok;
}

int main() {
  DeckHttpRequest req;
  // Valid GET with LF, CRLF, multiple headers and trimmed values.
  CHECK(parse("GET https://example.org/a?b=1\nAccept: text/plain\nX-Test:  value with space  \n", true, &req));
  CHECK(req.method == DeckHttpRequest::Method::Get);
  CHECK(std::string(req.url()) == "https://example.org/a?b=1");
  CHECK(req.header_count == 2);
  CHECK(std::string(req.name(req.headers[0])) == "Accept");
  CHECK(std::string(req.value(req.headers[0])) == "text/plain");
  CHECK(std::string(req.name(req.headers[1])) == "X-Test");
  CHECK(std::string(req.value(req.headers[1])) == "value with space");

  CHECK(parse("GET http://127.0.0.1:8080/x HTTP/1.1\r\nA: b\r\n", true) == false);  // space in URL
  CHECK(parse("GET http://a/b\r\nA: b\r\n", true, &req));
  CHECK(std::string(req.url()) == "http://a/b");
  CHECK(std::string(req.name(req.headers[0])) == "A");
  CHECK(std::string(req.value(req.headers[0])) == "b");
  CHECK(parse("POST http://a/b\r\nContent-Type: text/plain\r\n", true, &req));
  CHECK(req.method == DeckHttpRequest::Method::Post);
  CHECK(parse("PUT http://a/b\n", true, &req));
  CHECK(req.method == DeckHttpRequest::Method::Put);
  CHECK(parse("GET http://a/b\n", false));
  CHECK(!parse("POST http://a/b\n", false));
  CHECK(!parse("PUT http://a/b\n", false));

  // Unknown methods.
  for (const char* word : {"PATCH", "DELETE", "PROPFIND", "REPORT", "MKCALENDAR", "MOVE"}) {
    const std::string line = std::string(word) + " http://a/b\n";
    CHECK(parse(line, true, &req));
    CHECK(std::string(req.method_name()) == word);
    CHECK(req.only_reads() == (std::string(word) == "PROPFIND" || std::string(word) == "REPORT"));
    CHECK(!parse(line, false));
  }
  CHECK(!parse("DELET http://a/b\n"));
  CHECK(!parse("delete http://a/b\n"));
  CHECK(!parse("TRACE http://a/b\n"));
  CHECK(!parse("get http://a/b\n"));
  CHECK(!parse("GETX http://a/b\n"));
  CHECK(!parse("GET\n"));
  CHECK(!parse("GET \n"));
  CHECK(!parse(""));

  // URL not printable or with a space.
  CHECK(!parse("GET http://a/b c\n"));
  CHECK(!parse(std::string("GET http://a/\x01\n", 15)));
  CHECK(!parse(std::string("GET http://a/\x7f\n", 15)));
  CHECK(!parse(std::string("GET http://a/\xff\n", 15)));
  CHECK(!parse("GET http://a/\t\n"));

  // Header name not a token.
  CHECK(!parse("GET http://a/\nBad Name: x\n"));
  CHECK(!parse("GET http://a/\nBad@Name: x\n"));
  CHECK(!parse("GET http://a/\n: value\n"));
  CHECK(!parse("GET http://a/\nNoColon\n"));
  CHECK(!parse("GET http://a/\n Lead: x\n"));

  // Header value not printable.
  CHECK(!parse(std::string("GET http://a/\nX: a\x01" "b\n", 19)));
  CHECK(!parse(std::string("GET http://a/\nX: a\x7f" "b\n", 19)));
  CHECK(!parse(std::string("GET http://a/\nX: a\xff" "b\n", 19)));

  // Headers the firmware sets itself.
  CHECK(!parse("GET http://a/\nHost: example.org\n"));
  CHECK(!parse("GET http://a/\nhost: example.org\n"));
  CHECK(!parse("GET http://a/\nConnection: close\n"));
  CHECK(!parse("GET http://a/\nContent-Length: 3\n"));
  CHECK(!parse("GET http://a/\nTransfer-Encoding: chunked\n"));

  // Over 1024 bytes.
  std::string long_req = "GET http://a/" + std::string(1020, 'x') + "\n";
  CHECK(long_req.size() > 1024);
  CHECK(!parse(long_req));
  std::string max_req = "GET http://a/" + std::string(1024 - 13, 'x');
  CHECK(max_req.size() == 1024);
  CHECK(parse(max_req));

  // Blank line between headers is refused; a single trailing newline is fine.
  CHECK(!parse("GET http://a/\nA: b\n\nC: d\n"));
  CHECK(parse("GET http://a/\nA: b\n"));

  if (failures != 0) {
    std::printf("http tests: %d failures\n", failures);
    return 1;
  }
  std::printf("http tests: passed\n");
  return 0;
}
