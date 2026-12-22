// Styles: what is in one, what strangers may write into the text of one, and the presets in settings.json.
#include "widgets/style.h"

#include <algorithm>
#include <string>
#include <vector>

#include "check.h"
#include "core/utf8.h"
#include "every_widget.h"
#include "panel_bench.h"
#include "widgets/presets.h"

using namespace soundhud;
using namespace soundhud::widgets;

namespace {

struct Styles : PanelWorld, EveryWidget {
    Styles() : EveryWidget(services) {}

    const WidgetType& Type(const wchar_t* id) const { return *types.Find(id); }
    std::optional<WidgetStyle> Read(const std::wstring& text) const { return ReadStyleText(text, types); }
    // The text with something else in place of a part of it, which has to be there.
    static std::wstring With(std::wstring text, const std::wstring& part, const std::wstring& other) {
        const size_t at = text.find(part);
        CHECK(at != text.npos);
        return at == text.npos ? text : text.replace(at, part.size(), other);
    }
};

json::Value Json(const char* text) { return *json::Parse(text); }
std::string Line(const json::Value& v) { return json::DumpLine(v); }

constexpr WidgetLook kHides{.hideOverFullScreen = true, .hideFromCapture = true};
constexpr WidgetLook kLook{.opacity = 0.42f, .background = Backing::Light, .corners = 24, .hideOverFullScreen = true, .hideFromCapture = true};

}  // namespace

TEST(StyleOfEveryTypeComesBackFromItsText) {
    Styles s;
    CHECK(s.types.All().size() == 8);
    for (const auto& type : s.types.All()) {
        for (const WidgetLook& look : {WidgetLook{}, kLook}) {
            const WidgetStyle style = StyleOf(*type, look, json::Value::Object());
            const std::wstring text = StyleText(style);
            CHECK(text.starts_with(L"soundhud-widget:{\"format\":1,\"type\":\"" + type->Info().id + L"\""));
            CHECK(text.find_first_of(L"\r\n") == text.npos && text.size() < 1024);
            const auto back = s.Read(text);
            CHECK(back && *back == style);
            // When a widget hides is no part of it: whoever puts it on has that as it was.
            CHECK(back->look == (WidgetLook{.opacity = look.opacity, .background = look.background, .corners = look.corners}));
            CHECK(text.find(L"hide") == text.npos && InStyle(*back, kHides) == (WidgetLook{look.opacity, look.background, look.corners, true, true}));
            CHECK(style.settings.Members().size() + type->NotStyle().size() == type->Complete(json::Value::Object()).Members().size());
            CHECK(Line(InStyle(*type, *back, json::Value::Object())) == Line(type->Complete(json::Value::Object())));
        }
    }
    const json::Value ring = Json(R"({ "style": "ring", "bars": 64, "axis": "linear", "smoothing": 0.25, "mirrored": true, "colour": "green", "gradient": "amber" })");
    const auto back = s.Read(StyleText(StyleOf(s.Type(L"spectrum"), kLook, ring)));
    CHECK(back.has_value());
    for (const auto& [key, value] : ring.Members()) CHECK(Line(back->settings[key]) == Line(value));
    // As somebody has selected it in a chat, with what is round it.
    CHECK(s.Read(L"\r\n  " + StyleText(*back) + L" \xA0\r\n") == back);
}

