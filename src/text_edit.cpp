#include "brow/text_edit.hpp"
#include <utf8proc.h>
#include <algorithm>
namespace brow {
std::vector<std::size_t> grapheme_boundaries(std::string_view s){
    std::vector<std::size_t> result{0};utf8proc_int32_t prev=0,state=0;bool first=true;
    for(std::size_t i=0;i<s.size();){
        utf8proc_int32_t cp=0;auto n=utf8proc_iterate(reinterpret_cast<const utf8proc_uint8_t*>(s.data()+i),static_cast<utf8proc_ssize_t>(s.size()-i),&cp);
        if(n<=0){cp=0xfffd;n=1;}
        if(!first&&utf8proc_grapheme_break_stateful(prev,cp,&state))result.push_back(i);
        first=false;prev=cp;i+=static_cast<std::size_t>(n);
    }
    if(result.back()!=s.size())result.push_back(s.size());return result;
}
std::size_t previous_grapheme(std::string_view s,std::size_t i){auto b=grapheme_boundaries(s);auto it=std::lower_bound(b.begin(),b.end(),std::min(i,s.size()));return it==b.begin()?0:*--it;}
std::size_t next_grapheme(std::string_view s,std::size_t i){auto b=grapheme_boundaries(s);auto it=std::upper_bound(b.begin(),b.end(),i);return it==b.end()?s.size():*it;}
}
