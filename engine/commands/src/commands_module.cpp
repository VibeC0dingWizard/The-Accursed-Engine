// Made by AI
#include "accursed/commands/commands.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <random>
#include <utility>

#include "accursed/kernel/kernel.hpp"

namespace accursed {

std::string trimmed(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    return first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

std::optional<double> numberIn(const std::string& text) {
    double value = 0;
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (text.empty() || result.ec != std::errc{} || result.ptr != end || !std::isfinite(value)) return std::nullopt;
    return value;
}

std::string textOf(double number) {
    std::array<char, 64> text{};
    const double rounded = std::round(number * 1000) / 1000;
    const auto result = std::to_chars(text.data(), text.data() + text.size(), rounded == 0 ? 0.0 : rounded);
    return {text.data(), result.ptr};
}

std::pair<std::string, std::string> firstWord(const std::string& text) {
    const std::string whole = trimmed(text);
    const auto space = whole.find_first_of(" \t");
    return space == std::string::npos ? std::pair{whole, std::string()} : std::pair{whole.substr(0, space), trimmed(whole.substr(space))};
}

namespace {

constexpr int deepest = 32; // commands that do other commands, inside each other

std::string small(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return text;
}

// One step of a line, and everything after it.
struct Step {
    std::string now, later;
};
Step splitStep(const std::string& line) {
    const auto end = line.find(';');
    return end == std::string::npos ? Step{trimmed(line), ""} : Step{trimmed(line.substr(0, end)), trimmed(line.substr(end + 1))};
}

class CommandsModule final : public Module, public Commands {
public:
    ModuleInfo info() const override { return {"AI_accursed-commands", {0, 1}, {{"commands", {1, 2}}}, {}}; }

    void start(Kernel& kernel) override {
        messages_ = &kernel.messages();
        add({"by chance", "by chance <command> | <command>: does one of these. Leave room between two | for a chance of nothing", [this](const std::string& rest, const Doer& doer) {
            const auto all = choices(rest);
            const std::string& one = all[std::uniform_int_distribution<std::size_t>(0, all.size() - 1)(chance_)];
            if (!one.empty()) (void)run(one, doer);
        }, [this](const std::string& rest) {
            for (const auto& one : choices(rest)) {
                if (!one.empty()) check(one);
            }
        }});
        // Another number each time it is read, for a chance that a value says.
        addReader([this](const std::string& name, const Doer&) { return name == "dice" ? std::optional(std::to_string(std::uniform_int_distribution<int>(1, 100)(chance_))) : std::nullopt; });
        kernel.provide<Commands>(*this);
    }

    void update(double seconds) override {
        for (auto& one : waiting_) one.left -= seconds;
        // One at a time, because a line may start or forget others.
        for (;;) {
            const auto ready = std::find_if(waiting_.begin(), waiting_.end(), [](const Waiting& one) { return one.left <= 0; });
            if (ready == waiting_.end()) return;
            const Waiting now = std::move(*ready);
            waiting_.erase(ready);
            (void)run(now.line, now.doer);
        }
    }

    void stop() noexcept override {
        waiting_.clear();
        readers_.clear();
        commands_.clear();
        messages_ = nullptr;
    }

    void add(Command command) override {
        command.name = small(command.name);
        if (command.name.empty() || !command.run) throw CommandError("A command needs a name and something to do");
        const std::string name = command.name;
        commands_[name] = std::move(command);
    }
    const std::map<std::string, Command>& all() const override { return commands_; }

    void check(const std::string& line) const override {
        std::string left = trimmed(line);
        if (left.empty()) throw CommandError("There is no command here");
        while (!left.empty()) {
            if (const auto condition = ifAt(left)) {
                (void)comparisons(condition->first);
                left = condition->second;
                if (left.empty()) throw CommandError("There is nothing to do after 'if " + condition->first + ":'");
                continue;
            }
            const Step step = splitStep(left);
            left = step.later;
            if (step.now.empty() || waitIn(step.now)) continue;
            const auto [command, rest] = find(step.now);
            if (command->check) command->check(rest);
        }
    }

    bool run(const std::string& line, const Doer& doer) override {
        if (deep_ >= deepest) return fail(line, "Commands keep doing each other without an end");
        ++deep_;
        const bool done = steps(line, doer);
        --deep_;
        return done;
    }

    void forget(const std::string& scene) override {
        std::erase_if(waiting_, [&](const Waiting& one) { return scene.empty() || one.doer.scene == scene; });
    }

    void addReader(Reader reader) override { readers_.push_back(std::move(reader)); }
    std::optional<std::string> read(const std::string& name, const Doer& doer) const override {
        for (auto reader = readers_.rbegin(); reader != readers_.rend(); ++reader) {
            if (auto value = (*reader)(name, doer)) return value;
        }
        return std::nullopt;
    }

    struct Comparison {
        std::string left, sign, right;
    };
    bool isSo(const std::string& condition, const Doer& doer) const override {
        // One of the parts between 'or' is enough.
        const auto all = comparisons(condition);
        return std::any_of(all.begin(), all.end(), [&](const auto& part) { return allSo(part, doer); });
    }
    bool allSo(const std::vector<Comparison>& part, const Doer& doer) const {
        for (const auto& one : part) {
            const std::string a = meaning(one.left, doer), b = meaning(one.right, doer);
            const auto x = numberIn(a), y = numberIn(b);
            bool so = false;
            if (x && y) {
                so = one.sign == "=" ? *x == *y : one.sign == "!=" ? *x != *y : one.sign == ">=" ? *x >= *y : one.sign == "<=" ? *x <= *y : one.sign == ">" ? *x > *y : *x < *y;
            } else {
                if (one.sign != "=" && one.sign != "!=") throw CommandError("'" + one.left + " " + one.sign + " " + one.right + "' needs two numbers");
                so = (small(a) == small(b)) == (one.sign == "=");
            }
            if (!so) return false;
        }
        return true;
    }

    std::string fill(const std::string& text, const Doer& doer) const override {
        std::string filled;
        for (std::size_t at = 0; at < text.size();) {
            const auto open = text.find('{', at), close = open == std::string::npos ? open : text.find('}', open);
            if (close == std::string::npos) return filled + text.substr(at);
            const std::string name = trimmed(text.substr(open + 1, close - open - 1));
            filled += text.substr(at, open - at) + read(name, doer).value_or("{" + name + "}");
            at = close + 1;
        }
        return filled;
    }

private:
    mutable std::mt19937 chance_{std::random_device{}()};
    struct Waiting {
        double left = 0;
        std::string line;
        Doer doer;
    };

    // "give 1 gem | | say Nothing" is three of them.
    static std::vector<std::string> choices(const std::string& text) {
        std::vector<std::string> all;
        for (std::size_t from = 0;;) {
            const auto to = text.find('|', from);
            all.push_back(trimmed(text.substr(from, to == std::string::npos ? to : to - from)));
            if (to == std::string::npos) return all;
            from = to + 1;
        }
    }

    // The condition and the rest of "if coins >= 3: disappear".
    static std::optional<std::pair<std::string, std::string>> ifAt(const std::string& line) {
        if (!small(line).starts_with("if ")) return std::nullopt;
        const auto colon = line.find(':');
        if (colon == std::string::npos) throw CommandError("'if' needs a : before what to do, such as 'if coins >= 3: disappear'");
        return std::pair{trimmed(line.substr(3, colon - 3)), trimmed(line.substr(colon + 1))};
    }

    static std::optional<double> waitIn(const std::string& step) {
        const auto [word, rest] = firstWord(step);
        if (small(word) != "wait") return std::nullopt;
        const auto seconds = numberIn(rest);
        if (!seconds || *seconds < 0 || *seconds > 86400) throw CommandError("'wait' needs a number of seconds, such as 'wait 2'");
        return seconds;
    }

    // "a = 1 and b = 2 or c = 3" is two parts, the first with two comparisons.
    static std::vector<std::vector<Comparison>> comparisons(const std::string& condition) {
        std::vector<std::vector<Comparison>> all;
        for (std::size_t from = 0;;) {
            const auto to = small(condition).find(" or ", from);
            all.push_back(togetherIn(condition.substr(from, to == std::string::npos ? to : to - from)));
            if (to == std::string::npos) return all;
            from = to + 4;
        }
    }
    static std::vector<Comparison> togetherIn(const std::string& condition) {
        std::vector<Comparison> all;
        for (std::string left = condition; !left.empty();) {
            const auto more = small(left).find(" and ");
            const std::string one = trimmed(left.substr(0, more));
            left = more == std::string::npos ? "" : left.substr(more + 5);
            const auto at = one.find_first_of("<>=!");
            std::string sign = at == std::string::npos ? "" : one.substr(at, at + 1 < one.size() && one[at + 1] == '=' ? 2 : 1);
            if (sign == "==") sign = "=";
            const Comparison made{trimmed(one.substr(0, at)), sign, at == std::string::npos ? "" : trimmed(one.substr(one.find_first_not_of("<>=!", at) == std::string::npos ? one.size() : one.find_first_not_of("<>=!", at)))};
            if (made.left.empty() || made.right.empty() || sign.empty() || sign == "!") throw CommandError("'" + condition + "' should compare something, such as 'coins >= 3'");
            all.push_back(made);
        }
        if (all.empty()) throw CommandError("'if' needs something to compare, such as 'if coins >= 3: disappear'");
        return all;
    }

    [[nodiscard]] std::string meaning(const std::string& word, const Doer& doer) const { return read(word, doer).value_or(word); }

    // The command with the longest name that the text starts with.
    [[nodiscard]] std::pair<const Command*, std::string> find(const std::string& text) const {
        const std::string low = small(text);
        const Command* best = nullptr;
        for (const auto& [name, command] : commands_) {
            const bool fits = low.starts_with(name) && (low.size() == name.size() || low[name.size()] == ' ' || low[name.size()] == '\t');
            if (fits && (!best || name.size() > best->name.size())) best = &command;
        }
        if (best) return {best, trimmed(text.substr(best->name.size()))};
        std::string names;
        for (const auto& [name, command] : commands_) names += (names.empty() ? "" : ", ") + name;
        throw CommandError("There is no command '" + text + "'. The choices are: " + names);
    }

    bool steps(const std::string& line, const Doer& doer) {
        std::string left = trimmed(line), now = left;
        try {
            while (!left.empty()) {
                now = left;
                if (const auto condition = ifAt(left)) {
                    if (!isSo(condition->first, doer)) return true;
                    left = condition->second;
                    continue;
                }
                const Step step = splitStep(left);
                now = step.now;
                left = step.later;
                if (now.empty()) continue;
                if (const auto seconds = waitIn(now)) {
                    if (!left.empty()) waiting_.push_back({*seconds, left, doer});
                    return true;
                }
                const auto [command, rest] = find(now);
                const auto run = command->run; // a copy, because a command may add others
                run(rest, doer);
                if (messages_) messages_->publish(CommandDone{now});
            }
        } catch (const std::exception& error) {
            return fail(now, error.what());
        }
        return true;
    }

    bool fail(const std::string& text, const std::string& problem) {
        if (messages_) messages_->publish(CommandFailed{text, problem});
        return false;
    }

    std::map<std::string, Command> commands_;
    std::vector<Reader> readers_;
    std::vector<Waiting> waiting_;
    MessageBus* messages_ = nullptr;
    int deep_ = 0;
};

} // namespace

std::unique_ptr<Module> makeCommands() { return std::make_unique<CommandsModule>(); }

} // namespace accursed
