#pragma once
#include <json/json.h>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace brow {
using Json = ::Json::Value;
using State = std::map<std::string, Json>;
enum class Effect { Read, LocalWrite, External, Irreversible };
struct Error {
    std::string code, field, message;
    bool retryable = false;
    Json detail = Json(::Json::objectValue);
    explicit operator bool() const { return !code.empty(); }
};
struct Node {
    std::string id, role, label, state_key;
    std::vector<std::string> actions;
    bool trusted_value = false; // Domain/user data is untrusted by default.
    std::string parent; // Empty means root.
    bool focusable = false;
    std::string description, visible_key;
    Json visible_value;
    bool modal = false;
};
struct Parameter {
    std::string type;
    int min = 0, max = 0;
    std::size_t max_length = 0;
    std::vector<std::string> choices;
    bool multiline = false;
    int step = 1;
};
struct Action {
    std::string id, label;
    Effect effect = Effect::LocalWrite;
    std::map<std::string, Parameter> parameters;
    // Empty reason means available. The handler only receives a candidate state.
    std::function<std::string(const State&)> disabled_reason;
    std::function<Error(State&, const Json&)> mutate;
};
struct Session {
    std::set<std::string> allowed_actions;
    bool allows(const std::string& action) const;
};
struct Call { std::string action; Json params = Json(::Json::objectValue); };

class Kernel {
public:
    void add_state(std::string id, Json value);
    void add_node(Node node);
    void add_action(Action action);
    void seal();
    std::uint64_t revision() const { return rev_; }
    const State& state() const { return state_; } // Single UI/event thread.
    Json snapshot(const Session& session, const std::string& role = "") const;
    Json diff(std::uint64_t since, const Session& session) const;
    Json invoke(std::uint64_t expected, const Call& call, const Session& session, bool preview = false);
    Json batch(std::uint64_t expected, const std::vector<Call>& calls, const Session& session, bool preview = false);
private:
    State state_;
    std::map<std::string,Node> nodes_;
    std::map<std::string,Action> actions_;
    std::uint64_t rev_ = 0;
    bool sealed_ = false;
    std::deque<std::pair<std::uint64_t,State>> history_;
    Json projection(const State&, const Session&, const std::string& role = "") const;
    Error validate(const Action&, const Json&) const;
    void assert_unsealed() const;
};
Json failure(const Error&, std::uint64_t rev);
std::string effect_name(Effect);
} // namespace brow
