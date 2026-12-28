#pragma once
#include <string_view>
#include <string>
#include <utility>
#include <vector>
#include <cstddef>
namespace brow {
// Byte offsets of Unicode extended grapheme boundaries (including 0/end).
std::vector<std::size_t> grapheme_boundaries(std::string_view);
std::size_t previous_grapheme(std::string_view,std::size_t);
std::size_t next_grapheme(std::string_view,std::size_t);
class TextBuffer {
    struct State{std::string text;std::size_t cursor=0,anchor=0;};
    State state_;
    std::vector<State> undo_,redo_;
    void checkpoint();
    void erase_range(std::size_t,std::size_t);
public:
    void reset(std::string text);
    const std::string& text()const{return state_.text;}
    std::size_t cursor()const{return state_.cursor;}
    std::pair<std::size_t,std::size_t> selection()const;
    std::string selected_text()const;
    bool has_selection()const{return state_.anchor!=state_.cursor;}
    void select_all();
    void move(std::size_t,bool extend=false);
    void horizontal(int direction,bool extend=false);
    void vertical(int direction,bool extend=false);
    void home(bool whole=false,bool extend=false);
    void end(bool whole=false,bool extend=false);
    bool insert(std::string_view,std::size_t max_bytes=16384);
    void erase(bool backward);
    void undo();
    void redo();
};
}
