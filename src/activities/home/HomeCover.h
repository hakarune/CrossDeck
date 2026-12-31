#pragma once

#include <string>

class GfxRenderer;
struct Rect;

// Cover pictures for the Home screens. They are kept beside the book's other
// cached files, one for each height a screen asks for.
namespace homecover {

// Where a book's covers are, with a mark for the height; "" for a format
// without covers.
std::string pattern(const std::string& bookPath);
bool exists(const std::string& pattern, int height);
// Of any height.
bool existsAny(const std::string& pattern);
// Whether making the cover was tried this boot and failed.
bool failed(const std::string& bookPath);
// Slow: reads the picture out of the book. True once the cover is there.
bool make(const std::string& bookPath, int height);
bool draw(const GfxRenderer& renderer, const std::string& pattern, const Rect& box);

}  // namespace homecover
