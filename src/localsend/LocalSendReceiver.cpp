#include "LocalSendReceiver.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace localsend {
namespace {

constexpr char API[] = "/api/localsend/v2/";
constexpr char VERSION[] = "2.1";
constexpr size_t MAX_ALIAS = 40;

char lower(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

bool sameText(const std::string& a, const char* b) {
  size_t i = 0;
  for (; i < a.size() && b[i]; i++) {
    if (lower(a[i]) != lower(b[i])) return false;
  }
  return i == a.size() && !b[i];
}

int hexDigit(const char c) {
  if (c >= '0' && c <= '9') return c - '0';
  const char l = lower(c);
  return l >= 'a' && l <= 'f' ? l - 'a' + 10 : -1;
}

// The value of `key` in "a=1&b=2", decoded.
std::string parameter(const std::string& query, const std::string& key) {
  size_t at = 0;
  while (at < query.size()) {
    const size_t end = std::min(query.find('&', at), query.size());
    const size_t equals = query.find('=', at);
    if (equals < end && query.compare(at, equals - at, key) == 0) {
      std::string value;
      for (size_t i = equals + 1; i < end; i++) {
        if (query[i] == '%' && i + 2 < end && hexDigit(query[i + 1]) >= 0 && hexDigit(query[i + 2]) >= 0) {
          value += static_cast<char>(hexDigit(query[i + 1]) << 4 | hexDigit(query[i + 2]));
          i += 2;
        } else {
          value += query[i] == '+' ? ' ' : query[i];
        }
      }
      return value;
    }
    at = end + 1;
  }
  return {};
}

// Cut between characters, not inside one.
void shorten(std::string& text, size_t max) {
  if (text.size() <= max) return;
  while (max > 0 && (static_cast<unsigned char>(text[max]) & 0xC0) == 0x80) max--;
  text.resize(max);
}

void describe(JsonDocument& doc, const Identity& me) {
  doc["alias"] = me.alias;
  doc["version"] = VERSION;
  doc["deviceModel"] = me.model;
  doc["deviceType"] = "mobile";
  doc["fingerprint"] = me.fingerprint;
  doc["port"] = PORT;
  doc["protocol"] = "http";
  doc["download"] = false;
}

std::string text(const JsonDocument& doc) {
  std::string out;
  serializeJson(doc, out);
  return out;
}

const char* reason(const int status) {
  switch (status) {
    case 200:
      return "OK";
    case 204:
      return "No Content";
    case 400:
      return "Bad Request";
    case 403:
      return "Forbidden";
    case 404:
      return "Not Found";
    case 409:
      return "Conflict";
    case 413:
      return "Content Too Large";
    default:
      return "Internal Server Error";
  }
}

}  // namespace

std::string announcement(const Identity& me, const bool announce) {
  JsonDocument doc;
  describe(doc, me);
  doc["announce"] = announce;
  return text(doc);
}

bool wantsAnswer(const Identity& me, const char* data, const size_t len) {
  JsonDocument filter;
  filter["fingerprint"] = true;
  filter["announce"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, data, len, DeserializationOption::Filter(filter))) return false;
  const char* fingerprint = doc["fingerprint"] | "";
  return (doc["announce"] | false) && *fingerprint && me.fingerprint != fingerprint;
}

std::string cardName(const std::string& fileName) {
  const size_t slash = fileName.find_last_of("/\\");
  std::string name = slash == std::string::npos ? fileName : fileName.substr(slash + 1);
  for (char& c : name) {
    if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F || std::string(":*?\"<>|").find(c) != std::string::npos) c = '_';
  }
  const size_t first = name.find_first_not_of(" .");
  if (first == std::string::npos) return {};
  const size_t end = name.find_last_not_of(" .");
  name = name.substr(first, end - first + 1);
  if (name.size() > bookpush::MAX_NAME) {
    const size_t dot = name.rfind('.');
    const std::string ending = dot != std::string::npos && name.size() - dot <= 8 ? name.substr(dot) : std::string();
    name.resize(name.size() - ending.size());
    shorten(name, bookpush::MAX_NAME - ending.size());
    name += ending;
  }
  return bookpush::isGoodName(name) ? name : std::string();
}

void Receiver::open(Identity identity) {
  close();
  me = std::move(identity);
  last = Outcome::None;
  trusted.clear();
  trustedPeer = 0;
}

