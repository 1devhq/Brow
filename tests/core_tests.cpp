#include "brow/studio.hpp"
#include "brow/protocol.hpp"
#include "brow/layout.hpp"
#include <iostream>
#include <cmath>
using brow::Call;using brow::Kernel;using brow::Session;
using Value=Json::Value;
int main(){
    int fails=0,checks=0;
    auto check=[&](bool ok,const char*name){++checks;if(!ok){++fails;std::cerr<<"FAIL: "<<name<<'\n';}};
    auto k=brow::studio_model();auto s=brow::studio_session();
    auto result=k.snapshot(s);
    check(result["ok"].asBool()&&result["nodes"].size()==6&&result["rev"].asUInt64()==0,"initial snapshot");
    bool tagged=false;for(auto&v:result["nodes"])if(v["id"]=="workspace.name")tagged=v["value_trust"]=="untrusted_data";
    check(tagged,"untrusted field provenance");
    check(k.snapshot(s,"textbox")["nodes"].size()==1,"role scoped snapshot");
    check(k.invoke(0,Call{"demo.run"},s)["ok"].asBool()&&k.state().at("runs")==1,"action mutates state");
    check(k.revision()==1,"revision increments once");
    check(k.invoke(0,Call{"demo.run"},s)["error"]["code"]=="STALE_REVISION","stale action blocked");
    check(k.diff(0,s)["nodes"]["changed"].size()==2,"minimal node diff");
    check(k.diff(1,s)["nodes"]["changed"].empty(),"empty diff");
    check(k.diff(9,s)["error"]["code"]=="INVALID_REVISION","future revision blocked");
    Value rename(Json::objectValue);rename["name"]="Editor";
    check(k.invoke(1,{"workspace.rename",rename},s,true)["kind"]=="preview"&&k.state().at("workspace")=="Wrob prototype"&&k.revision()==1,"preview nonmutating");
    Value motion(Json::objectValue);motion["value"]=90;
    auto batch=k.batch(1,{{"workspace.rename",rename},{"motion.set",motion},{"demo.run"}},s);
    check(batch["ok"].asBool()&&k.revision()==2&&k.state().at("runs")==2&&k.state().at("workspace")=="Editor","atomic batch commits once");
    motion["value"]=101;
    check(!k.batch(2,{{"demo.run"},{"motion.set",motion}},s)["ok"].asBool()&&k.revision()==2&&k.state().at("runs")==2,"rollback on rejected batch");
    motion["value"]=1.0;check(!k.invoke(2,{"motion.set",motion},s)["ok"].asBool(),"floating input rejected");
    Value reduce(Json::objectValue);reduce["enabled"]=true;
    check(k.invoke(2,{"motion.reduce",reduce},s)["ok"].asBool(),"toggle action");
    motion["value"]=20;check(k.invoke(3,{"motion.set",motion},s)["error"]["code"]=="ACTION_DISABLED","disabled reason enforced");
    check(k.diff(2,s)["actions"]["changed"].size()==1,"action availability diff");
    check(k.invoke(3,{"demo.run"},Session{})["error"]["code"]=="CAPABILITY_DENIED","capabilities");
    Session elevated{{"demo.external"}};
    check(k.invoke(3,{"demo.external"},elevated)["error"]["code"]=="CONFIRMATION_REQUIRED","external effect blocked even with grant");
    rename["name"]=std::string(80,'a');check(!k.invoke(3,{"workspace.rename",rename},s)["ok"].asBool(),"bounded string");
    rename["name"]="";check(k.invoke(3,{"workspace.rename",rename},s)["error"]["code"]=="EMPTY_NAME","domain validation");
    rename["name"]="x\n";check(!k.invoke(3,{"workspace.rename",rename},s)["ok"].asBool(),"control characters rejected");
    rename["name"]=std::string("\xff",1);check(!k.invoke(3,{"workspace.rename",rename},s)["ok"].asBool(),"invalid UTF-8 rejected");
    check(k.invoke(3,{"nonexistent"},s)["error"]["code"]=="UNKNOWN_ACTION","unknown action");
    for(int i=0;i<130;++i)k.invoke(k.revision(),{"demo.run"},s);
    check(k.diff(0,s)["resync"].asBool(),"expired revision returns replacement snapshot");
    const auto parts=brow::flex({0,0,100,40},brow::Axis::Horizontal,{{10,1},{10,2}},10,5);
    check(parts.size()==2&&std::abs(parts[0].x-5)<0.01&&std::abs(parts[1].x+parts[1].w-95)<0.01,"flex geometry fits bounds");
    check(brow::flex({0,0,10,10},brow::Axis::Vertical,{{20,1},{20,1}})[0].h==5,"constrained layout shrinks");
    check(brow::dispatch(k,s,"{bad")["error"]["code"]=="INVALID_JSON","malformed json");
    check(brow::dispatch(k,s,"{\"op\":\"hello\",\"op\":\"snapshot\"}")["error"]["code"]=="INVALID_JSON","duplicate keys");
    check(brow::dispatch(k,s,"{\"op\":\"invoke\",\"expected_rev\":1.0,\"call\":{\"action\":\"demo.run\"}}")["error"]["code"]=="INVALID_REQUEST","fractional wire revision rejected");
    check(brow::dispatch(k,s,std::string(65537,'x'))["error"]["code"]=="FRAME_TOO_LARGE","oversize frame");
    std::cout<<checks-fails<<"/"<<checks<<" semantic checks passed\n";return fails?1:0;
}
