#include "Core/Localization.h"
#include "Core/SessionScope.h"
#include "Core/Log.h"
#include "Core/VirtualFS.h"
#include "Core/Utf8.h"
#include <algorithm>
#include <cctype>
#include <mutex>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace Localization {
namespace {

struct State {
    std::mutex mutex;
    std::vector<std::string> languages;                              // sütun sırası
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> table;   // anahtar → dil → metin
    std::string requested = "auto";
    std::string system;                                              // setSystemLanguage
    std::string active;
    std::uint64_t revision = 1;
};

State& state() {
    static State s;
    return s;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::replace(s.begin(), s.end(), '-', '_');
    return s;
}

std::string trim(const std::string& s) {
    const size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}


// Etkin dili çözer ("auto" → sistem dili; tablolarda yoksa ana dil, ilk dil).
void resolveLocked(State& s) {
    std::string want = s.requested;
    if (want.empty() || want == "auto") want = lower(s.system);   // kilit tutuluyken: alan doğrudan
    auto known = [&](const std::string& code) {
        return std::find(s.languages.begin(), s.languages.end(), code) != s.languages.end();
    };
    std::string resolved = want;
    if (!known(resolved)) {
        const std::string base = resolved.substr(0, resolved.find('_'));
        if (known(base)) resolved = base;
        else if (s.requested == "auto" && !s.languages.empty()) resolved = s.languages.front();
    }
    if (resolved != s.active) {
        s.active = resolved;
        ++s.revision;
    }
}

} // namespace

// RFC 4180: tırnaklı alanlar, "" kaçışı, alan içinde satır sonu, BOM.
std::vector<std::vector<std::string>> parseCsv(const std::string& textIn) {
    if (textIn.find('\0') != std::string::npos || !Utf8::valid(textIn)) return {};
    std::string_view text = textIn;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF)
        text.remove_prefix(3);
    std::vector<std::vector<std::string>> rows;
    std::vector<std::string> row;
    std::string field;
    bool quoted = false, closed = false, any = false;
    // Sadece ayraçlardan oluşan küçük bir dosya milyonlarca std::string
    // ayırmasın. Büyük tablolar translations/ içinde bölünebilir.
    std::size_t fields = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quoted) {
            if (c == '"') {
                if (i + 1 < text.size() && text[i + 1] == '"') { field += '"'; ++i; }
                else { quoted = false; closed = true; }
            } else if (c != '\r' || i + 1 >= text.size() || text[i + 1] != '\n') {
                field += c;   // hücre içindeki CRLF → LF
            }
            continue;
        }
        if (closed && c != ',' && c != '\n' && c != '\r') return {};
        if ((c == ',' || c == '\n' || c == '\r') && ++fields > 1024u * 1024u) return {};
        if (c == '"') {
            if (!field.empty()) return {};
            quoted = true;
            any = true;
        }
        else if (c == ',') { row.push_back(std::move(field)); field.clear(); any = true; closed = false; }
        else if (c == '\n' || c == '\r') {
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
            if (any || !field.empty()) { row.push_back(field); rows.push_back(row); }
            row.clear(); field.clear(); any = false; closed = false;
        } else { field += c; any = true; }
    }
    if (quoted) return {};
    if (any || !field.empty()) { row.push_back(field); rows.push_back(row); }
    return rows;
}

std::string writeCsv(const std::vector<std::vector<std::string>>& rows) {
    std::string out;
    for (const auto& row : rows) {
        for (std::size_t i = 0; i < row.size(); ++i) {
            if (i) out += ',';
            const std::string& cell = row[i];
            if (cell.find_first_of(",\"\n\r") == std::string::npos) {
                out += cell;
                continue;
            }
            out += '"';
            for (const char c : cell) {
                if (c == '"') out += '"';
                out += c;
            }
            out += '"';
        }
        out += '\n';
    }
    return out;
}

std::string languageCode(const std::string& input) {
    const auto code = lower(trim(input));
    if (code.empty() || code == "auto") return {};
    std::size_t part = 0;
    bool first = true;
    for (char c : code) {
        if (c == '_') {
            if (!part) return {};
            part = 0;
            first = false;
            continue;
        }
        if (!(c >= 'a' && c <= 'z') && !(!first && c >= '0' && c <= '9')) return {};
        if (++part > 8) return {};
    }
    return part ? code : std::string{};
}

const char* TableIssue::description() const {
    switch (code) {
        case Header: return "CSV biçimi geçersiz. İlk satırda anahtar ve en az bir dil olmalı.";
        case Language: return "Geçerli bir dil kodu girin (tr, en, pt-BR).";
        case RepeatedLanguage: return "Bu dil için zaten bir sütun var.";
        case MissingKey: return "Çeviri satırına bir anahtar girin.";
        case RepeatedKey: return "Bu anahtar tabloda birden çok kez kullanılmış.";
        case ExtraCell: return "Satırda başlıktan fazla hücre var.";
        case Ok: return "";
    }
    return "";
}

TableIssue checkTable(const std::vector<std::vector<std::string>>& rows) {
    if (rows.empty() || rows.front().size() < 2) return { TableIssue::Header, 1, 1 };
    std::unordered_set<std::string> seen;
    for (std::size_t c = 1; c < rows.front().size(); ++c) {
        const auto code = languageCode(rows.front()[c]);
        if (code.empty()) return { TableIssue::Language, 1, c + 1 };
        if (!seen.insert(code).second) return { TableIssue::RepeatedLanguage, 1, c + 1 };
    }
    seen.clear();
    for (std::size_t r = 1; r < rows.size(); ++r) {
        const auto& row = rows[r];
        if (row.empty()) continue;
        const auto key = trim(row.front());
        if (!key.empty() && key.front() == '#') continue;
        if (row.size() > rows.front().size()) return { TableIssue::ExtraCell, r + 1, rows.front().size() + 1 };
        if (key.empty()) {
            if (std::any_of(row.begin() + 1, row.end(), [](const auto& cell) { return !cell.empty(); }))
                return { TableIssue::MissingKey, r + 1, 1 };
        } else if (!seen.insert(key).second) return { TableIssue::RepeatedKey, r + 1, 1 };
    }
    return {};
}

