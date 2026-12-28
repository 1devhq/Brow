#pragma once
#include "brow/editor.hpp"
#include <optional>
#include <deque>
namespace brow {
enum class JsonToken { Text, Key, String, Number, Literal, Punctuation, Invalid };
struct JsonSpan { std::size_t start,length; JsonToken kind; };
std::vector<JsonSpan> json_spans(std::string_view line);
enum class DropMode { Inside, Before, After };
void drop_editor_widget(Json& project,std::string id,std::string kind,std::string target,DropMode);
struct DebugEvent {std::string widget,action; std::uint64_t before,after; Json result,changes;};
// Keeps one pending action at a breakpoint. No host-side code is executed.
class PreviewDebugger {
    struct Pending {std::string widget;std::optional<Json> value;std::uint64_t revision;};
    std::optional<Pending> pending_;
    std::deque<DebugEvent> events_;
    Json perform(App&,const Pending&);
public:
    bool paused=false;
    std::string breakpoint;
    bool pending()const{return pending_.has_value();}
    const std::deque<DebugEvent>& events()const{return events_;}
    Json dispatch(App&,std::string id,std::optional<Json> value,std::uint64_t revision);
    Json step(App&);
    void clear(){pending_.reset();events_.clear();}
};
int run_designer(App&,int,char**,const std::function<bool(App&)>&,const std::filesystem::path& asset_base);
}