// What a widget shows is for its user alone: it is in no style, and no style changes it.
TEST(StyleNeverSaysOrChangesWhatIsShown) {
    Styles s;
    for (const auto& type : s.types.All()) {
        json::Value own = type->Complete(json::Value::Object());
        for (const std::wstring& key : type->NotStyle()) CHECK(own.Find(key));  // there is no such thing to forget
        own.Set(L"program", L"C:\\Secret\\game.exe");
        own.Set(L"programName", L"Secret");
        own.Set(L"comment", L"Secret");  // that this SoundHUD does not know
        own = type->Complete(own);
        const std::wstring text = StyleText(StyleOf(*type, {}, own));
        CHECK(text.find(L"Secret") == text.npos && text.find(L"program") == text.npos);
        CHECK(text == StyleText(StyleOf(*type, {}, json::Value::Object())));
    }
    for (const wchar_t* id : {L"waveform", L"spectrum", L"scope", L"meter"}) {
        const WidgetType& type = s.Type(id);
        const std::wstring plain = StyleText(StyleOf(type, {}, json::Value::Object()));
        CHECK(plain.find(L"microphone") == plain.npos);
        // Somebody has written a source into it all the same.
        const auto sly = s.Read(Styles::With(plain, L"\"settings\":{", L"\"settings\":{\"microphone\":true,\"program\":\"x.exe\",\"programName\":\"X\","));
        CHECK(sly && StyleText(*sly) == plain);
        // Nor does one that was made past the reading.
        WidgetStyle made = StyleOf(type, {}, json::Value::Object());
        made.settings.Set(L"microphone", true);
        for (const char* mine : {"{}", R"({ "program": "a.exe", "programName": "A" })", R"({ "microphone": true })"}) {
            const json::Value before = type.Complete(Json(mine));
            for (const WidgetStyle& style : {*sly, made}) {
                const json::Value after = InStyle(type, style, before);
                for (const wchar_t* key : {L"program", L"programName", L"microphone"}) CHECK(Line(after[key]) == Line(before[key]));
            }
        }
    }
}

// Whether a widget fades away is as its user has set it, whatever look is put on. SoundHUD 0.1.0 wrote it into its styles.
TEST(StyleLeavesTheFadingAsItIs) {
    Styles s;
    for (const wchar_t* id : {L"waveform", L"spectrum", L"scope", L"meter", L"media"}) {
        const WidgetType& type = s.Type(id);
        const std::wstring plain = StyleText(StyleOf(type, {}, json::Value::Object()));
        CHECK(plain.find(L"fade") == plain.npos);
        for (const bool wish : {true, false}) {
            json::Value own = type.Complete(json::Value::Object());
            own.Set(L"fade", wish);
            CHECK(StyleText(StyleOf(type, {}, own)) == plain);
            const auto old = s.Read(Styles::With(plain, L"\"settings\":{", wish ? L"\"settings\":{\"fade\":false," : L"\"settings\":{\"fade\":true,"));
            CHECK(old && StyleText(*old) == plain && InStyle(type, *old, own)[L"fade"].AsBool(!wish) == wish);
            for (const WidgetStyle& ready : ReadyMade(type)) CHECK(InStyle(type, ready, own)[L"fade"].AsBool(!wish) == wish);
        }
    }
}

// A background has a name. In SoundHUD 0.1.0 there was one, or none, and what was written then still looks as it did.
TEST(StyleHasTheBackgroundThatIsWritten) {
    Styles s;
    const auto read = [&](const WidgetType& type, const std::wstring& written) {
        const std::wstring plain = StyleText(StyleOf(type, {}, json::Value::Object()));
        const auto style = s.Read(Styles::With(plain, L"\"background\":\"none\"", written));
        CHECK(style.has_value());
        return style ? *style : WidgetStyle{};
    };
    for (const auto& type : s.types.All()) {
        for (const Backing backing : kBackings) {
            const WidgetStyle style = read(*type, std::wstring(L"\"background\":\"") + IdOf(backing) + L"\"");
            CHECK(style.look.background == (backing == Backing::Cover && !type->Info().covers ? Backing::Dark : backing));
            CHECK(style == StyleOf(*type, {.background = backing}, json::Value::Object()) && s.Read(StyleText(style)) == style);
        }
        CHECK(read(*type, L"\"background\":true").look.background == Backing::Dark && read(*type, L"\"background\":false").look.background == Backing::None);
        CHECK(read(*type, L"\"back\":true").look.background == Backing::None);
        for (const wchar_t* odd : {L"null", L"0", L"1", L"\"\"", L"\"true\"", L"\"Dark\"", L"\"dark \"", L"\"blur\"", L"[\"dark\"]", L"{\"dark\":true}"})
            CHECK(read(*type, std::wstring(L"\"background\":") + odd).look.background == Backing::None);
    }
}