namespace {
using Rows = std::vector<std::vector<std::string>>;

bool validatedRows(const std::string& text, Rows& rows, std::string* error) {
    if (error) error->clear();
    rows = parseCsv(text);
    const auto issue = checkTable(rows);
    if (issue.code != TableIssue::Ok) {
        if (error) *error = std::to_string(issue.row) + "," + std::to_string(issue.column) + " — " + issue.description();
        return false;
    }
    return true;
}

void appendTable(State& s, const Rows& rows) {
    std::vector<std::string> columns;
    for (size_t c = 1; c < rows.front().size(); ++c) {
        const std::string code = languageCode(rows.front()[c]);
        columns.push_back(code);
        if (!code.empty() && std::find(s.languages.begin(), s.languages.end(), code) == s.languages.end())
            s.languages.push_back(code);
    }
    for (size_t r = 1; r < rows.size(); ++r) {
        if (rows[r].empty()) continue;
        const std::string key = trim(rows[r][0]);
        if (key.empty() || key[0] == '#') continue;   // boş satır, yorum
        auto& entry = s.table[key];
        for (size_t c = 1; c < rows[r].size() && c - 1 < columns.size(); ++c)
            if (!columns[c - 1].empty() && !rows[r][c].empty()) entry[columns[c - 1]] = rows[r][c];
    }
}
} // namespace

bool loadCsvText(const std::string& text, std::string* error) {
    Rows rows;
    if (!validatedRows(text, rows, error)) return false;
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    appendTable(s, rows);
    ++s.revision;
    resolveLocked(s);
    return true;
}

bool reloadCsvFiles(const std::vector<std::string>& files, std::string* error) {
    if (error) error->clear();
    // Yeni tabloları kilit dışında hazırla. Geçici bir yazma hatası veya
    // bozuk bir alt tablo son çalışan çevirileri ortadan kaldırmamalı.
    State next;
    for (const auto& file : files) {
        std::string text, why;
        Rows rows;
        if (!VirtualFS::readFile(file, text) || !validatedRows(text, rows, &why)) {
            if (error) *error = why.empty() ? file : file + " — " + why;
            return false;
        }
        appendTable(next, rows);
    }
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.languages.swap(next.languages);
    s.table.swap(next.table);
    ++s.revision;
    resolveLocked(s);
    return true;
}

bool loadCsv(const std::string& path, std::string* error) {
    std::string text;
    if (!VirtualFS::readFile(path, text)) {
        if (error) *error = "Çeviri tablosu okunamadı: " + path;
        return false;
    }
    std::string why;
    if (!loadCsvText(text, &why)) {
        if (error) *error = path + ": " + why;
        return false;
    }
    return true;
}

int loadProject() {
    std::vector<std::string> files;
    if (VirtualFS::exists("translations.csv")) files.push_back("translations.csv");
    for (const std::string& f : VirtualFS::list("translations", ".csv")) files.push_back(f);
    std::string error;
    if (!reloadCsvFiles(files, &error)) {
        LOG_WARN(error);
        return 0;
    }
    const auto loaded = static_cast<int>(files.size());
    if (loaded > 0) {
        std::string list;
        for (const std::string& code : languages()) list += (list.empty() ? "" : ", ") + code;
        LOG_INFO("Çeviri tabloları: " << loaded << " dosya, diller: " << list);
    }
    return loaded;
}

void clear() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.languages.clear();
    s.table.clear();
    s.active.clear();
    ++s.revision;
    resolveLocked(s);
}

std::vector<std::string> languages() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    return s.languages;
}

void setLanguage(const std::string& code) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.requested = code == "auto" || code.empty() ? std::string("auto") : lower(trim(code));
    resolveLocked(s);
}

SessionScope beginSession() {
    std::string requested;
    {
        State& s = state();
        std::lock_guard<std::mutex> lock(s.mutex);
        requested = s.requested;
    }
    return SessionScope([requested] { setLanguage(requested); });
}

std::string language() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.active.empty()) resolveLocked(s);
    return s.active;
}

std::string systemLanguage() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    return s.system;
}

void setSystemLanguage(const std::string& code) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.system == code) return;
    s.system = code;
    if (s.requested == "auto") { s.active.clear(); ++s.revision; }   // "auto" yeniden çözülsün
}

bool has(const std::string& key) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    return s.table.count(key) != 0;
}

std::string translate(const std::string& key) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.table.empty()) return key;
    const auto it = s.table.find(key);
    if (it == s.table.end()) return key;
    const auto& entry = it->second;
    if (const auto t = entry.find(s.active); t != entry.end()) return t->second;
    const std::string base = s.active.substr(0, s.active.find('_'));
    if (const auto t = entry.find(base); t != entry.end()) return t->second;
    for (const std::string& lang : s.languages)
        if (const auto t = entry.find(lang); t != entry.end()) return t->second;
    return key;
}

std::string format(const std::string& key, const std::vector<std::string>& args) {
    std::string out = translate(key);
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string token = "{" + std::to_string(i) + "}";
        for (size_t pos = out.find(token); pos != std::string::npos;
             pos = out.find(token, pos + args[i].size()))
            out.replace(pos, token.size(), args[i]);
    }
    return out;
}

std::uint64_t revision() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    return s.revision;
}

} // namespace Localization
