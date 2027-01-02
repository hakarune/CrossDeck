#pragma once

#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>

#include <string>

// The library index as the settings ask for it: with or without the details in
// the books, and of the book folders or the whole card.
namespace libraryindex {

// Opens the index; false when it is missing, stale or built for other settings.
bool openCurrent(library::LibraryIndexFile& index);

// Whether the Library shows only the book folders: not when set to all folders,
// nor on a card without a Books folder. Looks on the card.
bool bookFoldersOnly();

// Walks the card. The index must be closed, and nothing else may read the card.
bool rebuild(library::BuildStats& stats);

// Rebuilds the index and looks for the one book that has the file name of
// `path`. Changes `path` to where it is now; false when there is no such book,
// or more than one.
bool findMovedBook(std::string& path);

}  // namespace libraryindex
