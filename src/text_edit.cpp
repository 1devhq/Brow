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
void TextBuffer::reset(std::string text){state_.text=std::move(text);state_.cursor=state_.anchor=state_.text.size();undo_.clear();redo_.clear();}
void TextBuffer::checkpoint(){if(undo_.size()>=64)undo_.erase(undo_.begin());undo_.push_back(state_);redo_.clear();}
std::pair<std::size_t,std::size_t> TextBuffer::selection()const{return {std::min(state_.cursor,state_.anchor),std::max(state_.cursor,state_.anchor)};}
std::string TextBuffer::selected_text()const{auto [a,b]=selection();return state_.text.substr(a,b-a);}
void TextBuffer::select_all(){state_.anchor=0;state_.cursor=state_.text.size();}
void TextBuffer::move(std::size_t target,bool extend){
    auto bs=grapheme_boundaries(state_.text);auto it=std::upper_bound(bs.begin(),bs.end(),std::min(target,state_.text.size()));
    state_.cursor=*std::prev(it);if(!extend)state_.anchor=state_.cursor;
}
void TextBuffer::horizontal(int direction,bool extend){
    auto [a,b]=selection();
    if(!extend&&has_selection())move(direction<0?a:b);
    else move(direction<0?previous_grapheme(state_.text,state_.cursor):next_grapheme(state_.text,state_.cursor),extend);
}
void TextBuffer::home(bool whole,bool extend){auto p=state_.cursor?state_.text.rfind('\n',state_.cursor-1):std::string::npos;move(whole||p==std::string::npos?0:p+1,extend);}
void TextBuffer::end(bool whole,bool extend){auto p=state_.text.find('\n',state_.cursor);move(whole||p==std::string::npos?state_.text.size():p,extend);}
void TextBuffer::vertical(int direction,bool extend){
    auto p=state_.cursor?state_.text.rfind('\n',state_.cursor-1):std::string::npos;std::size_t begin=p==std::string::npos?0:p+1;
    auto col=grapheme_boundaries(std::string_view(state_.text).substr(begin,state_.cursor-begin)).size()-1;
    std::size_t target_begin=0,target_end=0;
    if(direction<0){if(!begin)return;target_end=begin-1;auto prev=target_end?state_.text.rfind('\n',target_end-1):std::string::npos;target_begin=prev==std::string::npos?0:prev+1;}
    else{auto next=state_.text.find('\n',state_.cursor);if(next==std::string::npos)return;target_begin=next+1;target_end=state_.text.find('\n',target_begin);if(target_end==std::string::npos)target_end=state_.text.size();}
    auto bs=grapheme_boundaries(std::string_view(state_.text).substr(target_begin,target_end-target_begin));move(target_begin+bs[std::min(col,bs.size()-1)],extend);
}
void TextBuffer::erase_range(std::size_t a,std::size_t b){state_.text.erase(a,b-a);state_.cursor=state_.anchor=a;}
bool TextBuffer::insert(std::string_view s,std::size_t max_bytes){
    auto [a,b]=selection();auto remaining=state_.text.size()-(b-a);if(remaining>max_bytes||s.size()>max_bytes-remaining)return false;if(s.empty()&&a==b)return true;
    checkpoint();state_.text.replace(a,b-a,s);state_.cursor=state_.anchor=a+s.size();return true;
}
void TextBuffer::erase(bool backward){
    auto [a,b]=selection();if(a==b){if(backward)a=previous_grapheme(state_.text,a);else b=next_grapheme(state_.text,b);}
    if(a==b)return;checkpoint();erase_range(a,b);
}
void TextBuffer::undo(){if(undo_.empty())return;redo_.push_back(state_);state_=std::move(undo_.back());undo_.pop_back();}
void TextBuffer::redo(){if(redo_.empty())return;undo_.push_back(state_);state_=std::move(redo_.back());redo_.pop_back();}
}
