#include "LocalSendLink.h"

#include <Logging.h>
#include <Memory.h>
#include <fcntl.h>
#include <lwip/sockets.h>
#include <unistd.h>

#include <cerrno>

namespace localsend {
namespace {

constexpr uint32_t HELLO_MS[] = {0, 300, 1000, 2500};  // the first ones, in case one gets lost
constexpr uint32_t HELLO_AGAIN_MS = 15000;
constexpr uint32_t GOODBYE_MS = 2000;
constexpr int READS = 8;  // per connection and poll()

bool makeNonBlocking(const int fd) { return fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK) >= 0; }

bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK; }

void closeSocket(int& fd) {
  if (fd >= 0) close(fd);
  fd = -1;
}

int openSocket(const int type) {
  const int fd = socket(AF_INET, type, 0);
  if (fd < 0) return -1;
  const int on = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&on), sizeof(on));
  sockaddr_in address = {};
  address.sin_family = AF_INET;
  address.sin_port = htons(PORT);
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0 || !makeNonBlocking(fd)) {
    close(fd);
    return -1;
  }
  return fd;
}

}  // namespace

bool Link::start(const Identity& identity, const uint32_t address) {
  stop();
  me = identity;
  buffer = makeUniqueNoThrow<uint8_t[]>(BUFFER_SIZE);
  if (!buffer) {
    LOG_ERR("LSND", "OOM: network buffer");
    return false;
  }
  if (!openServer()) {
    LOG_ERR("LSND", "Could not listen on port %u: %d", static_cast<unsigned>(PORT), errno);
    stop();
    return false;
  }
  // Without the group a sender can still find the reader by its address.
  if (!openGroup(address)) LOG_ERR("LSND", "Could not join the group: %d", errno);
  hellos = 0;
  return true;
}

void Link::stop() {
  for (int i = 0; i < CONNECTIONS; i++) {
    if (sockets[i] >= 0) drop(i);
  }
  closeSocket(server);
  closeSocket(group);
  buffer.reset();
}

bool Link::openServer() {
  server = openSocket(SOCK_STREAM);
  if (server >= 0 && listen(server, CONNECTIONS) < 0) closeSocket(server);
  return server >= 0;
}

bool Link::openGroup(const uint32_t address) {
  group = openSocket(SOCK_DGRAM);
  if (group < 0) return false;
  ip_mreq join = {};
  join.imr_multiaddr.s_addr = inet_addr(GROUP);
  join.imr_interface.s_addr = address;
  in_addr out = {};
  out.s_addr = address;
  if (setsockopt(group, IPPROTO_IP, IP_ADD_MEMBERSHIP, reinterpret_cast<const char*>(&join), sizeof(join)) < 0 ||
      setsockopt(group, IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<const char*>(&out), sizeof(out)) < 0) {
    closeSocket(group);
    return false;
  }
  return true;
}

void Link::say(const bool announce) {
  const std::string message = announcement(me, announce);
  sockaddr_in to = {};
  to.sin_family = AF_INET;
  to.sin_port = htons(PORT);
  to.sin_addr.s_addr = inet_addr(GROUP);
  sendto(group, message.data(), message.size(), 0, reinterpret_cast<sockaddr*>(&to), sizeof(to));
}

void Link::pollGroup(const uint32_t now) {
  if (group < 0) return;
  constexpr int FIRST = sizeof(HELLO_MS) / sizeof(HELLO_MS[0]);
  if (now - lastHello >= (hellos < FIRST ? HELLO_MS[hellos] : HELLO_AGAIN_MS)) {
    lastHello = now;
    if (hellos < FIRST) hellos++;
    say(true);
  }
  for (int i = 0; i < 4; i++) {
    const int len = recvfrom(group, reinterpret_cast<char*>(buffer.get()), BUFFER_SIZE, 0, nullptr, nullptr);
    if (len <= 0) return;
    if (wantsAnswer(me, reinterpret_cast<const char*>(buffer.get()), static_cast<size_t>(len))) say(false);
  }
}

void Link::welcome(const uint32_t now) {
  for (int i = 0; i < CONNECTIONS; i++) {
    if (sockets[i] >= 0) continue;
    sockaddr_in from = {};
    socklen_t fromLen = sizeof(from);
    int fd = accept(server, reinterpret_cast<sockaddr*>(&from), &fromLen);
    if (fd < 0) return;
    if (!makeNonBlocking(fd)) {
      closeSocket(fd);
      return;
    }
    sockets[i] = fd;
    out[i].clear();
    leaving[i] = false;
    receiver.connected(i, from.sin_addr.s_addr, now);
  }
}

void Link::drop(const int slot) {
  closeSocket(sockets[slot]);
  out[slot].clear();
  leaving[slot] = false;
  receiver.closed(slot);
}

bool Link::serve(const int slot, const uint32_t now) {
  const int fd = sockets[slot];
  char* const bytes = reinterpret_cast<char*>(buffer.get());
  bool heard = false;

  if (leaving[slot]) {
    // Closing with bytes unread would reset the connection and could take our answer with it.
    int len = 0;
    for (int i = 0; i < READS && (len = recv(fd, bytes, BUFFER_SIZE, 0)) > 0; i++) {
    }
    if (len == 0 || (len < 0 && !wouldBlock()) || now - since[slot] >= GOODBYE_MS) drop(slot);
    return false;
  }

  for (int i = 0; i < READS && receiver.wants(slot); i++) {
    const int len = recv(fd, bytes, BUFFER_SIZE, 0);
    if (len > 0) {
      receiver.received(slot, buffer.get(), static_cast<size_t>(len), now);
      heard = true;
      continue;
    }
    if (len == 0 || !wouldBlock()) {
      drop(slot);
      return true;
    }
    break;
  }
  if (!receiver.wants(slot) && !receiver.finished(slot)) {
    // It waits for an answer: has it given up?
    const int len = recv(fd, bytes, 1, MSG_PEEK);
    if (len == 0 || (len < 0 && !wouldBlock())) {
      drop(slot);
      return true;
    }
  }

  const std::string more = receiver.takeOutput(slot);
  if (!more.empty()) {
    out[slot] += more;
    since[slot] = now;
  }
  if (!out[slot].empty()) {
    const int len = send(fd, out[slot].data(), out[slot].size(), 0);
    if (len > 0) {
      out[slot].erase(0, static_cast<size_t>(len));
      since[slot] = now;
    } else if ((len < 0 && !wouldBlock()) || now - since[slot] >= GOODBYE_MS) {
      drop(slot);
      return true;
    }
  }
  if (out[slot].empty() && receiver.finished(slot)) {
    shutdown(fd, SHUT_WR);
    leaving[slot] = true;
    since[slot] = now;
  }
  return heard;
}

bool Link::poll(const uint32_t now) {
  if (server < 0) return false;
  pollGroup(now);
  welcome(now);
  bool heard = false;
  for (int i = 0; i < CONNECTIONS; i++) {
    if (sockets[i] >= 0) heard |= serve(i, now);
  }
  receiver.tick(now);
  return heard;
}

}  // namespace localsend