// Somebody has written into it that the widget is to hide, or is not to.
TEST(StyleNeverChangesWhenAWidgetHides) {
    Styles s;
    for (const auto& type : s.types.All()) {
        const std::wstring plain = StyleText(StyleOf(*type, {.opacity = 0.5f}, json::Value::Object()));
        for (const wchar_t* value : {L"true", L"false", L"7", L"{}"}) {
            const auto sly = s.Read(Styles::With(plain, L"\"look\":{", std::wstring(L"\"look\":{\"hideOverFullScreen\":") + value + L",\"hideFromCapture\":" + value + L","));
            CHECK(sly && StyleText(*sly) == plain);
            if (!sly) continue;
            CHECK(InStyle(*sly, {}) == WidgetLook{.opacity = 0.5f});
            CHECK(InStyle(*sly, kHides) == (WidgetLook{.opacity = 0.5f, .hideOverFullScreen = true, .hideFromCapture = true}));
        }
        // Nor does one that was made past the reading, and two that differ in nothing else are one preset.
        WidgetStyle made = *s.Read(plain);
        made.look.hideOverFullScreen = made.look.hideFromCapture = true;
        CHECK(InStyle(made, {}) == WidgetLook{.opacity = 0.5f} && StyleText(made) == plain && made == *s.Read(plain));
    }
    s.settings.Section(L"widgets") = Json(R"({ "presets": [ { "format": 1, "type": "meter", "look": { "opacity": 0.5, "hideFromCapture": true } },
        { "format": 1, "type": "meter", "look": { "opacity": 0.5, "hideOverFullScreen": true } } ] })");
    const auto all = Presets(s.settings, s.types).Of(s.Type(L"meter"));
    CHECK(all.size() == 1 && all[0].look == WidgetLook{.opacity = 0.5f});
}

TEST(StyleTextsThatAreNone) {
    Styles s;
    const std::wstring good = StyleText(StyleOf(s.Type(L"waveform"), {}, json::Value::Object()));
    CHECK(s.Read(good).has_value());
    for (size_t n = 0; n < good.size(); ++n) CHECK(!s.Read(good.substr(0, n)));  // cut off anywhere
    const std::wstring body = good.substr(good.find(L'{'));
    std::wstring deep(200, L'[');
    std::wstring many;
    for (int i = 0; i < 200; ++i) many += L"\"m" + std::to_wstring(i) + L"\":0,";
    const std::vector<std::wstring> none{
        L"", L" \r\n\t ", L"hello", L"https://example.com/", body, L"soundhud-widget:", L"soundhud-widget:null", L"soundhud-widget:[]", L"soundhud-widget:1e999",
        L"soundhud-widget:{}", L"SoundHUD-widget:" + body, L"soundhud-widget : " + body, L"look: " + good, good + L" nice", good + good, L"\"" + good + L"\"",
        Styles::With(good, L"\"format\":1", L"\"format\":2"),  // from a later SoundHUD
        Styles::With(good, L"\"format\":1", L"\"format\":1.4"), Styles::With(good, L"\"format\":1", L"\"format\":\"1\""), Styles::With(good, L"\"format\":1,", L""),
        Styles::With(good, L"\"waveform\"", L"\"comet\""),  // as well, or somebody's own
        Styles::With(good, L"\"waveform\"", L"null"), Styles::With(good, L"\"waveform\"", L"[\"waveform\"]"),
        L"soundhud-widget:{\"format\":1,\"type\":\"waveform\",\"look\":[],\"settings\":{}}", L"soundhud-widget:{\"format\":1,\"type\":\"waveform\",\"look\":{},\"settings\":7}",
        Styles::With(good, L"\"settings\":{", L"\"settings\":{\"x\":" + deep + std::wstring(200, L']') + L","), Styles::With(good, L"\"settings\":{", L"\"settings\":{\"x\":" + deep),
        Styles::With(good, L"\"settings\":{", L"\"settings\":{" + many), Styles::With(good, L"\"settings\":{", L"\"settings\":{\"x\":\"" + std::wstring(kMostStyleText, L'x') + L"\","),
        Styles::With(good, L"\"settings\":{", L"\"settings\":{\"x\":\"" + std::wstring(kMostStyleText / 2, L'二') + L"\","),  // more bytes than characters
        Styles::With(good, L"\"settings\":{", L"\"settings\":{\"x\":\"a\nb\","), good.substr(0, 40) + std::wstring(1, L'\0') + good.substr(40)};
    for (const std::wstring& text : none) {
        const bool read = s.Read(text).has_value();
        CHECK(!read);
        if (read) std::printf("  read as a style: %.80ls\n", text.c_str());
    }
}

