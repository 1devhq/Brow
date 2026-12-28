#pragma once
#include "brow/core.hpp"
#include <string>
#include <string_view>
#include <vector>
namespace brow {
enum class WidgetKind { Label, Button, Toggle };
struct Widget {
    WidgetKind kind;
    std::string id, label, state, action;
};
// Single-threaded application builder. Register state/actions before seal/run.
class App {
public:
    explicit App(std::string title);
    App& state(std::string key, Json value);
    App& action(Action action);
    App& label(std::string id, std::string caption, std::string state = {});
    App& button(std::string id, std::string caption, std::string action);
    // Toggle action must accept a boolean parameter named "enabled".
    App& toggle(std::string id, std::string caption, std::string state, std::string action);
    void seal();
    Json snapshot() const;
    Json activate(const std::string& id);
    Json request(std::string_view frame);
    const std::vector<Widget>& widgets() const { return widgets_; }
    const Kernel& kernel() const { return kernel_; }
    const std::string& title() const { return title_; }
private:
    App& add(Widget widget);
    std::string title_;
    Kernel kernel_;
    Session session_;
    std::vector<Widget> widgets_;
    bool sealed_ = false;
};
// Native GUI or software screenshot. Returns process exit status.
int run(App& app, int argc, char** argv);
}
