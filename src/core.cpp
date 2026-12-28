#include "brow/core.hpp"
#include <algorithm>
#include <stdexcept>
#include <limits>

namespace brow {
namespace {
Json list() { return Json(::Json::arrayValue); }
Json obj() { return Json(::Json::objectValue); }
bool safe_text(const std::string& s,bool multiline=false){
    for(std::size_t i=0;i<s.size();){
        unsigned cp=static_cast<unsigned char>(s[i++]);if((cp<32&&!(multiline&&(cp==10||cp==9)))||cp==127)return false;
        if(cp<128)continue;
        unsigned need=0,min=0;
        if(cp>=0xc2&&cp<=0xdf){need=1;cp&=31;min=128;}
        else if(cp>=0xe0&&cp<=0xef){need=2;cp&=15;min=2048;}
        else if(cp>=0xf0&&cp<=0xf4){need=3;cp&=7;min=65536;}
        else return false;
        if(i+need>s.size())return false;
        while(need--){unsigned c=static_cast<unsigned char>(s[i++]);if((c&0xc0)!=0x80)return false;cp=(cp<<6)|(c&63);}
        if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return false;
    }
    return true;
}
bool valid_id(const std::string& id) {
    if (id.empty() || id.size() > 128) return false;
    for (unsigned char c:id) if (!(c>='a'&&c<='z') && !(c>='A'&&c<='Z') && !(c>='0'&&c<='9') && c!='.' && c!='_' && c!='-' && c!=':' && c!='/') return false;
    return true;
}
Json delta(const Json& before,const Json& after) {
    Json d=obj(); d["added"]=list();d["changed"]=list();d["removed"]=list();
    std::map<std::string,Json> a,b;
    for(const auto& n:before) a[n["id"].asString()]=n;
    for(const auto& n:after) b[n["id"].asString()]=n;
    for(const auto&[id,n]:b) { if(!a.contains(id))d["added"].append(n);else if(a.at(id)!=n)d["changed"].append(n); }
    for(const auto&[id,n]:a) { (void)n; if(!b.contains(id)) d["removed"].append(id); }
    return d;
}
}
bool Session::allows(const std::string& action) const { return allowed_actions.contains(action); }
std::string effect_name(Effect e) {
    switch(e){case Effect::Read:return "read";case Effect::LocalWrite:return "local_write";case Effect::External:return "external";case Effect::Irreversible:return "irreversible";}
    return "unknown";
}
Json failure(const Error& e,std::uint64_t rev) {
    Json j=obj();j["ok"]=false;j["rev"]=::Json::UInt64(rev);j["error"]=obj();
    j["error"]["code"]=e.code;j["error"]["field_id"]=e.field;j["error"]["message"]=e.message;
    j["error"]["retryable"]=e.retryable;j["error"]["detail"]=e.detail;return j;
}
void Kernel::assert_unsealed() const {if(sealed_)throw std::logic_error("kernel schema is sealed");}
void Kernel::add_state(std::string id,Json value){
    assert_unsealed();if(!valid_id(id)||!state_.emplace(std::move(id),std::move(value)).second)throw std::invalid_argument("invalid/duplicate state id");
}
void Kernel::add_node(Node n){
    assert_unsealed();if(!valid_id(n.id)||n.role.empty()||n.label.empty())throw std::invalid_argument("invalid node");
    auto id=n.id;if(!nodes_.emplace(id,std::move(n)).second)throw std::invalid_argument("duplicate node id");
}
void Kernel::add_action(Action a){
    assert_unsealed();if(!valid_id(a.id)||a.label.empty()||!a.mutate)throw std::invalid_argument("invalid action");
    for(const auto&[id,p]:a.parameters){
        if(!valid_id(id)|| (p.type!="string"&&p.type!="integer"&&p.type!="boolean") ||
           (p.type=="string"&&(!p.max_length||p.max_length>16384)) ||
           (p.type=="integer"&&(p.min>p.max||p.step<=0)))throw std::invalid_argument("invalid parameter schema");
    }
    auto id=a.id;if(!actions_.emplace(id,std::move(a)).second)throw std::invalid_argument("duplicate action id");
}
void Kernel::seal(){
    assert_unsealed();for(const auto&[id,n]:nodes_){(void)id;if(!n.state_key.empty()&&!state_.contains(n.state_key))throw std::invalid_argument("unknown state binding");
        for(const auto&a:n.actions)if(!actions_.contains(a))throw std::invalid_argument("unknown node action");
        if(!n.visible_key.empty()&&(!state_.contains(n.visible_key)||state_.at(n.visible_key).type()!=n.visible_value.type()))throw std::invalid_argument("invalid visibility binding");
        if(n.modal&&(!n.parent.empty()||n.visible_key.empty()))throw std::invalid_argument("modal must be a conditional root");
        std::set<std::string> ancestors{id};
        auto parent=n.parent;
        while(!parent.empty()){
            if(!nodes_.contains(parent)||!ancestors.insert(parent).second)throw std::invalid_argument("invalid node parent");
            parent=nodes_.at(parent).parent;
        }
    }
    sealed_=true;history_.emplace_back(rev_,state_);
}
Json Kernel::projection(const State&s,const Session& session,const std::string& role)const{
    Json out=obj();out["nodes"]=list();out["actions"]=list();std::set<std::string> referenced;
    std::string active_modal;
    for(const auto&[id,n]:nodes_)if(n.modal&&s.at(n.visible_key)==n.visible_value)active_modal=id;
    for(const auto&[id,n]:nodes_){
        if(!role.empty()&&n.role!=role)continue;
        Json j=obj();j["id"]=id;j["role"]=n.role;j["label"]=n.label;j["label_trust"]="trusted_ui";j["actions"]=list();
        if(!n.parent.empty())j["parent"]=n.parent;
        bool visible=true;const Node* current=&n;std::string root=id;
        while(current){
            if(!current->visible_key.empty()&&s.at(current->visible_key)!=current->visible_value){visible=false;break;}
            root=current->id;current=current->parent.empty()?nullptr:&nodes_.at(current->parent);
        }
        if(!active_modal.empty()&&root!=active_modal)visible=false;
        j["visible"]=visible;j["focusable"]=n.focusable;if(n.modal)j["modal"]=true;
        if(!n.description.empty())j["description"]=n.description;
        if(!n.state_key.empty()){j["value"]=s.at(n.state_key);j["value_trust"]=n.trusted_value?"trusted_ui":"untrusted_data";}
        for(const auto& aid:n.actions){j["actions"].append(aid);referenced.insert(aid);}
        out["nodes"].append(j);
    }
    for(const auto&[id,a]:actions_){
        if(!role.empty()&&!referenced.contains(id))continue;
        Json j=obj();j["id"]=id;j["label"]=a.label;j["effect"]=effect_name(a.effect);
        j["requires_confirm"]=a.effect==Effect::External||a.effect==Effect::Irreversible;
        std::string reason;
        if(!session.allows(id))reason="capability_denied";
        else if(j["requires_confirm"].asBool())reason="human_confirmation_unimplemented";
        else if(a.disabled_reason){try{reason=a.disabled_reason(s);}catch(...){reason="handler_error";}}
        j["enabled"]=reason.empty();if(!reason.empty())j["disabled_reason"]=reason;
        j["parameters"]=obj();
        for(const auto&[k,p]:a.parameters){
            Json schema=obj();schema["type"]=p.type;
            if(p.type=="integer"){schema["min"]=p.min;schema["max"]=p.max;schema["step"]=p.step;}
            if(p.type=="string"){schema["max_length"]=::Json::UInt64(p.max_length);if(p.multiline)schema["multiline"]=true;}
            if(!p.choices.empty()){schema["enum"]=list();for(const auto&c:p.choices)schema["enum"].append(c);}
            j["parameters"][k]=schema;
        }
        out["actions"].append(j);
    }
    return out;
}
Json Kernel::snapshot(const Session& s,const std::string& role)const{
    if(!sealed_)return failure({"NOT_READY","","Schema is not sealed."},rev_);
    Json j=projection(state_,s,role);j["ok"]=true;j["kind"]="snapshot";j["rev"]=::Json::UInt64(rev_);return j;
}
Json Kernel::diff(std::uint64_t since,const Session&s)const{
    if(!sealed_)return failure({"NOT_READY","","Schema is not sealed."},rev_);
    if(since>rev_)return failure({"INVALID_REVISION","","Revision is in the future.",true},rev_);
    const auto it=std::find_if(history_.begin(),history_.end(),[&](const auto&v){return v.first==since;});
    if(it==history_.end()){auto j=snapshot(s);j["resync"]=true;return j;}
    const auto before=projection(it->second,s),after=projection(state_,s);
    Json j=obj();j["ok"]=true;j["kind"]="diff";j["since_rev"]=::Json::UInt64(since);j["rev"]=::Json::UInt64(rev_);
    j["nodes"]=delta(before["nodes"],after["nodes"]);j["actions"]=delta(before["actions"],after["actions"]);return j;
}
Error Kernel::validate(const Action&a,const Json&p)const{
    if(!p.isObject())return {"INVALID_PARAMS",a.id,"Parameters must be an object.",true};
    for(const auto&k:p.getMemberNames())if(!a.parameters.contains(k))return {"UNKNOWN_PARAMETER",k,"Unknown parameter.",true};
    for(const auto&[k,s]:a.parameters){
        if(!p.isMember(k))return {"MISSING_PARAMETER",k,"Required parameter missing.",true};
        const auto&v=p[k];bool good=false;
        if(s.type=="boolean")good=v.isBool();
        if(s.type=="integer")good=(v.type()==::Json::intValue||v.type()==::Json::uintValue)&&v.isInt()&&v.asInt()>=s.min&&v.asInt()<=s.max&&(v.asInt()==s.max||(static_cast<long long>(v.asInt())-s.min)%s.step==0);
        if(s.type=="string"){good=v.isString()&&v.asString().size()<=s.max_length;
            if(good)good=safe_text(v.asString(),s.multiline);
            if(good&&!s.choices.empty())good=std::find(s.choices.begin(),s.choices.end(),v.asString())!=s.choices.end();
        }
        if(!good)return {"INVALID_VALUE",k,"Value violates parameter schema.",true};
    }return {};
}
Json Kernel::invoke(std::uint64_t expected,const Call& call,const Session&s,bool preview){return batch(expected,{call},s,preview);}
Json Kernel::batch(std::uint64_t expected,const std::vector<Call>& calls,const Session&s,bool preview){
    if(!sealed_)return failure({"NOT_READY","","Schema is not sealed."},rev_);
    if(expected!=rev_)return failure({"STALE_REVISION","","Refresh state before retrying.",true},rev_);
    if(calls.empty()||calls.size()>32)return failure({"INVALID_BATCH","","Batch must contain 1 to 32 actions.",true},rev_);
    State candidate=state_;
    for(std::size_t i=0;i<calls.size();++i){
        const auto&c=calls[i];auto it=actions_.find(c.action);
        Error e;
        if(it==actions_.end())e={"UNKNOWN_ACTION",c.action,"Unknown action."};
        else if(!s.allows(c.action))e={"CAPABILITY_DENIED",c.action,"Session lacks this action capability."};
        else{
            const auto&a=it->second;
            if(a.effect==Effect::External||a.effect==Effect::Irreversible)e={"CONFIRMATION_REQUIRED",c.action,"External and irreversible actions cannot be executed by this prototype."};
            else if(a.disabled_reason){
                try{const auto reason=a.disabled_reason(candidate);if(!reason.empty())e={"ACTION_DISABLED",c.action,reason,true};}
                catch(...){e={"HANDLER_ERROR",c.action,"Disabled-state handler failed."};}
            }
            if(!e){
            if((e=validate(a,c.params))) {}
            else {try{
                const State before=candidate;
                e=a.mutate(candidate,c.params);
                if(!e){
                    if(candidate.size()!=state_.size()) e={"SCHEMA_VIOLATION",c.action,"State-key set changed."};
                    else for(const auto&[id,value]:state_)if(!candidate.contains(id)||candidate.at(id).type()!=value.type()){e={"SCHEMA_VIOLATION",id,"State key or type changed."};break;}
                    if(a.effect==Effect::Read&&candidate!=before)e={"SCHEMA_VIOLATION",c.action,"Read action attempted mutation."};
                }
            }catch(...){e={"HANDLER_ERROR",c.action,"Action handler failed."};}}
            }
        }
        if(e){e.detail["batch_index"]=::Json::UInt64(i);return failure(e,rev_);}
    }
    if(preview){
        const auto before=projection(state_,s),after=projection(candidate,s);Json j=obj();j["ok"]=true;j["kind"]="preview";j["rev"]=::Json::UInt64(rev_);
        j["nodes"]=delta(before["nodes"],after["nodes"]);j["actions"]=delta(before["actions"],after["actions"]);return j;
    }
    const auto previous=rev_;
    if(candidate!=state_){
        if(rev_==std::numeric_limits<std::uint64_t>::max())return failure({"REVISION_EXHAUSTED","","Revision exhausted."},rev_);
        state_=std::move(candidate);++rev_;history_.emplace_back(rev_,state_);if(history_.size()>128)history_.pop_front();
    }
    return diff(previous,s);
}
} // namespace brow
