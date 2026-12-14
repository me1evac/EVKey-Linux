#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace evkey {

// Macro abbreviation/expansion pairs, in file order.
using MacroList = std::vector<std::pair<std::string, std::string>>;

// Shared macro-file format (EVKey: abbrev||expansion, CRLF, Unicode marker line).
MacroList read_macros(const std::string& path);
bool write_macros(const std::string& path, const MacroList& macros);

enum class ToneStyle { Modern, Old };
enum class InputMethod { Telex, Vni };

// Telex/VNI input engine. Feed it ASCII keystrokes; it maintains the composed
// Vietnamese word (preedit) until a boundary key commits it.
class TelexEngine {
public:
    explicit TelexEngine(ToneStyle style = ToneStyle::Modern);

    void set_tone_style(ToneStyle style) { style_ = style; }
    ToneStyle tone_style() const { return style_; }
    void set_method(InputMethod method) { method_ = method; }
    InputMethod method() const { return method_; }
    void set_macros_enabled(bool on) { macros_enabled_ = on; }
    bool macros_enabled() const { return macros_enabled_; }

    // Returns true if the character was consumed by the engine.
    bool feed(char32_t ch);

    // Handles backspace: returns true when it edited the composition.
    bool backspace();

    // Current composed text (what the user sees as preedit).
    std::string preedit() const;

    // Commit text when a boundary key (space, punctuation, enter...) is hit.
    // Applies an exact macro match if any, then resets the composition.
    std::string commit_on_boundary();

    // Abandon the composition.
    void reset();

    bool empty() const { return raw_.empty(); }
    const std::string& raw() const { return raw_; }

    // Macro support. Keys/values are UTF-8 (keys are ASCII abbreviations).
    void clear_macros();
    void add_macro(const std::string& abbrev, const std::string& expansion);
    bool load_macros(const std::string& path);
    size_t macro_count() const { return macros_.size(); }

    // Expansion of the macro whose abbreviation exactly matches raw()
    // (case-insensitive). Empty if none.
    std::string macro_suggestion() const;

private:
    struct Unit {
        char32_t base = 0;  // 'a','e','i','o','u','y','d' or any consonant
        int qual = 0;       // 0 none, 1 breve, 2 circumflex, 3 horn, 4 stroke (d)
        int tone = 0;       // 0 none, 1 acute, 2 grave, 3 hook, 4 tilde, 5 dot
        bool upper = false;
    };

    std::vector<Unit> parse(const std::string& raw) const;
    std::vector<Unit> parse_vni(const std::string& raw) const;
    bool spell_ok(const std::vector<Unit>& units) const;
    static std::string compose(const std::vector<Unit>& units);
    int tone_target(const std::vector<Unit>& units) const;
    static bool is_vowel(char32_t c);
    static bool is_tone_key(char32_t c);
    static int tone_of(char32_t c);

    static std::string utf8(char32_t cp);
    static std::string lower_ascii(const std::string& s);

    std::string raw_;
    ToneStyle style_;
    InputMethod method_ = InputMethod::Telex;
    bool macros_enabled_ = true;
    std::unordered_map<std::string, std::string> macros_;
};

}  // namespace evkey