void Receiver::close() {
  stopUpload();
  for (Connection& c : slots) c = {};
  asking = -1;
  offer = {};
}

Receiver::Phase Receiver::phase() const {
  if (asking >= 0) return Phase::Asking;
  return active() ? Phase::Receiving : Phase::Waiting;
}

size_t Receiver::booksDone() const {
  return std::count_if(offer.files.begin(), offer.files.end(), [](const File& f) { return f.done; });
}

std::string Receiver::token() const {
  char hex[33];
  snprintf(hex, sizeof(hex), "%08lx%08lx%08lx%08lx", static_cast<unsigned long>(random()),
           static_cast<unsigned long>(random()), static_cast<unsigned long>(random()),
           static_cast<unsigned long>(random()));
  return hex;
}

void Receiver::connected(const int slot, const uint32_t peer, const uint32_t now) {
  slots[slot] = {};
  slots[slot].step = Step::Head;
  slots[slot].peer = peer;
  slots[slot].heard = now;
}

bool Receiver::wants(const int slot) const {
  const Connection& c = slots[slot];
  if (c.step == Step::Head) return true;
  // A second book waits for the first one: the sender's own flow control holds it back.
  return c.step == Step::Body && (c.route != Route::Upload || uploading < 0 || uploading == slot);
}

void Receiver::received(const int slot, const uint8_t* data, const size_t len, const uint32_t now) {
  Connection& c = slots[slot];
  c.heard = now;
  if (c.step == Step::Body) {
    body(slot, data, len, now);
    resume(now);
    return;
  }
  if (c.step != Step::Head) return;
  const size_t from = c.in.size() < 3 ? 0 : c.in.size() - 3;
  const size_t before = c.in.size();
  const size_t take = std::min(len, MAX_HEAD - before);
  c.in.append(reinterpret_cast<const char*>(data), take);
  const size_t end = c.in.find("\r\n\r\n", from);
  if (end == std::string::npos) {
    if (c.in.size() >= MAX_HEAD) reply(slot, 400);
    return;
  }
  const size_t used = end + 4 - before;
  head(slot, end, now);
  if (c.step != Step::Body || used >= len) return;
  if (wants(slot)) {
    body(slot, data + used, len - used, now);
  } else {
    c.in.assign(reinterpret_cast<const char*>(data + used), len - used);
  }
}

// A book whose first bytes came with its head, while another one was being written.
void Receiver::resume(const uint32_t now) {
  for (int i = 0; i < CONNECTIONS && uploading < 0; i++) {
    Connection& c = slots[i];
    if (c.step != Step::Body || c.route != Route::Upload || c.in.empty()) continue;
    std::string start;
    start.swap(c.in);
    body(i, reinterpret_cast<const uint8_t*>(start.data()), start.size(), now);
  }
}

void Receiver::head(const int slot, const size_t end, const uint32_t now) {
  Connection& c = slots[slot];
  const std::string text = c.in.substr(0, end);
  std::string().swap(c.in);

  const size_t line = std::min(text.find("\r\n"), text.size());
  const size_t space = text.find(' ');
  const size_t space2 = space < line ? text.find(' ', space + 1) : std::string::npos;
  if (space2 >= line) {
    reply(slot, 400);
    return;
  }

  bool hasLength = false;
  bool expects = false;
  size_t at = line + 2;
  while (at < text.size()) {
    const size_t stop = std::min(text.find("\r\n", at), text.size());
    const size_t colon = text.find(':', at);
    if (colon < stop) {
      const std::string key = text.substr(at, colon - at);
      const size_t first = std::min(text.find_first_not_of(' ', colon + 1), stop);
      std::string value = text.substr(first, stop - first);
      while (!value.empty() && value.back() == ' ') value.pop_back();
      if (sameText(key, "transfer-encoding")) {
        if (!sameText(value, "chunked")) {
          reply(slot, 400);
          return;
        }
        c.chunked = true;
      } else if (sameText(key, "content-length")) {
        if (value.empty() || value.size() > 9 || value.find_first_not_of("0123456789") != std::string::npos) {
          reply(slot, value.size() > 9 ? 413 : 400);
          return;
        }
        c.left = static_cast<uint32_t>(strtoul(value.c_str(), nullptr, 10));
        hasLength = true;
      } else if (sameText(key, "expect") && sameText(value, "100-continue")) {
        expects = true;
      }
    }
    at = stop + 2;
  }
  // Two lengths for one body: the two ends could disagree about where it stops.
  if (c.chunked && hasLength) {
    reply(slot, 400);
    return;
  }

  c.step = Step::Body;
  route(slot, text.substr(0, space), text.substr(space + 1, space2 - space - 1), now);
  if (c.step != Step::Body) return;
  if (expects) c.out += "HTTP/1.1 100 Continue\r\n\r\n";
  if (!c.chunked && c.left == 0) bodyEnd(slot, now);
}

