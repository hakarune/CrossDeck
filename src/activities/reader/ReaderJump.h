#pragma once

#include <optional>
#include <string>
#include <utility>

#include "activities/ActivityResult.h"

// Where in a book the reader is to open, when a note was chosen outside it. The
// next reader takes it, whichever book it opens.
namespace readerjump {

struct Jump {
  std::string book;
  ProgressChangeResult to;
};
inline std::optional<Jump> pending;

inline void set(std::string book, ProgressChangeResult to) { pending = Jump{std::move(book), std::move(to)}; }
inline std::optional<ProgressChangeResult> take(const std::string& book) {
  auto jump = std::exchange(pending, std::nullopt);
  if (!jump || jump->book != book) return std::nullopt;
  return std::move(jump->to);
}

}  // namespace readerjump
