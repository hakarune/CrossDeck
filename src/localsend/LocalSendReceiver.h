#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "bluetooth/BookReceiver.h"

// The receiving half of the LocalSend protocol (docs/crossdeck/localsend.md): who may send, what is taken and
// what goes to the card. No sockets and no card in here, so the tests run it on a computer.
namespace localsend {

inline constexpr uint16_t PORT = 53317;
inline constexpr char GROUP[] = "224.0.0.167";
inline constexpr int CONNECTIONS = 4;
inline constexpr size_t MAX_HEAD = 4096;
inline constexpr size_t MAX_LIST = 24 * 1024;  // the list of files a sender offers
inline constexpr uint32_t QUIET_MS = 20000;    // a sender that says nothing for this long is dropped
inline constexpr uint32_t SESSION_MS = 60000;  // files agreed on but not sent

struct Identity {
  std::string alias;        // the name senders see
  std::string model;        // "X4 Pro"
  std::string fingerprint;  // random, so that a device knows its own messages
};

// What the reader tells the network about itself.
std::string announcement(const Identity& me, bool announce);
// True for another device's "I am here", which wants an answer.
bool wantsAnswer(const Identity& me, const char* data, size_t len);
// `fileName` without folders and without what the card's file system refuses. Empty when nothing is left.
std::string cardName(const std::string& fileName);

class Receiver {
 public:
  enum class Phase : uint8_t { Waiting, Asking, Receiving };
  // How the last offer ended.
  enum class Outcome : uint8_t { None, Received, OnCard, NoBooks, TooMany, Declined, Stopped, CardError };

  Receiver(bookpush::Card& card, uint32_t (*random)()) : card(card), random(random) {}

  void open(Identity identity);
  // Forgets everybody. Half a book is thrown away.
  void close();

  // One connection per slot, 0 to CONNECTIONS - 1. `peer` is the sender's address.
  void connected(int slot, uint32_t peer, uint32_t now);
  // False while bytes must stay where they are: books are written one after another.
  bool wants(int slot) const;
  void received(int slot, const uint8_t* data, size_t len, uint32_t now);
  void closed(int slot);
  // Bytes to send. Call it after every other call.
  std::string takeOutput(int slot);
  // Nothing more will be said on this connection: close it once the output has left.
  bool finished(int slot) const;
  void tick(uint32_t now);

  // The answer to Phase::Asking. A sender that was let in is not asked about again.
  void decide(bool accept, uint32_t now);

  Phase phase() const;
  Outcome outcome() const { return last; }
  const std::string& sender() const { return offer.sender; }
  // Of the current offer.
  size_t books() const { return offer.files.size(); }
  size_t booksDone() const;
  size_t onCard() const { return offer.onCard; }
  const std::string& name() const { return bookName; }
  uint32_t got() const { return bookGot; }
  uint32_t size() const { return bookSize; }

 private:
  enum class Step : uint8_t { Free, Head, Body, Deciding, Done };
  enum class Route : uint8_t { None, Prepare, Upload, Register, Discard };
  enum class Chunk : uint8_t { Size, Extension, SizeEnd, Data, DataEnd, DataEnd2, Trailer };

  struct Connection {
    Step step = Step::Free;
    Route route = Route::None;
    uint32_t peer = 0;
    uint32_t heard = 0;
    std::string in;   // the head, then the body of a short request or a book's first bytes
    std::string out;
    bool chunked = false;
    Chunk chunk = Chunk::Size;
    uint32_t left = 0;     // of the body or of the chunk
    size_t trailer = 0;    // bytes on the current trailer line
    int digits = 0;
    int file = -1;
  };

  struct File {
    std::string id;
    std::string name;
    std::string token;
    uint32_t size = 0;
    bool done = false;
  };

  struct Offer {
    std::string sender;
    std::string session;  // empty until it is accepted
    std::string fingerprint;
    uint32_t peer = 0;
    std::vector<File> files;
    size_t onCard = 0;
    uint32_t used = 0;
  };

  void head(int slot, size_t end, uint32_t now);
  void route(int slot, const std::string& method, const std::string& target, uint32_t now);
  void body(int slot, const uint8_t* data, size_t len, uint32_t now);
  void resume(uint32_t now);
  void content(int slot, const uint8_t* data, size_t len);
  void bodyEnd(int slot, uint32_t now);
  void prepare(int slot, uint32_t now);
  void beginUpload(int slot, const std::string& query, uint32_t now);
  void accept(int slot, uint32_t now);
  void cancel(int slot, const std::string& query);
  void reply(int slot, int status, const std::string& json = {});
  void stopUpload();
  void endSession(Outcome outcome);
  bool active() const { return !offer.session.empty(); }
  std::string token() const;

  bookpush::Card& card;
  uint32_t (*random)();
  Identity me;
  Connection slots[CONNECTIONS];
  Offer offer;
  Outcome last = Outcome::None;
  int asking = -1;     // the slot that waits for decide()
  int uploading = -1;  // the slot whose book is being written
  uint32_t trustedPeer = 0;
  std::string trusted;
  std::string bookName;
  uint32_t bookGot = 0;
  uint32_t bookSize = 0;
};

}  // namespace localsend
