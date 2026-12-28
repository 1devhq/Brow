#pragma once
#include "brow/app.hpp"
#include <filesystem>
#include <memory>
namespace brow {
inline constexpr std::size_t max_project_size=1024*1024;
using ProjectHandler=std::function<Error(std::string_view,State&,const Json&)>;
Json parse_json(std::string_view text,std::size_t limit=max_project_size);
Json read_project(const std::filesystem::path&);
std::string format_project(const Json&);
Json starter_project(std::string title="Hello Brow");
// Host handlers mutate candidate state only: the kernel may preview or roll back.
std::unique_ptr<App> build_project(const Json&,ProjectHandler handler={},const std::filesystem::path& asset_base={});
}
