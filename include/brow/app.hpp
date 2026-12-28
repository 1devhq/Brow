#pragma once
#include "brow/core.hpp"
#include "brow/layout.hpp"
#include <string>
#include <string_view>
#include <vector>
namespace brow {
enum class WidgetKind {
    Label, Button, Toggle, Checkbox, Slider, Number, Text, Multiline, Select,
    Radio, Tabs, Progress, List, Table, Tree, Chart, Separator,
    Row, Column, Grid, Panel, Card, Scroll, Toolbar, Sidebar, Menu, Dialog, Icon, Image, Keybind, Custom
};
enum class Align { Stretch, Start, Center, End };
enum class Variant { Default, Primary, Quiet, Danger };
struct LayoutStyle {
    float min_width=0, max_width=0, weight=1, min_height=0;
    float gap=-1, padding=-1, responsive_cell=0;
    float viewport_height=0; // Scroll viewport height (0 = 240 logical pixels).
    Align align=Align::Stretch; // Child position within its horizontal cell.
    Align cross_align=Align::Start; // Vertical position within row/grid.
    Align justify=Align::Start; // Container position of unused row space.
};
struct Widget {
    WidgetKind kind;
    std::string id, label, state, action;
    std::string parent;
    std::vector<std::string> options;
    int minimum=0, maximum=100, step=1;
    float height=0; // 0 = natural size
    unsigned columns=2;
    std::string tooltip;
    std::string visible_key;
    Json visible_value;
    std::string asset; // Icon glyph or developer-supplied local BMP filename.
    LayoutStyle layout;
    Variant variant=Variant::Default;
    bool json_highlight=false;
};
struct Theme {
    unsigned background=0x10141b, surface=0x202834, border=0x394555,
        text=0xeef4fd, muted=0x96a5b9, accent=0x7cebc8, danger=0xf77e8a;
    float radius=8, gap=8, padding=12, motion=0.15f;
    int font=16;
    bool reduced_motion=false;
    float control_height=40, row_height=24, focus_width=2;
    static Theme light();
    static Theme high_contrast();
    static Theme from_json(const Json& value);
    Json to_json() const;
    void validate() const;
};
inline constexpr std::size_t no_widget=static_cast<std::size_t>(-1);
class Canvas;
using CustomPainter=std::function<void(Canvas&,Rect,const State&,const Theme&)>;
struct Placement { std::size_t widget; Rect rect; std::size_t scroll_parent=no_widget; };
struct ScrollRegion {std::size_t widget; Rect viewport; float content_height=0;};
struct WidgetLayout { std::vector<Placement> placements; float height=0; std::vector<ScrollRegion> scroll_regions; };
bool is_container(WidgetKind kind);
bool is_interactive(WidgetKind kind);
bool widget_value_valid(const Widget&,const Json&);
// Stateless layout: returns content coordinates, including offscreen rows.
WidgetLayout layout_widgets(const std::vector<Widget>& widgets,const State& state,
                            Rect viewport,const Theme& theme);
class App {
public:
    explicit App(std::string title);
    App& state(std::string key, Json value);
    App& action(Action action);
    // Register a pure state setter with a typed parameter (default "value").
    App& setter(std::string id,std::string caption,std::string state,Parameter schema,std::string param="value");
    App& widget(Widget widget);
    App& label(std::string id, std::string caption, std::string state = {});
    App& button(std::string id, std::string caption, std::string action);
    App& toggle(std::string id, std::string caption, std::string state, std::string action);
    App& checkbox(std::string id,std::string caption,std::string state,std::string action);
    App& slider(std::string id,std::string caption,std::string state,std::string action,int min=0,int max=100,int step=1);
    App& number(std::string id,std::string caption,std::string state,std::string action,int min=0,int max=100,int step=1);
    App& text(std::string id,std::string caption,std::string state,std::string action,bool multiline=false);
    App& code(std::string id,std::string caption,std::string state,std::string action);
    App& choice(WidgetKind kind,std::string id,std::string caption,std::string state,std::string action,std::vector<std::string> options);
    App& progress(std::string id,std::string caption,std::string state,int min=0,int max=100);
    App& data(WidgetKind kind,std::string id,std::string caption,std::string state);
    App& begin(WidgetKind kind,std::string id,std::string caption={},unsigned columns=2);
    App& begin_if(WidgetKind kind,std::string id,std::string caption,std::string key,Json value,unsigned columns=2);
    App& end();
    App& icon(std::string id,std::string caption,std::string glyph);
    App& image(std::string id,std::string caption,std::string path,float height=160);
    App& custom(std::string id,std::string caption,float height,CustomPainter,std::string state={});
    const CustomPainter* custom_painter(const std::string& id)const;
    App& keybind(std::string id,std::string caption,std::string state,std::string action);
    App& theme(Theme theme);
    App& bind_theme(std::string state,Theme light=Theme::light(),Theme dark=Theme{});
    void update_theme(bool system_dark);
    void reduce_motion(bool enabled);
    App& variant(std::string id,Variant);
    App& layout(std::string id,LayoutStyle style);
    // Host-selected permissions for protocol requests; human interactions use
    // the full local action session, but external effects remain blocked.
    App& agent_actions(Session session);
    void seal();
    Json snapshot() const;
    Json activate(const std::string& id);
    Json input(const std::string& id,Json value,std::uint64_t expected);
    Json request(std::string_view frame);
    bool enabled(const Widget& widget) const;
    const std::vector<Widget>& widgets() const { return widgets_; }
    const Kernel& kernel() const { return kernel_; }
    const std::string& title() const { return title_; }
    const Theme& theme() const { return theme_; }
private:
    const Widget* find(const std::string& id) const;
    std::string title_;
    Kernel kernel_;
    Session session_,agent_;
    std::vector<Widget> widgets_;
    std::map<std::string,std::map<std::string,Parameter>> action_parameters_;
    std::map<std::string,CustomPainter> custom_painters_;
    std::vector<std::string> parents_;
    Theme theme_,light_theme_=Theme::light(),dark_theme_;
    std::string theme_state_;
    bool force_reduced_=false;
    bool sealed_=false, explicit_agent_=false;
};
int run(App& app,int argc,char** argv);
// Host-only hook runs on the UI thread after events; return true to close the window.
int run_until(App& app,int argc,char** argv,const std::function<bool(App&)>& host);
}
