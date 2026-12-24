// Offline generator for the embedded Russian word list (res/ru_words.txt).
//
// Sources (pinned):
//   LibreOffice/dictionaries, ru_RU/ru_RU.dic + ru_RU.aff
//     commit 79195b017e6d70151337856c59e7d13d311d6630 (2026-12-25)
//     Copyright (c) 1997-2008, Alexander I. Lebedev (BSD-like, see
//     res/licenses/LibreOffice-ru_RU-BSD.txt)
//   hermitdave/FrequencyWords, content/2018/ru/ru_full.txt
//     commit 525f9b560de45753a5ea01069454e72e9aa541c6 (2026-12-25)
//     Frequency data CC BY-SA 4.0 (see
//     res/licenses/FrequencyWords-CC-BY-SA-4.0.txt)
//
// Usage:
//   ru_dict_gen <ru_RU.dic> <ru_RU.aff> <ru_full.txt> <out.txt> [minFreq=120]
//
// The generated file is a sorted, unique list of lowercase Russian word forms
// (only а-я and ё, length 2..32, one per line, UTF-8). A word form is kept
// only if the morphological dictionary generates it and it occurs in the
// frequency list with a count >= minFreq.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

struct Rule {
    std::wstring strip;
    std::wstring add;
    std::wstring cond;
};

struct RuleSet {
    bool crossProduct = true;
    std::vector<Rule> rules;
};

std::string readFile(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) {
        std::cerr << "cannot open " << path << "\n";
        std::exit(2);
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

std::wstring utf8ToWide(const std::string& s) {
    std::wstring out;
    out.reserve(s.size());
    size_t i = 0;
    if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF &&
        static_cast<unsigned char>(s[1]) == 0xBB &&
        static_cast<unsigned char>(s[2]) == 0xBF)
        i = 3;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = 0;
        size_t extra = 0;
        if (c < 0x80) { cp = c; extra = 0; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
        else { ++i; continue; }
        if (i + extra >= s.size()) { ++i; continue; }
        bool ok = true;
        for (size_t k = 1; k <= extra; ++k) {
            unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc & 0xC0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (!ok) { ++i; continue; }
        i += extra + 1;
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) continue;
        if (cp <= 0xFFFF) {
            out.push_back(static_cast<wchar_t>(cp));
        } else {
            cp -= 0x10000;
            out.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
            out.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
        }
    }
    return out;
}

std::string wideToUtf8(const std::wstring& s) {
    std::string out;
    out.reserve(s.size() * 2);
    for (size_t i = 0; i < s.size(); ++i) {
        uint32_t cp = static_cast<uint16_t>(s[i]);
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.size()) {
            uint32_t lo = static_cast<uint16_t>(s[i + 1]);
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                ++i;
            }
        }
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

wchar_t toLowerRu(wchar_t c) {
    if (c >= L'А' && c <= L'Я') return c + 0x20;
    if (c == L'Ё') return L'ё';
    if (c >= L'A' && c <= L'Z') return c + 0x20;
    return c;
}

std::wstring toLower(const std::wstring& s) {
    std::wstring r = s;
    for (auto& c : r) c = toLowerRu(c);
    return r;
}

