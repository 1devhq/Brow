#pragma once
#include "brow/project.hpp"
namespace brow {
inline constexpr std::size_t editor_source_limit=16384;
std::unique_ptr<App> editor_model(std::string source,std::string status="Ready",bool studio=false);
Json flatten_project(Json project);
void add_editor_widget(Json& project,std::string kind,std::string parent);
void edit_editor_widget(Json& project,std::string id,std::string label,std::string parent);
void remove_editor_widget(Json& project,std::string id);
void move_editor_widget(Json& project,std::string id,int direction);
// Native runner only; file writes occur on the host after a user action, not in a kernel callback.
int edit_project_file(const std::filesystem::path& path,bool studio=false,const std::vector<std::string>& args={});
int studio_workspace(const std::vector<std::string>& args={});
}