// Whatever the values are, what comes out is something that the type itself could have written.
TEST(StyleValuesOfStrangersAreBroughtIntoTheirLimits) {
    Styles s;
    constexpr const wchar_t* kOdd[] = {L"null", L"true", L"-1e300", L"1e300", L"0.1234567890123", L"\"\"", L"\"C:\\\\Windows\\\\evil\"", L"[1,2]", L"{\"a\":{\"b\":1}}", L"\"cover\"", L"\"DARK\""};
    for (const auto& type : s.types.All()) {
        const WidgetStyle plain = StyleOf(*type, {}, json::Value::Object());
        for (const wchar_t* odd : kOdd) {
            std::wstring text = L"soundhud-widget:{\"format\":1,\"type\":\"" + type->Info().id + L"\",\"look\":{";
            for (const wchar_t* key : {L"opacity", L"background", L"corners", L"hideOverFullScreen", L"hideFromCapture", L"unknown"}) text += std::wstring(L"\"") + key + L"\":" + odd + L",";
            text.back() = L'}';
            text += L",\"settings\":{\"unknown\":" + std::wstring(odd);
            for (const auto& [key, value] : plain.settings.Members()) text += L",\"" + key + L"\":" + odd;
            const auto style = s.Read(text + L"}}");
            CHECK(style.has_value());
            if (!style) continue;
            CHECK(style->look.opacity >= 0.1f && style->look.opacity <= 1 && style->look.corners >= 0 && style->look.corners <= WidgetLook::kMostCorners);
            CHECK(style->look.background != Backing::Cover || type->Info().covers);
            CHECK(style->settings.Members().size() == plain.settings.Members().size());
            const std::wstring out = StyleText(*style);
            CHECK(out.find(L"unknown") == out.npos && out.find(L"evil") == out.npos && out.find(L"1e+300") == out.npos && out.size() < 1024);
            // It is complete: the type would change nothing about it.
            CHECK(StyleText(StyleOf(*type, style->look, style->settings)) == out);
            // And each value is of the kind that it is in a new widget.
            for (const auto& [key, value] : style->settings.Members()) CHECK(value.type() == plain.settings[key].type());
        }
    }
}

// ---------------------------------------------------------------- presets

// Each is a style that the type could have written itself, with what is written in it and nothing misspelt.
TEST(ReadyMadeLooksAreCompleteStylesOfTheirType) {
    Styles s;
    for (const auto& type : s.types.All()) {
        const auto given = type->ReadyMades();
        const std::vector<WidgetStyle> all = ReadyMade(*type);
        CHECK(all.size() == given.size() && all.size() >= 3 && all.size() <= 4);
        CHECK(!all.empty() && all[0] == StyleOf(*type, {}, json::Value::Object()));  // that of a new widget
        for (size_t i = 0; i < all.size(); ++i) {
            CHECK(StyleOf(*type, all[i].look, all[i].settings) == all[i] && s.Read(StyleText(all[i])) == all[i]);
            CHECK(all[i].look == given[i].look);
            const auto settings = json::Parse(given[i].settings);
            CHECK(settings && settings->IsObject());
            if (!settings) continue;
            for (const auto& [key, value] : settings->Members()) CHECK(Line(all[i].settings[key]) == Line(value));
            for (size_t k = 0; k < i; ++k) CHECK(!(all[i] == all[k]));
        }
        // Two or three with a background that SoundHUD 0.1.0 did not have.
        const auto later = std::ranges::count_if(all, [](const WidgetStyle& s) { return s.look.background != Backing::None && s.look.background != Backing::Dark; });
        CHECK(later >= 2 && later <= 3);
    }
}

