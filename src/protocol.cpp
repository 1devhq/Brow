#include "brow/protocol.hpp"
#include <memory>
namespace brow {
namespace {
bool revision(const Json& value){return (value.type()==::Json::intValue||value.type()==::Json::uintValue)&&value.isUInt64();}
bool parse_call(const Json& value,Call& call){
    if(!value.isObject()||!value["action"].isString()||value["action"].asString().size()>128)return false;
    for(const auto&k:value.getMemberNames())if(k!="action"&&k!="params")return false;
    if(value.isMember("params")&&!value["params"].isObject())return false;
    call.action=value["action"].asString();if(value.isMember("params"))call.params=value["params"];return true;
}
}
std::string encode(const Json&value){::Json::StreamWriterBuilder b;b["indentation"]="";return ::Json::writeString(b,value);}
Json dispatch(Kernel& kernel,const Session& session,std::string_view frame){
    auto bad=[&](std::string code,std::string msg){return failure({std::move(code),"",std::move(msg),true},kernel.revision());};
    if(frame.size()>max_frame)return bad("FRAME_TOO_LARGE","Max frame size is 65536 bytes.");
    try {
    ::Json::CharReaderBuilder b;b["collectComments"]=false;b["allowComments"]=false;b["strictRoot"]=true;b["failIfExtra"]=true;b["rejectDupKeys"]=true;b["stackLimit"]=32;
    Json q;std::string errors;std::unique_ptr<::Json::CharReader> reader(b.newCharReader());
    if(!reader->parse(frame.data(),frame.data()+frame.size(),&q,&errors)||!q.isObject())return bad("INVALID_JSON","Expected one JSON object.");
    const auto finish=[&](Json j){if(q.isMember("id")&&(q["id"].isString()||q["id"].isInt64()))j["id"]=q["id"];return j;};
    if(!q["op"].isString())return finish(bad("INVALID_REQUEST","Missing operation."));
    const auto op=q["op"].asString();
    if(op=="hello"){
        Json j(::Json::objectValue);j["ok"]=true;j["protocol"]="brow/1";j["rev"]=::Json::UInt64(kernel.revision());j["max_frame"]=::Json::UInt64(max_frame);
        j["external_actions"]=false;j["operations"]=Json(::Json::arrayValue);for(auto o:{"snapshot","diff","invoke","batch"})j["operations"].append(o);
        return finish(j);
    }
    if(op=="snapshot"){
        if(q.isMember("role")&&!q["role"].isString())return finish(bad("INVALID_REQUEST","Role must be a string."));
        return finish(kernel.snapshot(session,q.get("role","").asString()));
    }
    if(op=="diff"){
        if(!revision(q["since_rev"]))return finish(bad("INVALID_REQUEST","since_rev is required."));
        return finish(kernel.diff(q["since_rev"].asUInt64(),session));
    }
    if(op=="invoke"||op=="batch"){
        if(!revision(q["expected_rev"]))return finish(bad("INVALID_REQUEST","expected_rev is required."));
        if(q.isMember("preview")&&!q["preview"].isBool())return finish(bad("INVALID_REQUEST","preview must be boolean."));
        const bool preview=q.get("preview",false).asBool();
        std::vector<Call> calls;
        if(op=="invoke"){
            Call c;if(!parse_call(q["call"],c))return finish(bad("INVALID_CALL","Expected a typed call."));calls.push_back(std::move(c));
        }else{
            if(!q["calls"].isArray()||q["calls"].empty()||q["calls"].size()>32)return finish(bad("INVALID_BATCH","Expected 1 to 32 calls."));
            for(const auto&v:q["calls"]){Call c;if(!parse_call(v,c))return finish(bad("INVALID_CALL","Expected typed calls."));calls.push_back(std::move(c));}
        }
        return finish(kernel.batch(q["expected_rev"].asUInt64(),calls,session,preview));
    }
    return finish(bad("UNKNOWN_OPERATION","Operation not available."));
    } catch(const ::Json::Exception&) {
        return bad("INVALID_JSON","Invalid JSON, type, or nesting limit.");
    } catch(const std::exception&) {
        return bad("PROTOCOL_ERROR","Request could not be processed.");
    }
}
}
