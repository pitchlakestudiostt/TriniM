#include "manifest.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace trinim::server {

namespace {

std::string read_all(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open " + p.string());
    std::string out((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    // Normalise line endings.
    out.erase(std::remove(out.begin(), out.end(), '\r'), out.end());
    return out;
}

std::string strip_comments(const std::string& src) {
    // Drop `-- ... \n` line comments. We don't handle `--[[ ... ]]` yet; add if needed.
    static const std::regex line_comment("--[^\\n]*");
    return std::regex_replace(src, line_comment, "");
}

std::string parse_quoted(const std::string& s) {
    // Returns the contents of the first '...' or "..." literal in s.
    std::string::size_type q1 = s.find_first_of("\"'");
    if (q1 == std::string::npos) return "";
    const char quote = s[q1];
    std::string::size_type q2 = s.find(quote, q1 + 1);
    if (q2 == std::string::npos) return "";
    return s.substr(q1 + 1, q2 - q1 - 1);
}

std::vector<std::string> parse_table(const std::string& s) {
    // Parse `{ 'a', 'b' }` into its string entries.
    std::vector<std::string> out;
    const auto brace = s.find('{');
    if (brace == std::string::npos) return out;
    const auto close = s.find('}', brace);
    if (close == std::string::npos) return out;
    const std::string body = s.substr(brace + 1, close - brace - 1);
    // Extract each quoted literal.
    static const std::regex lit("[\"']([^\"']*)[\"']");
    for (auto it = std::sregex_iterator(body.begin(), body.end(), lit); it != std::sregex_iterator(); ++it) {
        out.push_back((*it)[1].str());
    }
    return out;
}

bool starts_with_word(const std::string& line, const std::string& word) {
    if (line.size() <= word.size()) return false;
    if (line.compare(0, word.size(), word) != 0) return false;
    const char next = line[word.size()];
    return next == ' ' || next == '\t' || next == '(' || next == '\'' || next == '"' || next == '{';
}

void set_str(const std::string& line, const char* key, std::string& out) {
    if (starts_with_word(line, key)) out = parse_quoted(line);
}

void push_table_or_str(const std::string& line, const char* table_key, const char* singular_key, std::vector<std::string>& out) {
    if (starts_with_word(line, table_key)) {
        for (auto& e : parse_table(line)) out.push_back(std::move(e));
    } else if (starts_with_word(line, singular_key)) {
        auto s = parse_quoted(line);
        if (!s.empty()) out.push_back(std::move(s));
    }
}

void apply_line(ResourceFxManifest& m, const std::string& line) {
    set_str(line, "fx_version",   m.fx_version);
    set_str(line, "version",      m.version);
    set_str(line, "author",       m.author);
    set_str(line, "description",  m.description);
    set_str(line, "repository",   m.repository);
    set_str(line, "ui_page",      m.ui_page);
    set_str(line, "trinim_config", m.config_file);

    if (starts_with_word(line, "games")) {
        for (auto& e : parse_table(line)) m.games.push_back(std::move(e));
    }

    push_table_or_str(line, "client_scripts", "client_script", m.client_scripts);
    push_table_or_str(line, "server_scripts", "server_script", m.server_scripts);
    push_table_or_str(line, "shared_scripts", "shared_script", m.shared_scripts);

    if (starts_with_word(line, "files")) {
        for (auto& e : parse_table(line)) m.files.push_back(std::move(e));
    }

    if (starts_with_word(line, "nui_callback_strict_mode")) {
        const auto v = parse_quoted(line);
        m.nui_callback_strict_mode = (v == "true" || v == "yes" || v == "1" || v == "on");
    }

    if (starts_with_word(line, "trinim_permission")) {
        auto p = parse_quoted(line);
        if (!p.empty()) m.permissions.push_back(std::move(p));
    }
}

}  // namespace

ResourceFxManifest load_fxmanifest(const fs::path& folder) {
    ResourceFxManifest m;
    m.path = folder;
    m.id   = folder.filename().string();

    const fs::path f = folder / "fxmanifest.lua";
    if (!fs::exists(f)) {
        // Older manifests used __resource.lua — same DSL.
        const fs::path alt = folder / "__resource.lua";
        if (fs::exists(alt)) {
            const auto text = strip_comments(read_all(alt));
            std::stringstream ss(text);
            std::string line;
            while (std::getline(ss, line)) apply_line(m, line);
            return m;
        }
        throw std::runtime_error("no fxmanifest.lua in " + folder.string());
    }

    const auto text = strip_comments(read_all(f));
    std::stringstream ss(text);
    std::string line;
    while (std::getline(ss, line)) apply_line(m, line);
    return m;
}

}  // namespace trinim::server