TEST(ReadyMadeLooksAreNotAmongThePresetsOfTheUser) {
    Styles s;
    Presets presets(s.settings, s.types);
    for (const auto& type : s.types.All()) {
        for (const WidgetStyle& ready : ReadyMade(*type)) {
            CHECK(presets.Keep(ready));
            presets.Remove(ready);
        }
        CHECK(presets.Of(*type).empty());
    }
    CHECK(!s.settings.Root().Find(L"widgets"));
    // Nor do they count.
    const WidgetType& wave = s.Type(L"waveform");
    for (int i = 0; i < 12; ++i) CHECK(presets.Keep(StyleOf(wave, {.opacity = 0.5f + 0.01f * i}, json::Value::Object())));
    CHECK(presets.Of(wave).size() == 12 && !presets.Keep(StyleOf(wave, {.opacity = 0.9f}, json::Value::Object())) && presets.Keep(ReadyMade(wave)[1]));
}

// Twelve presets as SoundHUD 0.1.0 has written them, the first of them the look of a new widget, which is ready-made now.
TEST(PresetsOfTheFirstReleaseAreAllThere) {
    Styles s;
    std::string file = R"({ "language": "auto", "widgets": { "presets": [
      { "format": 1, "type": "waveform", "look": { "opacity": 1, "background": false, "corners": 10 },
        "settings": { "colour": "accent", "gradient": "none", "fade": true, "style": "bars", "lineWidth": 2.5, "smoothing": 0.4, "mirrored": true } })";
    for (int i = 1; i < 12; ++i)
        file += R"(, { "format": 1, "type": "waveform", "look": { "opacity": 0.8, "background": true, "corners": )" + std::to_string(2 * i) +
                R"( }, "settings": { "colour": "violet", "gradient": "amber", "fade": false, "style": "filled", "lineWidth": 3, "smoothing": 0.25, "mirrored": false } })";
    file += "] } }";
    s.settings.Section(L"widgets") = (*json::Parse(file))[L"widgets"];
    const std::string before = json::Dump(s.settings.Root());
    Presets presets(s.settings, s.types);
    const WidgetType& wave = s.Type(L"waveform");
    const auto kept = presets.Of(wave);
    CHECK(kept.size() == 11);
    for (size_t i = 0; i < kept.size(); ++i) {
        CHECK(kept[i].look == (WidgetLook{.opacity = 0.8f, .background = Backing::Dark, .corners = 2.0f * (i + 1)}));
        CHECK(kept[i].settings[L"style"].AsString() == L"filled" && kept[i].settings[L"smoothing"].AsNumber() == 0.25 && !kept[i].settings.Find(L"fade"));
    }
    // The first one is offered too, once. There is room for one more, and nothing in the file has changed until then.
    CHECK(ReadyMade(wave)[0] == *LoadStyle(s.settings.Root()[L"widgets"][L"presets"].Items()[0], s.types));
    CHECK(json::Dump(s.settings.Root()) == before);
    CHECK(presets.Keep(StyleOf(wave, {.opacity = 0.3f}, json::Value::Object())) && !presets.Keep(StyleOf(wave, {.opacity = 0.4f}, json::Value::Object())));
    CHECK(s.settings.Root()[L"widgets"][L"presets"].Items().size() == 13 && presets.Of(wave).size() == 12);
}

TEST(PresetsAreKeptOnceAndUpToTwelveOfEachType) {
    Styles s;
    Presets presets(s.settings, s.types);
    const WidgetType &wave = s.Type(L"waveform"), &meter = s.Type(L"meter");
    const auto at = [&](const WidgetType& type, int percent) { return StyleOf(type, {.opacity = percent / 100.0f}, json::Value::Object()); };
    CHECK(presets.Of(wave).empty() && !s.settings.Root().Find(L"widgets"));  // looking writes nothing
    CHECK(presets.Keep(at(wave, 50)) && presets.Keep(at(wave, 60)) && presets.Keep(at(wave, 50)));
    CHECK(presets.Keep(at(meter, 50)));
    CHECK(presets.Of(wave) == (std::vector{at(wave, 50), at(wave, 60)}) && presets.Of(meter).size() == 1);

    // They are in the file, for the next time.
    s.settings.Section(L"widgets") = *json::Parse(json::Dump(s.settings.Root()[L"widgets"]));
    CHECK(Presets(s.settings, s.types).Of(wave) == (std::vector{at(wave, 50), at(wave, 60)}));

    for (int i = 0; i < 10; ++i) CHECK(presets.Keep(at(wave, 70 + i)));
    const std::string full = json::Dump(s.settings.Root());
    CHECK(!presets.Keep(at(wave, 99)) && presets.Keep(at(wave, 79)));  // the oldest is not thrown away, and one that is there is there
    CHECK(json::Dump(s.settings.Root()) == full && presets.Of(wave).size() == Presets::kMost);
    CHECK(presets.Keep(at(meter, 99)));
    presets.Remove(at(wave, 50));
    CHECK(presets.Of(wave).size() == 11 && presets.Of(wave)[0] == at(wave, 60) && presets.Of(meter).size() == 2);
    presets.Remove(at(wave, 50));
    CHECK(presets.Of(wave).size() == 11 && presets.Keep(at(wave, 99)) && presets.Of(wave).back() == at(wave, 99));
}

