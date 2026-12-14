#pragma once

// TwinPort translations, shared by the plugin and the launcher. Each text has a stable key and its English
// wording in the code (tr("menu.camera", "Camera & markers")), so English is always there as the fallback.
// Other languages live in lang/<code>.ini at the package root: UTF-8 "key = value" lines that anyone can edit.
// tools/i18n-check.py extracts lang/en.ini from the sources and lists what each language is missing.

#include <cctype>
#include <cstddef>
#include <initializer_list>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace twinport_i18n {

struct Language {
    const char* code;
    const char* name;  // in the language itself, UTF-8
};
inline constexpr Language kLanguages[] = {
    {"en", "English"},           {"fr", "Fran\xC3\xA7" "ais"},
    {"es", "Espa\xC3\xB1ol"},    {"de", "Deutsch"},
    {"it", "Italiano"},          {"pt-BR", "Portugu\xC3\xAAs (Brasil)"},
    {"ru", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9"},
    {"zh-CN", "\xE7\xAE\x80\xE4\xBD\x93\xE4\xB8\xAD\xE6\x96\x87"},
};

// A locale tag ("fr-FR", "pt_BR", "zh-Hans-CN", "es-MX") to a supported code, or "" when none fits.
// Traditional Chinese gets "" (English) rather than the simplified script.
inline std::string match_locale(std::string tag) {
    for (char& ch : tag) ch = ch == '_' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    while (!tag.empty() && std::isspace(static_cast<unsigned char>(tag.back()))) tag.pop_back();
    while (!tag.empty() && std::isspace(static_cast<unsigned char>(tag.front()))) tag.erase(0, 1);
    const std::string primary = tag.substr(0, tag.find('-'));
    if (primary == "zh") {
        const bool traditional = tag.find("hant") != std::string::npos || tag.find("-tw") != std::string::npos ||
                                 tag.find("-hk") != std::string::npos || tag.find("-mo") != std::string::npos;
        return traditional ? "" : "zh-CN";
    }
    if (primary == "pt") return "pt-BR";
    for (const auto& language : kLanguages) {
        if (primary == language.code) return primary;
    }
    return "";
}

// The language to show. choice: the content of language.txt ("auto", "" or a code). gameTag: the language the game
// was started with (LARP_GAME_LANGUAGE), when set. systemTag: the Windows locale. English when nothing fits.
inline std::string resolve(const std::string& choice, const std::string& gameTag, const std::string& systemTag) {
    if (const auto chosen = match_locale(choice); !chosen.empty()) return chosen;
    if (const auto game = match_locale(gameTag); !game.empty()) return game;
    if (const auto system = match_locale(systemTag); !system.empty()) return system;
    return "en";
}

// "key = value" per line; '#' starts a comment line; \n, \t and \\ escapes in values; a UTF-8 BOM is skipped.
inline std::map<std::string, std::string> parse(const std::string& text) {
    std::map<std::string, std::string> out;
    std::size_t pos = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    const auto trim = [](std::string s) {
        const char* space = " \t\r";
        const auto first = s.find_first_not_of(space);
        if (first == std::string::npos) return std::string{};
        return s.substr(first, s.find_last_not_of(space) - first + 1);
    };
    while (pos < text.size()) {
        auto end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        const std::string line = trim(text.substr(pos, end - pos));
        pos = end + 1;
        const auto eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq));
        std::string raw = trim(line.substr(eq + 1));
        if (raw.size() >= 2 && raw.front() == '"' && raw.back() == '"') raw = raw.substr(1, raw.size() - 2);  // keeps edge spaces
        std::string value;
        for (std::size_t i = 0; i < raw.size(); ++i) {
            if (raw[i] == '\\' && i + 1 < raw.size()) {
                const char next = raw[++i];
                value += next == 'n' ? '\n' : next == 't' ? '\t' : next;
            } else {
                value += raw[i];
            }
        }
        if (!key.empty() && !value.empty()) out[key] = value;
    }
    return out;
}

// "{0} is far away: {1}" with its arguments; a placeholder without an argument stays as written.
inline std::string format(const std::string& text, const std::vector<std::string>& args) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '{' && i + 2 < text.size() && std::isdigit(static_cast<unsigned char>(text[i + 1])) &&
            text[i + 2] == '}') {
            const std::size_t n = static_cast<std::size_t>(text[i + 1] - '0');
            if (n < args.size()) {
                out += args[n];
                i += 2;
                continue;
            }
        }
        out += text[i];
    }
    return out;
}
inline std::string format(const std::string& text, std::initializer_list<std::string> args) {
    return format(text, std::vector<std::string>(args));
}

class Catalog {
public:
    // code: a supported code; text: the content of its .ini file ("" for English or a missing file).
    void load(const std::string& code, const std::string& text) {
        code_ = code.empty() ? "en" : code;
        table_ = code_ == "en" ? std::map<std::string, std::string>{} : parse(text);
        missing_.clear();
        reported_.clear();
        ++generation_;
    }
    const std::string& code() const { return code_; }
    int generation() const { return generation_; }  // changes on every load, so views know to rebuild
    std::size_t size() const { return table_.size(); }

    std::string get(const char* key, const char* english) {
        const auto found = table_.find(key);
        if (found != table_.end()) return found->second;
        if (code_ != "en" && !reported_.count(key)) missing_.insert(key);
        return english;
    }
    // Keys looked up and not found since the last call, each reported once, for a log line.
    std::set<std::string> take_missing() {
        std::set<std::string> out;
        out.swap(missing_);
        for (const auto& key : out) reported_.insert(key);
        return out;
    }

private:
    std::string code_ = "en";
    int generation_ = 0;
    std::map<std::string, std::string> table_;
    std::set<std::string> missing_, reported_;
};

// The plugin's catalog. Used from the script thread only (menu, HUD, notifications).
inline Catalog& catalog() {
    static Catalog instance;
    return instance;
}
inline std::string tr(const char* key, const char* english) { return catalog().get(key, english); }
inline std::string trf(const char* key, const char* english, std::initializer_list<std::string> args) {
    return format(tr(key, english), args);
}

}  // namespace twinport_i18n
