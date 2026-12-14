#include "telex.h"

#include <cstdio>
#include <string>

using evkey::TelexEngine;
using evkey::ToneStyle;

static int failures = 0;

static std::string type(TelexEngine& e, const std::string& s) {
    for (char c : s) e.feed(static_cast<unsigned char>(c));
    return e.preedit();
}

static void expect(const std::string& got, const std::string& want, const char* what) {
    if (got != want) {
        std::printf("FAIL %s: got \"%s\" want \"%s\"\n", what, got.c_str(), want.c_str());
        ++failures;
    } else {
        std::printf("ok   %s -> %s\n", what, got.c_str());
    }
}

int main() {
    {
        TelexEngine e;
        expect(type(e, "vieejt"), "việt", "vieejt");
    }
    {
        TelexEngine e;
        expect(type(e, "Vieejt"), "Việt", "Vieejt");
    }
    {
        TelexEngine e;
        expect(type(e, "tieengs"), "tiếng", "tieengs");
    }
    {
        TelexEngine e;
        expect(type(e, "dduwowcj"), "được", "dduwowcj");
    }
    {
        TelexEngine e;
        expect(type(e, "DD"), "Đ", "DD");
    }
    {
        TelexEngine e;
        expect(type(e, "ddi"), "đi", "ddi");
    }
    {
        TelexEngine e;
        expect(type(e, "nguowif"), "người", "nguowif");
    }
    {
        TelexEngine e;
        expect(type(e, "as"), "á", "as");
    }
    {
        TelexEngine e;
        expect(type(e, "ass"), "as", "ass cancels tone");
    }
    {
        TelexEngine e;
        expect(type(e, "asz"), "a", "z removes tone");
    }
    {
        TelexEngine e;
        expect(type(e, "aw"), "ă", "aw");
    }
    {
        TelexEngine e;
        expect(type(e, "uw"), "ư", "uw");
    }
    {
        TelexEngine e;
        expect(type(e, "ow"), "ơ", "ow");
    }
    {
        TelexEngine e;
        expect(type(e, "uow"), "ươ", "uow");
    }
    {
        TelexEngine e;
        expect(type(e, "w"), "ư", "lone w");
    }
    {
        TelexEngine e;
        expect(type(e, "hoaf"), "hòa", "hoaf modern");
    }
    {
        TelexEngine e;
        expect(type(e, "hoafn"), "hoàn", "hoafn moves tone");
    }
    {
        TelexEngine e;
        expect(type(e, "thuys"), "thúy", "thuys modern");
    }
    {
        TelexEngine e(ToneStyle::Old);
        expect(type(e, "hoaf"), "hoà", "hoaf old");
    }
    {
        TelexEngine e;
        expect(type(e, "quas"), "quá", "quas");
    }
    {
        TelexEngine e;
        expect(type(e, "quys"), "quý", "quys");
    }
    {
        TelexEngine e;
        expect(type(e, "gif"), "gì", "gif");
    }
    {
        TelexEngine e;
        expect(type(e, "quyeens"), "quyến", "quyeens");
    }
    {
        TelexEngine e;
        // feed() only takes letters; the IME commits at boundaries.
        expect(type(e, "xin"), "xin", "plain letters compose");
        expect(e.commit_on_boundary(), "xin", "commit plain word");
        expect(e.empty() ? "yes" : "no", "yes", "empty after commit");
    }
    // Backspace edits the composition.
    {
        TelexEngine e;
        type(e, "vieejt");
        e.backspace();
        expect(e.preedit(), "việ", "backspace removes t");
        e.backspace();
        expect(e.preedit(), "viê", "backspace removes j");  // raw "viee"
    }
    // Macros.
    {
        TelexEngine e;
        e.add_macro("dc", "được");
        type(e, "dc");
        expect(e.macro_suggestion(), "được", "macro suggestion");
        expect(e.commit_on_boundary(), "được", "macro commit");
        expect(e.preedit(), "", "reset after commit");
    }
    // Shipped macro file (absolute path from the project dir).
    {
        TelexEngine e;
        const bool loaded = e.load_macros("/home/me1e/Desktop/Project/EVKey/evkmacro.txt");
        if (!loaded) {
            std::printf("FAIL could not load evkmacro.txt\n");
            ++failures;
        } else {
            type(e, "cx");
            expect(e.commit_on_boundary(), "cũng", "file macro cx");
            type(e, "mng");
            expect(e.commit_on_boundary(), "mọi người", "file macro mng");
        }
    }

    // Macro file round-trip: GUI add/delete path, marker line, stale entries cleared.
    {
        const std::string path = "/tmp/evkey_macro_roundtrip.txt";
        const evkey::MacroList in = {{"dc", "được"}, {"mng", "mọi người"}};
        if (!evkey::write_macros(path, in)) {
            std::printf("FAIL write_macros\n");
            ++failures;
        } else {
            const evkey::MacroList out = evkey::read_macros(path);
            expect(out.size() == 2 ? "2" : "bad", "2", "macro file round-trip count");
            TelexEngine e;
            e.add_macro("zz", "stale");
            e.load_macros(path);
            type(e, "zz");
            expect(e.macro_suggestion(), "", "reload clears deleted macro");
            e.reset();
            type(e, "mng");
            expect(e.commit_on_boundary(), "mọi người", "reloaded file macro");
            std::remove(path.c_str());
        }
    }

    // VNI (reference: EVKey with VNI selected and "Bật kiểm tra chính tả" on).
    {
        struct Case {
            const char* keys;
            const char* want;
        };
        static const Case cases[] = {
            // Real words and tone placement (hoá/thuý-style, fixed for VNI).
            {"vie6t1", "viết"}, {"tie6ng1", "tiếng"}, {"tieng61", "tiếng"},
            {"ban6", "bân"}, {"ban8", "băn"}, {"hoan1", "hoán"}, {"hoa1", "hoá"},
            {"hoa2", "hoà"}, {"thuy1", "thuý"}, {"quy1", "quý"}, {"quyt1", "quýt"},
            {"quynh1", "quýnh"}, {"quyen1", "quyén"}, {"uoi1", "uói"},
            {"uya1", "uýa"}, {"uou1", "uóu"}, {"ieu1", "iéu"}, {"ai1", "ái"},
            {"ua1", "úa"}, {"uo1", "úo"},
            {"hie6u3", "hiểu"}, {"ngu7o7i2", "người"}, {"nguye6n4", "nguyễn"},
            {"thuye6t1", "thuyết"}, {"khue6ch1", "khuếch"},
            // Modifiers.
            {"d9", "đ"}, {"d9i", "đi"}, {"dd9", "dđ"}, {"d9d9", "đđ"},
            {"ua7", "ưa"}, {"uu7", "ưu"}, {"u7u1", "ứu"}, {"oi7", "ơi"},
            {"u7o", "ưo"}, {"u7on", "ươn"}, {"u7oi", "ươi"}, {"u7o1", "ứo"},
            {"u7on1", "ướn"}, {"u7o7", "ươ"}, {"uo7", "ươ"}, {"uoi71", "ưới"},
            {"giu7", "giư"}, {"giu74", "giữ"}, {"quo7", "quơ"}, {"quo71", "quớ"},
            {"qo7", "qơ"}, {"o67", "ơ"}, {"o76", "ô"}, {"a68", "ă"},
            // Cancels, tone replacement and the literal-digit latch.
            {"a11", "a1"}, {"a12", "à"}, {"a1n1", "an1"}, {"a1n2", "àn"},
            {"a1b1", "áb1"}, {"a1bc21", "ábc21"}, {"a1152", "a152"},
            {"o77", "o7"}, {"uo77", "uo7"}, {"o7ng7", "ơng7"},
            {"a66", "a6"}, {"d99", "d9"}, {"a10", "a"}, {"a1501", "á"},
            {"a60", "â0"}, {"d90", "đ0"}, {"a01", "a01"}, {"a0a1", "a0a1"},
            {"1a1", "1a1"},
            // Spelling gate.
            {"vni1", "vni1"}, {"bla1", "bla1"}, {"vna6", "vna6"},
            {"test6", "test6"}, {"au7", "au7"}, {"ai6", "ai6"},
            {"ao7", "ao7"}, {"oa7", "oa7"}, {"qua7", "qua7"},
            {"a8ch1", "ăch1"}, {"o7ng1", "ơng1"}, {"a6i1", "âi1"},
            {"dad9", "dad9"}, {"a9d", "a9d"},
        };
        TelexEngine e;
        e.set_method(evkey::InputMethod::Vni);
        for (const Case& tc : cases) {
            e.reset();
            expect(type(e, tc.keys), tc.want, tc.keys);
        }
    }

    if (failures) {
        std::printf("%d FAILURES\n", failures);
        return 1;
    }
    std::printf("all telex tests passed\n");
    return 0;
}