TEST(PresetsWrittenByHandAreReadAsFarAsTheyMakeSense) {
    Styles s;
    s.settings.Section(L"widgets") = Json(R"({
      "mine": 3,
      "presets": [
        { "format": 1, "type": "waveform", "settings": { "mirrored": false } },
        { "format": 1, "type": "waveform", "name": "thick", "settings": { "lineWidth": 99, "style": "line", "program": "a.exe" }, "look": { "opacity": 0 } },
        { "format": 2, "type": "waveform", "settings": { "style": "cloud" } },
        { "format": 1, "type": "comet", "settings": { "tail": 3 } },
        "a note", 7, null, [ 1 ], { "type": "waveform" },
        { "format": 1, "type": "waveform", "settings": { "style": "bars", "mirrored": false } }
      ] })");
    Presets presets(s.settings, s.types);
    const WidgetType& wave = s.Type(L"waveform");
    const auto all = presets.Of(wave);
    CHECK(all.size() == 2);  // the last one is the first again
    CHECK(all[0] == StyleOf(wave, {}, Json(R"({ "mirrored": false })")));
    CHECK(all[1].look.opacity == 0.1f && all[1].settings[L"lineWidth"].AsNumber() == 8 && !all[1].settings.Find(L"program"));

    // Keeping one and removing one leaves everything else as it was written.
    const std::string before = json::Dump(s.settings.Root());
    CHECK(presets.Keep(StyleOf(wave, {.opacity = 0.5f}, json::Value::Object())));
    presets.Remove(presets.Of(wave).back());
    CHECK(json::Dump(s.settings.Root()) == before);
    presets.Remove(all[0]);  // both of them
    const json::Value& left = s.settings.Root()[L"widgets"][L"presets"];
    CHECK(left.Items().size() == 8 && left.Items()[0][L"name"].AsString() == L"thick" && left.Items()[0][L"settings"][L"program"].AsString() == L"a.exe");
    CHECK(left.Items()[1][L"format"].AsInt() == 2 && left.Items()[2][L"type"].AsString() == L"comet" && left.Items()[3].AsString() == L"a note");
    CHECK(s.settings.Root()[L"widgets"][L"mine"].AsInt() == 3);

    // Something else than a list.
    s.settings.Section(L"widgets") = Json(R"({ "presets": { "soft": 1 } })");
    CHECK(presets.Of(wave).empty() && presets.Keep(all[0]) && presets.Of(wave).size() == 1);
    CHECK(Line(s.settings.Root()[L"widgets"][L"presets"].Items()[0]) == R"({"soft":1})");
    s.settings.Section(L"widgets") = Json(R"({ "presets": null })");
    CHECK(presets.Of(wave).empty() && presets.Keep(all[0]) && s.settings.Root()[L"widgets"][L"presets"].Items().size() == 1);

    // More than there can be: the first twelve.
    json::Value many = json::Value::Array();
    for (int i = 0; i < 15; ++i) many.Append(SaveStyle(StyleOf(wave, {.opacity = 0.5f + 0.01f * i}, json::Value::Object())));
    s.settings.Section(L"widgets").Set(L"presets", many);
    CHECK(presets.Of(wave).size() == 12 && !presets.Keep(StyleOf(wave, {.opacity = 0.9f}, json::Value::Object())));
    CHECK(s.settings.Root()[L"widgets"][L"presets"].Items().size() == 15);
}