void Receiver::route(const int slot, const std::string& method, const std::string& target, const uint32_t now) {
  Connection& c = slots[slot];
  const size_t mark = target.find('?');
  const std::string path = target.substr(0, mark);
  const std::string query = mark == std::string::npos ? std::string() : target.substr(mark + 1);
  const size_t api = sizeof(API) - 1;
  const std::string call = path.compare(0, api, API) == 0 ? path.substr(api) : std::string();

  if (call == "info" && method == "GET") {
    JsonDocument doc;
    describe(doc, me);
    reply(slot, 200, text(doc));
  } else if (method != "POST" || call.empty()) {
    reply(slot, 404);
  } else if (call == "register") {
    c.route = Route::Register;
  } else if (call == "prepare-upload") {
    c.route = Route::Prepare;
  } else if (call == "upload") {
    c.route = Route::Upload;
    beginUpload(slot, query, now);
  } else if (call == "cancel") {
    cancel(slot, query);
  } else {
    reply(slot, 404);
  }
}

void Receiver::body(const int slot, const uint8_t* data, const size_t len, const uint32_t now) {
  Connection& c = slots[slot];
  size_t at = 0;
  while (at < len && c.step == Step::Body) {
    if (!c.chunked) {
      const size_t part = std::min<size_t>(len - at, c.left);
      c.left -= static_cast<uint32_t>(part);
      content(slot, data + at, part);
      at += part;
      if (c.step == Step::Body && c.left == 0) bodyEnd(slot, now);
      continue;
    }
    if (c.chunk == Chunk::Data) {
      const size_t part = std::min<size_t>(len - at, c.left);
      c.left -= static_cast<uint32_t>(part);
      content(slot, data + at, part);
      at += part;
      if (c.left == 0) c.chunk = Chunk::DataEnd;
      continue;
    }
    const char byte = static_cast<char>(data[at++]);
    bool good = true;
    switch (c.chunk) {
      case Chunk::Size: {
        const int digit = hexDigit(byte);
        if (digit >= 0 && c.digits < 7) {
          c.left = c.left << 4 | static_cast<uint32_t>(digit);
          c.digits++;
        } else if (c.digits > 0 && (byte == ';' || byte == ' ')) {
          c.chunk = Chunk::Extension;
        } else if (c.digits > 0 && byte == '\r') {
          c.chunk = Chunk::SizeEnd;
        } else {
          good = false;
        }
        break;
      }
      case Chunk::Extension:
        if (byte == '\r') c.chunk = Chunk::SizeEnd;
        break;
      case Chunk::SizeEnd:
        good = byte == '\n';
        c.digits = 0;
        c.trailer = 0;
        c.chunk = c.left > 0 ? Chunk::Data : Chunk::Trailer;
        break;
      case Chunk::DataEnd:
        good = byte == '\r';
        c.chunk = Chunk::DataEnd2;
        break;
      case Chunk::DataEnd2:
        good = byte == '\n';
        c.chunk = Chunk::Size;
        break;
      case Chunk::Trailer:
        if (byte == '\n') {
          if (c.trailer == 0) bodyEnd(slot, now);
          c.trailer = 0;
        } else if (byte != '\r') {
          c.trailer++;
        }
        break;
      case Chunk::Data:
        break;
    }
    if (!good) {
      if (uploading == slot) stopUpload();
      reply(slot, 400);
    }
  }
}

