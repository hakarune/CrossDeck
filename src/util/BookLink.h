#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// Where a book can be looked up and reviewed: an address for a QR code. Nothing is
// sent from here, a phone opens it.
namespace booklink {

// Saved in the settings: add new ones at the end.
enum class Site : uint8_t { Goodreads, StoryGraph, OpenLibrary, None, Count };

const char* siteName(Site site);  // "" for None

// The 10 or 13 characters of an ISBN that adds up, "" otherwise.
std::string cleanIsbn(const std::string& text);

// By its ISBN, or by title and author, of which as many words as fit in `maxLength`.
// "" when there is nothing to look for.
std::string address(Site site, const std::string& isbn, const std::string& title, const std::string& author,
                    size_t maxLength);

}  // namespace booklink
