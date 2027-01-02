#pragma once

#include <string>

// Where books that arrive on the reader are put.
namespace bookfolders {

// "/Books", spelled as on the card, when it has that folder, else "" for the top of the card: a card kept without
// one stays that way, as the Library shows its other folders only then.
std::string incoming();
// For OPDS: the folder chosen in the OPDS settings, else "opds" (in any spelling) inside incoming(). The top of
// the card when there is no Books folder or "/" was chosen.
std::string opds();
// Whether `path` is read as a book, and ends with an end card: no text document, and no article in /Read Later,
// where the Read Later app puts them.
bool isBook(const std::string& path);

}  // namespace bookfolders
