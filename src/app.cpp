#include "brow/app.hpp"
#include "brow/protocol.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>
namespace brow {
App::App(std::string title):title_(std::move(title)) {}
App& App::state(std::string key, Json value) { kernel_.add_state(std::move(key),std::move(value)); return *this; }
App& App::action(Action a) {
    auto id=a.id; kernel_.add_action(std::move(a)); session_.allowed_actions.insert(id); return *this;
}
App& App::add(Widget w) {
    const auto role=w.kind==WidgetKind::Label?"label":w.kind==WidgetKind::Button?"button":"switch";
    kernel_.add_node({w.id,role,w.label,w.state,w.action.empty()?std::vector<std::string>{}:std::vector<std::string>{w.action},false});
    widgets_.push_back(std::move(w)); return *this;
}
App& App::label(std::string id,std::string caption,std::string state) { return add({WidgetKind::Label,std::move(id),std::move(caption),std::move(state),{}}); }
App& App::button(std::string id,std::string caption,std::string action) { if(action.empty())throw std::invalid_argument("button requires action");return add({WidgetKind::Button,std::move(id),std::move(caption),{},std::move(action)}); }
App& App::toggle(std::string id,std::string caption,std::string state,std::string action) { if(state.empty()||action.empty())throw std::invalid_argument("toggle requires state and action");return add({WidgetKind::Toggle,std::move(id),std::move(caption),std::move(state),std::move(action)}); }
void App::seal() {
    if(sealed_)return;
    for(const auto& w:widgets_)if(w.kind==WidgetKind::Toggle){
        auto it=kernel_.state().find(w.state);
        if(it==kernel_.state().end()||!it->second.isBool())throw std::invalid_argument("toggle requires boolean state");
    }
    kernel_.seal();sealed_=true;
}
Json App::snapshot() const { return kernel_.snapshot(session_); }
Json App::request(std::string_view frame) { return dispatch(kernel_,session_,frame); }
Json App::activate(const std::string& id) {
    auto it=std::find_if(widgets_.begin(),widgets_.end(),[&](const Widget& w){return w.id==id;});
    if(it==widgets_.end()||it->kind==WidgetKind::Label)return failure({"INVALID_WIDGET",id,"Widget is not interactive."},kernel_.revision());
    if(!sealed_)return failure({"NOT_READY",id,"Seal app first."},kernel_.revision());
    Json p(::Json::objectValue);
    if(it->kind==WidgetKind::Toggle)p["enabled"]=!kernel_.state().at(it->state).asBool();
    return kernel_.invoke(kernel_.revision(),{it->action,p},session_);
}
}
