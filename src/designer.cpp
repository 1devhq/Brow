#include "brow/designer.hpp"
#include "brow/protocol.hpp"
#include <cctype>
#include <stdexcept>
namespace brow {
std::vector<JsonSpan> json_spans(std::string_view s){
    std::vector<JsonSpan> out;
    auto digit=[](char c){return c>='0'&&c<='9';};
    for(std::size_t i=0;i<s.size();){
        const auto start=i;auto type=JsonToken::Invalid;char c=s[i++];
        if(c==' '||c=='\t'||c=='\r'){type=JsonToken::Text;while(i<s.size()&&(s[i]==' '||s[i]=='\t'||s[i]=='\r'))++i;}
        else if(c=='"'){
            bool closed=false,escape=false;while(i<s.size()){char n=s[i++];if(escape){escape=false;continue;}if(n=='\\'){escape=true;continue;}if(n=='"'){closed=true;break;}}
            auto j=i;while(j<s.size()&&(s[j]==' '||s[j]=='\t'))++j;type=!closed?JsonToken::Invalid:j<s.size()&&s[j]==':'?JsonToken::Key:JsonToken::String;
        }else if(digit(c)||c=='-'){while(i<s.size()&&(digit(s[i])||s[i]=='.'||s[i]=='e'||s[i]=='E'||s[i]=='+'||s[i]=='-'))++i;type=JsonToken::Number;}
        else if(std::string_view("{}[]:,").find(c)!=std::string_view::npos)type=JsonToken::Punctuation;
        else if(std::isalpha(static_cast<unsigned char>(c))){while(i<s.size()&&std::isalpha(static_cast<unsigned char>(s[i])))++i;auto word=s.substr(start,i-start);type=word=="true"||word=="false"||word=="null"?JsonToken::Literal:JsonToken::Invalid;}
        else {while(i<s.size()&&(static_cast<unsigned char>(s[i])&0xc0)==0x80)++i;}
        out.push_back({start,i-start,type});
    }return out;
}
Json PreviewDebugger::perform(App& app,const Pending& p){
    auto before=app.kernel().state();auto revision=app.kernel().revision();std::string action;
    for(const auto& w:app.widgets())if(w.id==p.widget)action=w.action;
    Json result=p.revision!=revision?failure({"STALE_REVISION",p.widget,"Preview state changed before step",true},revision):
        p.value?app.input(p.widget,*p.value,revision):app.activate(p.widget);
    Json changes(::Json::objectValue);
    for(const auto& [k,v]:app.kernel().state())if(before.at(k)!=v){changes[k]["before"]=before.at(k);changes[k]["after"]=v;}
    events_.push_back({p.widget,action,revision,app.kernel().revision(),result,changes});if(events_.size()>128)events_.pop_front();
    return result;
}
Json PreviewDebugger::dispatch(App& app,std::string id,std::optional<Json> value,std::uint64_t rev){
    std::string action;for(const auto& w:app.widgets())if(w.id==id)action=w.action;
    if(pending_)return failure({"DEBUG_PENDING",id,"Step or reset the pending action",true},app.kernel().revision());
    Pending p{std::move(id),std::move(value),rev};
    if(paused||(!breakpoint.empty()&&action==breakpoint)){
        pending_=std::move(p);Json r(::Json::objectValue);r["ok"]=true;r["kind"]="debug-paused";r["rev"]=::Json::UInt64(app.kernel().revision());return r;
    }
    return perform(app,p);
}
Json PreviewDebugger::step(App& app){
    if(!pending_)return failure({"NO_PENDING_ACTION","","No pending action"},app.kernel().revision());
    auto p=std::move(*pending_);pending_.reset();return perform(app,p);
}
}
