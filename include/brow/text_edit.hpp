#pragma once
#include <string_view>
#include <vector>
#include <cstddef>
namespace brow {
// Byte offsets of Unicode extended grapheme boundaries (including 0/end).
std::vector<std::size_t> grapheme_boundaries(std::string_view);
std::size_t previous_grapheme(std::string_view,std::size_t);
std::size_t next_grapheme(std::string_view,std::size_t);
}