void Receiver::content(const int slot, const uint8_t* data, const size_t len) {
  Connection& c = slots[slot];
  if (len == 0) return;
  if (c.route == Route::Prepare) {
    if (c.in.size() + len > MAX_LIST) {
      if (!active() && asking < 0) {
        offer = {};
        last = Outcome::TooMany;
      }
      reply(slot, 413);
      return;
    }
    c.in.append(reinterpret_cast<const char*>(data), len);
    return;
  }
  if (c.route != Route::Upload) return;  // who registers is not kept
  if (uploading != slot) {
    // The first bytes of this book: nothing else is being written, as wants() said.
    if (uploading >= 0 || c.file < 0 || !card.begin()) {
      last = Outcome::CardError;
      reply(slot, 500);
      return;
    }
    uploading = slot;
    bookName = offer.files[c.file].name;
    bookSize = offer.files[c.file].size;
    bookGot = 0;
  }
  if (bookGot + len > bookpush::MAX_SIZE || !card.write(data, len)) {
    stopUpload();
    last = Outcome::CardError;
    reply(slot, 500);
    return;
  }
  bookGot += static_cast<uint32_t>(len);
}

void Receiver::bodyEnd(const int slot, const uint32_t now) {
  Connection& c = slots[slot];
  if (c.route == Route::Register) {
    JsonDocument doc;
    describe(doc, me);
    reply(slot, 200, text(doc));
    return;
  }
  if (c.route == Route::Prepare) {
    prepare(slot, now);
    return;
  }
  if (uploading != slot) {  // an empty file is no book
    reply(slot, 400);
    return;
  }
  uploading = -1;
  File& file = offer.files[c.file];
  if (!card.finish(file.name)) {
    last = Outcome::CardError;
    reply(slot, 500);
    return;
  }
  file.done = true;
  offer.used = now;
  reply(slot, 200);
  if (booksDone() == offer.files.size()) endSession(Outcome::Received);
}

void Receiver::prepare(const int slot, const uint32_t now) {
  Connection& c = slots[slot];
  JsonDocument doc;
  {
    JsonDocument filter;
    filter["info"]["alias"] = true;
    filter["info"]["fingerprint"] = true;
    filter["files"]["*"]["fileName"] = true;
    filter["files"]["*"]["size"] = true;
    filter["files"]["*"]["preview"] = true;
    const auto error = deserializeJson(doc, c.in, DeserializationOption::Filter(filter));
    std::string().swap(c.in);
    if (error || !doc["files"].is<JsonObject>()) {
      reply(slot, 400);
      return;
    }
  }
  // The same sender starting over replaces what it agreed on before, unless a book is on its way.
  if (asking >= 0 || uploading >= 0 || (active() && offer.peer != c.peer)) {
    reply(slot, 409);
    return;
  }
  if (active()) endSession(Outcome::None);

  offer = {};
  offer.peer = c.peer;
  offer.sender = doc["info"]["alias"] | "";
  for (char& letter : offer.sender) {
    if (static_cast<unsigned char>(letter) < 0x20 || letter == 0x7F) letter = ' ';
  }
  shorten(offer.sender, MAX_ALIAS);
  offer.fingerprint = doc["info"]["fingerprint"] | "";

  for (JsonPair entry : doc["files"].as<JsonObject>()) {
    const JsonVariant value = entry.value();
    const double size = value["size"] | 0.0;
    // A text message also comes as a .txt file; its text is in the preview.
    const std::string name = value["preview"].isNull() ? cardName(value["fileName"] | "") : std::string();
    if (name.empty() || size < 1 || size > bookpush::MAX_SIZE || !card.isBook(name)) continue;
    const bool twice = std::any_of(offer.files.begin(), offer.files.end(),
                                   [&](const File& f) { return sameText(f.name, name.c_str()); });
    if (twice || card.exists(name)) {
      offer.onCard++;
      continue;
    }
    File file;
    file.id = entry.key().c_str();
    file.name = name;
    file.size = static_cast<uint32_t>(size);
    offer.files.push_back(std::move(file));
  }

  if (offer.files.empty()) {
    last = offer.onCard > 0 ? Outcome::OnCard : Outcome::NoBooks;
    reply(slot, offer.onCard > 0 ? 204 : 403);
    return;
  }
  if (c.peer == trustedPeer && !trusted.empty() && offer.fingerprint == trusted) {
    accept(slot, now);
    return;
  }
  c.step = Step::Deciding;
  asking = slot;
}

