#pragma once
#include "brow/core.hpp"
#include <string_view>
namespace brow {
constexpr std::size_t max_frame = 65536;
Json dispatch(Kernel&,const Session&,std::string_view frame);
std::string encode(const Json&);
}