std::vector<std::wstring> splitWs(const std::wstring& line) {
    std::vector<std::wstring> out;
    std::wstring cur;
    for (wchar_t c : line) {
        if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n') {
            if (!cur.empty()) { out.push_back(cur); cur.clear(); }
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

struct CharClass {
    bool any = false;
    bool negated = false;
    std::wstring chars;
    std::vector<std::pair<wchar_t, wchar_t>> ranges;
    bool matches(wchar_t c) const {
        bool hit = any;
        if (!hit) {
            for (wchar_t x : chars) if (x == c) { hit = true; break; }
        }
        if (!hit) {
            for (const auto& r : ranges)
                if (c >= r.first && c <= r.second) { hit = true; break; }
        }
        return negated ? !hit : hit;
    }
};

// Parses a Hunspell condition (a sequence of literal chars, '.', or
// [...] character classes with optional ^ negation and a-z ranges).
std::vector<CharClass> parseCondition(const std::wstring& cond) {
    std::vector<CharClass> out;
    for (size_t i = 0; i < cond.size(); ++i) {
        wchar_t c = cond[i];
        CharClass cc;
        if (c == L'.') {
            cc.any = true;
        } else if (c == L'[') {
            ++i;
            if (i < cond.size() && cond[i] == L'^') { cc.negated = true; ++i; }
            while (i < cond.size() && cond[i] != L']') {
                wchar_t a = cond[i];
                if (i + 2 < cond.size() && cond[i + 1] == L'-' && cond[i + 2] != L']') {
                    cc.ranges.emplace_back(a, cond[i + 2]);
                    i += 3;
                } else {
                    cc.chars.push_back(a);
                    ++i;
                }
            }
        } else {
            cc.chars.push_back(c);
        }
        out.push_back(cc);
    }
    return out;
}

bool matchSuffix(const std::vector<CharClass>& pattern, const std::wstring& word) {
    if (pattern.size() > word.size()) return false;
    size_t off = word.size() - pattern.size();
    for (size_t i = 0; i < pattern.size(); ++i)
        if (!pattern[i].matches(word[off + i])) return false;
    return true;
}

bool matchPrefix(const std::vector<CharClass>& pattern, const std::wstring& word) {
    if (pattern.size() > word.size()) return false;
    for (size_t i = 0; i < pattern.size(); ++i)
        if (!pattern[i].matches(word[i])) return false;
    return true;
}

bool isRussianWord(const std::wstring& w) {
    if (w.size() < 2 || w.size() > 32) return false;
    for (wchar_t c : w) {
        if (!((c >= L'а' && c <= L'я') || c == L'ё')) return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::cerr << "usage: ru_dict_gen <ru_RU.dic> <ru_RU.aff> <freq.txt> "
                     "<out.txt> [minFreq=120]\n";
        return 2;
    }
    const std::string dicPath = argv[1];
    const std::string affPath = argv[2];
    const std::string freqPath = argv[3];
    const std::string outPath = argv[4];
    const long long minFreq = (argc >= 6) ? std::atoll(argv[5]) : 120;

    // --- parse .aff ---
    std::unordered_map<wchar_t, RuleSet> suffixRules;
    std::unordered_map<wchar_t, RuleSet> prefixRules;
    {
        std::istringstream iss(readFile(affPath));
        std::string line;
        while (std::getline(iss, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::wstring wline = utf8ToWide(line);
            auto p = splitWs(wline);
            if (p.empty()) continue;
            if (p[0] != L"SFX" && p[0] != L"PFX") {
                // Other directives (SET, TRY, REP, ...) are not needed for
                // form generation; skip silently.
                continue;
            }
            bool isSfx = (p[0] == L"SFX");
            auto& table = isSfx ? suffixRules : prefixRules;
            if (p.size() == 4) {
                wchar_t flag = p[1][0];
                RuleSet& rs = table[flag];
                rs.crossProduct = (p[2] == L"Y");
                continue;
            }
            if (p.size() >= 5) {
                wchar_t flag = p[1][0];
                RuleSet& rs = table[flag];
                Rule r;
                r.strip = (p[2] == L"-" || p[2] == L"0") ? L"" : p[2];
                r.add = (p[3] == L"0") ? L"" : p[3];
                r.cond = p[4];
                rs.rules.push_back(std::move(r));
            }
        }
    }

    // Precompile conditions.
    struct CompiledRule {
        std::wstring strip;
        std::wstring add;
        std::vector<CharClass> cond;
    };
    std::unordered_map<wchar_t, std::vector<CompiledRule>> sfx;
    std::unordered_map<wchar_t, std::vector<CompiledRule>> pfx;
    for (const auto& [flag, rs] : suffixRules) {
        auto& vec = sfx[flag];
        for (const auto& r : rs.rules)
            vec.push_back({r.strip, r.add, parseCondition(r.cond)});
    }
    for (const auto& [flag, rs] : prefixRules) {
        auto& vec = pfx[flag];
        for (const auto& r : rs.rules)
            vec.push_back({r.strip, r.add, parseCondition(r.cond)});
    }

    // --- parse .dic and generate all forms ---
    std::unordered_set<std::wstring> forms;
    forms.reserve(2000000);
    {
        std::istringstream iss(readFile(dicPath));
        std::string line;
        bool first = true;
        while (std::getline(iss, line)) {
            if (line.empty()) continue;
            if (first) { first = false; continue; } // first line is count
            // Cut morphological comments after a tab/space if any.
            size_t cut = line.find_first_of("\t ");
            std::string core = (cut == std::string::npos) ? line : line.substr(0, cut);
            if (!core.empty() && core[0] == '\xEF' && core.size() >= 3 &&
                static_cast<unsigned char>(core[1]) == 0xBB &&
                static_cast<unsigned char>(core[2]) == 0xBF)
                core.erase(0, 3);
            std::wstring w;
            std::wstring flags;
            size_t slash = core.find('/');
            if (slash == std::string::npos) {
                w = toLower(utf8ToWide(core));
            } else {
                w = toLower(utf8ToWide(core.substr(0, slash)));
                flags = utf8ToWide(core.substr(slash + 1));
            }
            if (w.empty()) continue;
            forms.insert(w);

            // Collect suffix/prefix rules and apply them. In this dictionary
            // only suffix flags are used; generic prefix support remains for
            // completeness.
            for (wchar_t flag : flags) {
                auto sit = sfx.find(flag);
                if (sit == sfx.end()) continue;
                for (const auto& r : sit->second) {
                    if (!r.strip.empty()) {
                        if (w.size() < r.strip.size() ||
                            w.compare(w.size() - r.strip.size(), r.strip.size(), r.strip) != 0)
                            continue;
                    }
                    if (!matchSuffix(r.cond, w)) continue;
                    std::wstring stem = r.strip.empty() ? w : w.substr(0, w.size() - r.strip.size());
                    forms.insert(stem + r.add);
                }
                auto pit = pfx.find(flag);
                if (pit == pfx.end()) continue;
                for (const auto& r : pit->second) {
                    if (!r.strip.empty()) {
                        if (w.size() < r.strip.size() || w.compare(0, r.strip.size(), r.strip) != 0)
                            continue;
                    }
                    if (!matchPrefix(r.cond, w)) continue;
                    std::wstring stem = r.strip.empty() ? w : w.substr(r.strip.size());
                    forms.insert(r.add + stem);
                }
            }
        }
    }

    // Filter to valid Russian words.
    std::unordered_set<std::wstring> valid;
    valid.reserve(forms.size());
    for (const auto& w : forms)
        if (isRussianWord(w)) valid.insert(w);
    std::cerr << "generated forms: " << forms.size()
              << ", valid Russian forms: " << valid.size() << "\n";

    // --- frequency list ---
    std::unordered_map<std::wstring, long long> freq;
    {
        std::istringstream iss(readFile(freqPath));
        std::string line;
        while (std::getline(iss, line)) {
            if (line.empty()) continue;
            size_t sp = line.find_first_of(" \t\r\n");
            if (sp == std::string::npos) continue;
            std::wstring w = toLower(utf8ToWide(line.substr(0, sp)));
            size_t p = line.find_first_not_of(" \t", sp);
            if (p == std::string::npos) continue;
            long long cnt = std::atoll(line.c_str() + p);
            if (cnt > 0) freq[w] = cnt;
        }
    }

    std::vector<std::wstring> out;
    for (const auto& w : valid) {
        auto it = freq.find(w);
        if (it != freq.end() && it->second >= minFreq) out.push_back(w);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());

    std::ofstream ofs(outPath, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        std::cerr << "cannot write " << outPath << "\n";
        return 2;
    }
    for (const auto& w : out) {
        std::string u = wideToUtf8(w);
        ofs.write(u.data(), static_cast<std::streamsize>(u.size()));
        ofs.put('\n');
    }
    std::cerr << "written words: " << out.size() << " (minFreq=" << minFreq << ")\n";
    return 0;
}