void Receiver::decide(const bool yes, const uint32_t now) {
  if (asking < 0) return;
  const int slot = asking;
  asking = -1;
  if (yes) {
    trustedPeer = offer.peer;
    trusted = offer.fingerprint;
    accept(slot, now);
  } else {
    last = Outcome::Declined;
    reply(slot, 403);
  }
}

void Receiver::accept(const int slot, const uint32_t now) {
  last = Outcome::None;
  offer.session = token();
  offer.used = now;
  bookName = offer.files.front().name;
  bookSize = offer.files.front().size;
  bookGot = 0;
  JsonDocument doc;
  doc["sessionId"] = offer.session;
  const JsonObject files = doc["files"].to<JsonObject>();
  for (File& file : offer.files) {
    file.token = token();
    files[file.id] = file.token;
  }
  reply(slot, 200, text(doc));
}

void Receiver::beginUpload(const int slot, const std::string& query, const uint32_t now) {
  Connection& c = slots[slot];
  const std::string session = parameter(query, "sessionId");
  const std::string id = parameter(query, "fileId");
  const std::string key = parameter(query, "token");
  if (session.empty() || id.empty() || key.empty()) {
    reply(slot, 400);
    return;
  }
  if (!active() || session != offer.session || c.peer != offer.peer) {
    reply(slot, 403);
    return;
  }
  for (size_t i = 0; i < offer.files.size(); i++) {
    const File& file = offer.files[i];
    if (file.id != id) continue;
    const bool busy =
        std::any_of(std::begin(slots), std::end(slots),
                    [&](const Connection& o) { return &o != &c && o.step == Step::Body && o.file == static_cast<int>(i); });
    if (file.token != key || file.done || busy) break;
    c.file = static_cast<int>(i);
    offer.used = now;
    return;
  }
  reply(slot, 403);
}

void Receiver::cancel(const int slot, const std::string& query) {
  const bool theirs = active() && slots[slot].peer == offer.peer && parameter(query, "sessionId") == offer.session;
  reply(slot, 200);
  if (theirs) endSession(last == Outcome::CardError ? last : Outcome::Stopped);
}

void Receiver::reply(const int slot, const int status, const std::string& json) {
  Connection& c = slots[slot];
  char head[160];
  snprintf(head, sizeof(head), "HTTP/1.1 %d %s\r\nConnection: close\r\n", status, reason(status));
  c.out += head;
  if (status != 204) {
    snprintf(head, sizeof(head), "Content-Type: application/json\r\nContent-Length: %u\r\n",
             static_cast<unsigned>(json.size()));
    c.out += head;
  }
  c.out += "\r\n";
  c.out += json;
  c.step = Step::Done;
  c.file = -1;
  std::string().swap(c.in);
}

void Receiver::stopUpload() {
  if (uploading < 0) return;
  card.discard();
  uploading = -1;
}

void Receiver::endSession(const Outcome outcome) {
  stopUpload();
  offer.session.clear();
  last = outcome;
  // Uploads that still wait for their turn belong to nothing now.
  for (int i = 0; i < CONNECTIONS; i++) {
    if (slots[i].step == Step::Body && slots[i].route == Route::Upload) reply(i, 403);
  }
}

void Receiver::closed(const int slot) {
  if (asking == slot) {
    asking = -1;
    last = Outcome::Stopped;
  }
  if (uploading == slot) stopUpload();
  slots[slot] = {};
}

std::string Receiver::takeOutput(const int slot) {
  std::string out;
  out.swap(slots[slot].out);
  return out;
}

bool Receiver::finished(const int slot) const { return slots[slot].step == Step::Done; }

void Receiver::tick(const uint32_t now) {
  resume(now);
  bool busy = false;
  for (int i = 0; i < CONNECTIONS; i++) {
    Connection& c = slots[i];
    if (c.step != Step::Head && c.step != Step::Body) continue;
    if (!wants(i)) {
      c.heard = now;  // we are the ones who make it wait
    } else if (now - c.heard >= QUIET_MS) {
      if (uploading == i) stopUpload();
      reply(i, 400);
      continue;
    }
    if (c.step == Step::Body && c.route == Route::Upload) busy = true;
  }
  if (!active()) return;
  if (busy) {
    offer.used = now;
  } else if (now - offer.used >= SESSION_MS) {
    endSession(last == Outcome::CardError ? last : Outcome::Stopped);
  }
}

}  // namespace localsend
