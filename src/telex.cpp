#include "telex.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <unordered_set>

namespace evkey {

namespace {

// Lowercase accented vowels. Dimensions: [base][quality][tone].
// base: 0=a 1=e 2=i 3=o 4=u 5=y
// quality: 0=none 1=breve 2=circumflex 3=horn
// tone: 0=none 1=acute 2=grave 3=hook 4=tilde 5=dot
const char* const kLower[6][4][6] = {
    {{"a", "á", "à", "ả", "ã", "ạ"},
     {"ă", "ắ", "ằ", "ẳ", "ẵ", "ặ"},
     {"â", "ấ", "ầ", "ẩ", "ẫ", "ậ"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
    {{"e", "é", "è", "ẻ", "ẽ", "ẹ"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {"ê", "ế", "ề", "ể", "ễ", "ệ"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
    {{"i", "í", "ì", "ỉ", "ĩ", "ị"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
    {{"o", "ó", "ò", "ỏ", "õ", "ọ"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {"ô", "ố", "ồ", "ổ", "ỗ", "ộ"},
     {"ơ", "ớ", "ờ", "ở", "ỡ", "ợ"}},
    {{"u", "ú", "ù", "ủ", "ũ", "ụ"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {"ư", "ứ", "ừ", "ử", "ữ", "ự"}},
    {{"y", "ý", "ỳ", "ỷ", "ỹ", "ỵ"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
};

const char* const kUpper[6][4][6] = {
    {{"A", "Á", "À", "Ả", "Ã", "Ạ"},
     {"Ă", "Ắ", "Ằ", "Ẳ", "Ẵ", "Ặ"},
     {"Â", "Ấ", "Ầ", "Ẩ", "Ẫ", "Ậ"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
    {{"E", "É", "È", "Ẻ", "Ẽ", "Ẹ"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {"Ê", "Ế", "Ề", "Ể", "Ễ", "Ệ"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
    {{"I", "Í", "Ì", "Ỉ", "Ĩ", "Ị"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
    {{"O", "Ó", "Ò", "Ỏ", "Õ", "Ọ"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {"Ô", "Ố", "Ồ", "Ổ", "Ỗ", "Ộ"},
     {"Ơ", "Ớ", "Ờ", "Ở", "Ỡ", "Ợ"}},
    {{"U", "Ú", "Ù", "Ủ", "Ũ", "Ụ"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {"Ư", "Ứ", "Ừ", "Ử", "Ữ", "Ự"}},
    {{"Y", "Ý", "Ỳ", "Ỷ", "Ỹ", "Ỵ"},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
};

int vowel_index(char32_t c) {
    switch (c) {
        case 'a': return 0;
        case 'e': return 1;
        case 'i': return 2;
        case 'o': return 3;
        case 'u': return 4;
        case 'y': return 5;
        default: return -1;
    }
}

bool is_digit_char(char32_t c) {
    return c >= '0' && c <= '9';
}

// VNI's "Bật kiểm tra chính tả": conservative onset/rime tables measured from
// EVKey. Rimes are spellings with the tone removed (ă, ơ, ... included) and
// cover the plain sequences EVKey also accepts (editing "ieu1" -> "iéu").
bool valid_onset(const std::string& o) {
    static const std::unordered_set<std::string> kOnsets = {
        "", "b", "c", "ch", "d", "g", "gh", "gi", "h", "k", "kh", "l", "m",
        "n", "ng", "ngh", "nh", "p", "ph", "q", "r", "s", "t", "th", "tr",
        "v", "x"};
    return kOnsets.count(o) != 0;
}

bool valid_rime(const std::string& r) {
    // shortcut: EVKey's tone-dependent y-rime quirks (e.g. byt2 stays literal
    // while byt1 -> být) are not reproduced; nonsense words only.
    static const std::unordered_set<std::string> kRimes = {
        "a", "e", "i", "o", "u", "y",
        "ac", "ach", "am", "an", "ang", "anh", "ap", "at",
        "ec", "ech", "em", "en", "eng", "ep", "et",
        "ich", "im", "in", "inh", "ip", "it",
        "oc", "om", "on", "ong", "op", "ot",
        "uc", "um", "un", "ung", "up", "ut",
        "ai", "ao", "au", "ay", "eo", "eu", "ia", "ie", "iu", "oa", "oă", "oe", "oi",
        "ua", "ue", "ui", "uo", "uy", "uu", "ye", "ieo", "ieu", "yeu", "uya",
        "uye", "oai", "oao", "oay", "oeo", "uoi", "uou",
        // Modified vowels and their rimes.
        "ă", "â", "ê", "ô", "ơ", "ư", "uô", "uơ", "uâ", "uê", "uây", "uôi", "ươi", "ươu", "ưa",
        "ưi", "ưu", "ưo", "iê", "iêu", "yê", "uyê", "uyu", "ơi", "ôi", "âu", "ây", "êu",
        "ăc", "ăm", "ăn", "ăng", "ăp", "ăt",
        "âc", "âm", "ân", "âng", "âp", "ât",
        "êc", "êch", "êm", "ên", "ênh", "êp", "êt",
        "iêc", "iêm", "iên", "iêng", "iêp", "iêt",
        "iec", "iem", "ien", "ieng", "iep", "iet",
        "ôc", "ôm", "ôn", "ông", "ôp", "ôt",
        "ơm", "ơn", "ơp", "ơt",
        "uâc", "uân", "uâng", "uât",
        "uêch", "uênh", "uêt", "uen",
        "uoc", "uom", "uon", "uong", "uot",
        "uôc", "uôm", "uôn", "uông", "uôt",
        "ưc", "ưm", "ưn", "ưng", "ưt",
        "ươ", "ươc", "ươm", "ươn", "ương", "ươp", "ươt", "ươi", "ươu",
        "uyn", "uynh", "uych", "uyt", "uyen", "uyet",
        "yen", "yet", "uyên", "uyêt",
        "oac", "oach", "oam", "oan", "oang", "oanh", "oap", "oat",
        "oăc", "oăm", "oăn", "oăng", "oăp", "oăt",
        "oen", "oet",
        // "qu" strips its u; y-codas are valid only after qu (quýnh, quyết).
        "yt",
        "yêm", "yên", "yêu", "yêt",
    };
    return kRimes.count(r) != 0;
}

}  // namespace

TelexEngine::TelexEngine(ToneStyle style) : style_(style) {}

bool TelexEngine::is_vowel(char32_t c) {
    return vowel_index(c) >= 0;
}

bool TelexEngine::is_tone_key(char32_t c) {
    return c == 's' || c == 'f' || c == 'r' || c == 'x' || c == 'j';
}

int TelexEngine::tone_of(char32_t c) {
    switch (c) {
        case 's': return 1;
        case 'f': return 2;
        case 'r': return 3;
        case 'x': return 4;
        case 'j': return 5;
        default: return 0;
    }
}

std::string TelexEngine::utf8(char32_t cp) {
    std::string out;
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
    return out;
}

std::string TelexEngine::lower_ascii(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

// Chooses which vowel unit carries the tone mark.
int TelexEngine::tone_target(const std::vector<Unit>& units) const {
    std::vector<int> vi;
    vi.reserve(units.size());
    for (int i = 0; i < static_cast<int>(units.size()); ++i) {
        if (is_vowel(units[i].base)) vi.push_back(i);
    }
    if (vi.empty()) return -1;

    // "qu" and "gi" onsets: the leading u/i is not the tone-bearing vowel
    // once another vowel follows.
    if (vi.size() >= 2 && vi[0] == 1 && units[0].base == 'q' && units[1].base == 'u') {
        vi.erase(vi.begin());
    } else if (vi.size() >= 2 && vi[0] == 1 && units[0].base == 'g' && units[1].base == 'i') {
        vi.erase(vi.begin());
    }
    if (vi.empty()) return -1;

    // A vowel with a quality mark takes the tone (ươ -> ơ, iê -> ê, ...).
    int qualified = -1;
    for (int idx : vi) {
        if (units[idx].qual != 0) qualified = idx;
    }
    if (qualified >= 0) return qualified;

    if (vi.size() == 1) return vi[0];
    if (vi.size() >= 3) return vi[1];

    // Two plain vowels.
    const bool final_consonant = vi[1] < static_cast<int>(units.size()) - 1;
    if (final_consonant) return vi[1];

    const char32_t v0 = units[vi[0]].base;
    const char32_t v1 = units[vi[1]].base;
    const bool open_special = (v0 == 'o' && v1 == 'a') || (v0 == 'o' && v1 == 'e') ||
                              (v0 == 'u' && v1 == 'y');
    // VNI always uses EVKey's VNI placement (hoá, thuý = our "Old").
    const ToneStyle style = (method_ == InputMethod::Vni) ? ToneStyle::Old : style_;
    if (open_special) return style == ToneStyle::Modern ? vi[0] : vi[1];
    return vi[0];
}

std::vector<TelexEngine::Unit> TelexEngine::parse(const std::string& raw) const {
    if (method_ == InputMethod::Vni) return parse_vni(raw);

    std::vector<Unit> units;
    units.reserve(raw.size());

    auto has_vowel_unit = [&]() {
        for (const Unit& u : units) {
            if (is_vowel(u.base)) return true;
        }
        return false;
    };
    auto has_tone = [&]() {
        for (const Unit& u : units) {
            if (u.tone != 0) return true;
        }
        return false;
    };

    for (char ch : raw) {
        const char32_t c = static_cast<unsigned char>(ch);
        const bool is_up = (c >= 'A' && c <= 'Z');
        const char32_t lower = is_up ? (c - 'A' + 'a') : c;
        {

            // Tone key.
            if (is_tone_key(lower) && has_vowel_unit()) {
                const int target = tone_target(units);
                if (target >= 0) {
                    if (units[target].tone == tone_of(lower)) {
                        units[target].tone = 0;  // same tone again: cancel
                        units.push_back(Unit{lower, 0, 0, is_up});
                    } else {
                        units[target].tone = tone_of(lower);
                    }
                    continue;
                }
            }

            // z removes a tone.
            if (lower == 'z' && has_tone()) {
                for (Unit& u : units) u.tone = 0;
                continue;
            }

            // w: vowel modifiers.
            if (lower == 'w') {
                if (!units.empty()) {
                    Unit& last = units.back();
                    const bool prev_u =
                        units.size() >= 2 && units[units.size() - 2].base == 'u' &&
                        (units[units.size() - 2].qual == 0 || units[units.size() - 2].qual == 3);
                    // uo + w -> ươ
                    if (last.base == 'o' && last.qual == 0 && prev_u) {
                        units[units.size() - 2].qual = 3;
                        last.qual = 3;
                        continue;
                    }
                    // cancel a previous horn/breve
                    if ((last.base == 'o' && last.qual == 3) || (last.base == 'u' && last.qual == 3)) {
                        last.qual = 0;
                        units.push_back(Unit{'w', 0, 0, is_up});
                        continue;
                    }
                    if (last.base == 'a' && last.qual == 1) {
                        last.qual = 0;
                        units.push_back(Unit{'w', 0, 0, is_up});
                        continue;
                    }
                    if (last.base == 'a' && last.qual == 0) {
                        last.qual = 1;
                        continue;
                    }
                    if (last.base == 'o' && last.qual == 0) {
                        last.qual = 3;
                        continue;
                    }
                    if (last.base == 'u' && last.qual == 0) {
                        last.qual = 3;
                        continue;
                    }
                    units.push_back(Unit{'w', 0, 0, is_up});
                    continue;
                }
                // w alone: ư
                units.push_back(Unit{'u', 3, 0, is_up});
                continue;
            }

            // Doubled letters: aa -> â, ee -> ê, oo -> ô, dd -> đ.
            if (!units.empty() && units.back().base == lower &&
                (lower == 'a' || lower == 'e' || lower == 'o' || lower == 'd')) {
                Unit& last = units.back();
                if (last.qual == 0) {
                    last.qual = (lower == 'd') ? 4 : 2;
                } else {
                    last.qual = 0;
                    units.push_back(Unit{lower, 0, 0, is_up});
                }
                continue;
            }

            units.push_back(Unit{lower, 0, 0, is_up});
        }
    }

    // Re-place the tone for the final syllable shape. Typing "hoafn" applies
    // the tone while the word looks open ("hòa"); adding the final n must move
    // it to the second vowel ("hoàn").
    int tone = 0;
    for (const Unit& u : units) {
        if (u.tone != 0) {
            tone = u.tone;
            break;
        }
    }
    if (tone != 0) {
        for (Unit& u : units) u.tone = 0;
        const int target = tone_target(units);
        if (target >= 0) units[target].tone = tone;
    }
    return units;
}

// EVKey's spelling gate: the word (tone removed) must split into a known
// onset and rime of real Vietnamese syllables.
bool TelexEngine::spell_ok(const std::vector<Unit>& units) const {
    std::string onset, rime;
    bool in_rime = false;
    for (const Unit& u : units) {
        std::string ch;
        const int vi = vowel_index(u.base);
        if (vi >= 0 && u.qual >= 0 && u.qual <= 3) {
            const char* s = kLower[vi][u.qual][0];
            ch = s ? s : utf8(u.base);
        } else if (u.qual == 4 && u.base == 'd') {
            ch = "d";
        } else {
            ch = utf8(u.base);
        }
        if (!in_rime && !is_vowel(u.base)) {
            onset += ch;
        } else {
            in_rime = true;
            rime += ch;
        }
    }
    if (rime.empty()) return false;
    // "qu": the u after q belongs to the onset. These y-rimes are valid only
    // in this position (quýnh, quyết; EVKey keeps bynh/byn literal).
    if (onset == "q" && rime[0] == 'u') {
        static const std::unordered_set<std::string> kQuY = {"yn", "ynh", "yen", "yet"};
        const std::string rest = rime.substr(1);
        return valid_rime(rest) || kQuY.count(rest) != 0;
    }
    if (valid_onset(onset) && valid_rime(rime)) return true;
    // "gi" is an onset in gia but g + i in gì.
    if (onset == "g" && rime.size() > 1 && rime[0] == 'i')
        return valid_onset("gi") && valid_rime(rime.substr(1));
    return false;
}

// VNI digits: 1-5 tone, 6 â/ê/ô, 7 ơ/ư, 8 ă, 9 đ, 0 remove tone.
// VNI has no backspace-style undo: a digit that cannot apply is emitted
// literally, and every later digit is literal too (EVKey's latch).
std::vector<TelexEngine::Unit> TelexEngine::parse_vni(const std::string& raw) const {
    std::vector<Unit> units;
    units.reserve(raw.size());
    bool latch = false;

    auto has_vowel = [&]() {
        for (const Unit& u : units) {
            if (is_vowel(u.base)) return true;
        }
        return false;
    };
    auto has_tone = [&]() {
        for (const Unit& u : units) {
            if (u.tone != 0) return true;
        }
        return false;
    };
    auto last_vowel = [&]() {
        for (int i = static_cast<int>(units.size()) - 1; i >= 0; --i) {
            if (is_vowel(units[i].base)) return i;
        }
        return -1;
    };
    // qu/gi onset vowels do not count as vowels of the syllable.
    auto eff_vowels = [&]() {
        std::vector<int> vi;
        for (int i = 0; i < static_cast<int>(units.size()); ++i) {
            if (is_vowel(units[i].base)) vi.push_back(i);
        }
        if (vi.size() >= 2 && units[0].base == 'q' && units[1].base == 'u') vi.erase(vi.begin());
        else if (vi.size() >= 2 && units[0].base == 'g' && units[1].base == 'i') vi.erase(vi.begin());
        return vi;
    };
    auto push_digit = [&](int d) {
        units.push_back(Unit{static_cast<char32_t>('0' + d), 0, 0, false});
        latch = true;
    };

    for (size_t pos = 0; pos < raw.size(); ++pos) {
        const char32_t c = static_cast<unsigned char>(raw[pos]);
        const bool is_up = (c >= 'A' && c <= 'Z');
        const char32_t lower = is_up ? (c - 'A' + 'a') : c;

        if (!is_digit_char(lower)) {
            const bool horned_u = !units.empty() && units.back().base == 'u' && units.back().qual == 3;
            units.push_back(Unit{lower, 0, 0, is_up});
            // EVKey repairs "ưo" to "ươ" once a letter follows: u7on -> ươn,
            // but u7o stays ưo and u7o1 tones the ư (ứo).
            if (lower == 'o' && horned_u && pos + 1 < raw.size() &&
                std::isalpha(static_cast<unsigned char>(raw[pos + 1])))
                units.back().qual = 3;
            continue;
        }
        if (latch) {
            push_digit(static_cast<int>(lower - '0'));
            continue;
        }

        const int d = static_cast<int>(lower - '0');
        switch (d) {
            case 1:
            case 2:
            case 3:
            case 4:
            case 5: {
                if (!has_vowel() || !spell_ok(units)) {
                    push_digit(d);
                    break;
                }
                const int t = tone_target(units);
                if (t < 0) {
                    push_digit(d);
                } else if (units[t].tone == d) {
                    units[t].tone = 0;
                    push_digit(d);
                } else {
                    units[t].tone = d;
                }
                break;
            }
            case 6: {
                if (!has_vowel() || !spell_ok(units)) {
                    push_digit(6);
                    break;
                }
                const int t = last_vowel();
                if (t < 0 || (units[t].base != 'a' && units[t].base != 'e' && units[t].base != 'o')) {
                    push_digit(6);
                    break;
                }
                if (units[t].qual == 2) {
                    if (t == static_cast<int>(units.size()) - 1) units[t].qual = 0;
                    push_digit(6);
                } else {
                    units[t].qual = 2;
                }
                break;
            }
            case 7: {
                if (!has_vowel() || !spell_ok(units)) {
                    push_digit(7);
                    break;
                }
                const std::vector<int> vi = eff_vowels();
                if (vi.empty()) {
                    push_digit(7);
                    break;
                }
                const int f = vi[0];
                const int last = static_cast<int>(units.size()) - 1;
                if (units[f].base == 'u') {
                    if (units[f].qual == 0) {
                        units[f].qual = 3;
                        // uo -> ươ (uo7, uoi7).
                        if (f + 1 <= last && units[f + 1].base == 'o') units[f + 1].qual = 3;
                    } else if (units[f].qual == 3 && f + 1 <= last && units[f + 1].base == 'o' &&
                               units[f + 1].qual == 0) {
                        units[f + 1].qual = 3;  // u7o7 -> ươ
                    } else if (units[f].qual == 3) {
                        // Same digit again: clear a word-final horn, else literal.
                        const bool o_after = f + 1 <= last && units[f + 1].base == 'o';
                        const int t = o_after ? f + 1 : f;
                        if (t == last) {
                            units[f].qual = 0;
                            if (t != f) units[t].qual = 0;
                        }
                        push_digit(7);
                    } else {
                        push_digit(7);
                    }
                } else if (units[f].base == 'o') {
                    int next_vowel = -1;
                    for (int i = f + 1; i <= last; ++i) {
                        if (is_vowel(units[i].base)) {
                            next_vowel = i;
                            break;
                        }
                    }
                    if (units[f].qual != 3 && (next_vowel < 0 || units[next_vowel].base == 'i')) {
                        units[f].qual = 3;
                    } else {
                        if (units[f].qual == 3 && f == last) units[f].qual = 0;
                        push_digit(7);
                    }
                } else {
                    push_digit(7);
                }
                break;
            }
            case 8: {
                if (!has_vowel() || !spell_ok(units)) {
                    push_digit(8);
                    break;
                }
                const int t = last_vowel();
                if (t < 0 || units[t].base != 'a') {
                    push_digit(8);
                    break;
                }
                if (units[t].qual == 1) {
                    if (t == static_cast<int>(units.size()) - 1) units[t].qual = 0;
                    push_digit(8);
                } else {
                    units[t].qual = 1;
                }
                break;
            }
            case 9: {
                if (has_vowel() && !spell_ok(units)) {
                    push_digit(9);
                    break;
                }
                int t = -1;
                for (int i = static_cast<int>(units.size()) - 1; i >= 0; --i) {
                    if (units[i].base == 'd') {
                        t = i;
                        break;
                    }
                }
                if (t < 0) {
                    push_digit(9);
                } else if (units[t].qual == 4) {
                    if (t == static_cast<int>(units.size()) - 1) units[t].qual = 0;
                    push_digit(9);
                } else {
                    units[t].qual = 4;
                }
                break;
            }
            case 0: {
                if (has_tone()) {
                    for (Unit& u : units) u.tone = 0;
                } else {
                    push_digit(0);
                }
                break;
            }
        }
    }

    // Same final re-placement as Telex, but only for words that are still
    // valid: EVKey leaves "ái" in place when "aia" is garbage (ai1a2).
    int tone = 0;
    for (const Unit& u : units) {
        if (u.tone != 0) {
            tone = u.tone;
            break;
        }
    }
    if (tone != 0 && spell_ok(units)) {
        for (Unit& u : units) u.tone = 0;
        const int target = tone_target(units);
        if (target >= 0) units[target].tone = tone;
    }
    return units;
}

std::string TelexEngine::compose(const std::vector<Unit>& units) {
    std::string out;
    for (const Unit& u : units) {
        if (u.qual == 4 && u.base == 'd') {
            out += u.upper ? "Đ" : "đ";
            continue;
        }
        const int vi = vowel_index(u.base);
        if (vi >= 0 && u.qual >= 0 && u.qual <= 3 && u.tone >= 0 && u.tone <= 5) {
            const char* s = (u.upper ? kUpper : kLower)[vi][u.qual][u.tone];
            if (s) {
                out += s;
                continue;
            }
        }
        out += utf8(u.upper ? (u.base >= 'a' && u.base <= 'z' ? u.base - 'a' + 'A' : u.base) : u.base);
    }
    return out;
}

bool TelexEngine::feed(char32_t ch) {
    if (ch > 0x7F) return false;  // non-ASCII: let the caller forward it
    const char c = static_cast<char>(ch);
    const bool alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    const bool digit = c >= '0' && c <= '9';
    if (!alpha && !(digit && method_ == InputMethod::Vni)) return false;
    raw_.push_back(c);
    return true;
}

bool TelexEngine::backspace() {
    if (raw_.empty()) return false;
    raw_.pop_back();
    return true;
}

std::string TelexEngine::preedit() const {
    if (raw_.empty()) return {};
    return compose(parse(raw_));
}

std::string TelexEngine::commit_on_boundary() {
    std::string result;
    const std::string key = lower_ascii(raw_);
    auto it = macros_.find(key);
    if (macros_enabled_ && it != macros_.end()) {
        result = it->second;
    } else {
        result = preedit();
    }
    reset();
    return result;
}

void TelexEngine::reset() {
    raw_.clear();
}

void TelexEngine::clear_macros() {
    macros_.clear();
}

void TelexEngine::add_macro(const std::string& abbrev, const std::string& expansion) {
    if (abbrev.empty()) return;
    macros_[lower_ascii(abbrev)] = expansion;
}

MacroList read_macros(const std::string& path) {
    MacroList out;
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) return out;

    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

    // Strip UTF-8 BOM.
    if (content.size() >= 3 && static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB && static_cast<unsigned char>(content[2]) == 0xBF) {
        content.erase(0, 3);
    }
    // Also accept UTF-16LE BOM (EVKey's shipped file saves as UTF-16LE on Windows).
    if (content.size() >= 2 && static_cast<unsigned char>(content[0]) == 0xFF &&
        static_cast<unsigned char>(content[1]) == 0xFE) {
        std::string conv;
        auto utf8_of = [](uint32_t cp) {
            std::string out;
            if (cp < 0x80) {
                out += static_cast<char>(cp);
            } else if (cp < 0x800) {
                out += static_cast<char>(0xC0 | (cp >> 6));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            } else if (cp < 0x10000) {
                out += static_cast<char>(0xE0 | (cp >> 12));
                out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            } else {
                out += static_cast<char>(0xF0 | (cp >> 18));
                out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
                out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            }
            return out;
        };
        for (size_t i = 2; i + 1 < content.size(); i += 2) {
            const unsigned char lo = static_cast<unsigned char>(content[i]);
            const unsigned char hi = static_cast<unsigned char>(content[i + 1]);
            uint32_t cp = lo | (hi << 8);
            conv += utf8_of(cp);
        }
        content.swap(conv);
    }

    size_t start = 0;
    while (start <= content.size()) {
        size_t end = content.find('\n', start);
        if (end == std::string::npos) end = content.size();
        std::string line = content.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();

        // Marker line and comments.
        const bool marker = !line.empty() && (line[0] == '#' || line[0] == '<' || line[0] == '\x03');
        const size_t sep = line.find("||");
        if (!marker && sep != std::string::npos && sep > 0) {
            std::string abbrev = line.substr(0, sep);
            std::string expansion = line.substr(sep + 2);
            if (!expansion.empty() && expansion.front() == '\x03') expansion.erase(0, 1);
            if (!expansion.empty() && expansion.back() == '\x03') expansion.pop_back();
            if (!expansion.empty()) out.emplace_back(std::move(abbrev), std::move(expansion));
        }
        if (end == content.size()) break;
        start = end + 1;
    }
    return out;
}

bool write_macros(const std::string& path, const MacroList& macros) {
    // EVKey's Unicode marker line tells EVKey the file is UTF-8; keep it intact.
    static const char kMarker[] =
        "\xEF\xBB\xBF\x03<<\xC4\x90\xC3\xA2y l\xC3\xA0 d\xC3\xB2ng l\xC3\xA0m d\xE1\xBA\xA5u "
        "Unicode, kh\xC3\xB4ng \xC4\x91\xC6\xB0\xE1\xBB\xA3c s\xE1\xBB\xAD""a ho\xE1\xBA\xB7c "
        "xo\xC3\xA1 d\xC3\xB2ng n\xC3\xA0y>>\x03\r\n";

    const std::string tmp = path + ".tmp";
    {
        std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) return false;
        file << kMarker;
        for (const auto& [abbrev, expansion] : macros) file << abbrev << "||" << expansion << "\r\n";
        if (!file) return false;
    }
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

bool TelexEngine::load_macros(const std::string& path) {
    std::ifstream probe(path, std::ios::binary);
    if (!probe.is_open()) return false;
    probe.close();
    const MacroList macros = read_macros(path);
    clear_macros();  // a deleted/replaced macro must not survive a reload
    for (const auto& [abbrev, expansion] : macros) add_macro(abbrev, expansion);
    return true;
}

std::string TelexEngine::macro_suggestion() const {
    if (raw_.empty()) return {};
    auto it = macros_.find(lower_ascii(raw_));
    if (it == macros_.end()) return {};
    return it->second;
}

}  // namespace evkey
