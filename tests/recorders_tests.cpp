// Who is recording, from sessions made up here.
#include "audio/recorders.h"
#include "check.h"
#include "fake_sessions.h"

using namespace soundhud::audio;

namespace {

constexpr wchar_t kCall[] = L"C:\\apps\\call.exe", kBrowser[] = L"C:\\apps\\browser.exe", kAudio[] = L"C:\\apps\\audio.exe";

}  // namespace

TEST(RecordersAreTheProgramsWithAStreamRunning) {
    FakeSessions s;
    s.Play(kCall, 1, L"headset");
    s.Play(kBrowser, 2, L"webcam").active = false;  // has the microphone, and does not listen
    s.Play(kCall, 3, L"webcam");
    s.Play(kCall, 4, L"headset");
    const RecorderList list = RecordersIn(s.List());
    CHECK(list.size() == 1);
    CHECK(list[0].name == L"call.exe" && list[0].path == kCall && list[0].pid == 1);
    CHECK((list[0].devices == std::vector<std::wstring>{L"headset", L"webcam"}));
    CHECK(RecordersIn({}).empty());
}

TEST(RecordersAnswerForTheirHelpers) {
    FakeSessions s;
    // As Sessions sorts them out: the process that records belongs to the browser.
    Session& helper = s.Play(kAudio, 9, L"headset");
    helper.program = helper.ownerPath = kBrowser;
    helper.owner = 2;
    helper.name = L"Browser";
    s.Play(kCall, 1, L"headset").name = L"A call";
    const RecorderList list = RecordersIn(s.List());
    CHECK(list.size() == 2 && list[0].name == L"A call" && list[1].name == L"Browser");
    CHECK(list[1].key == kBrowser && list[1].pid == 2);
}

TEST(RecordersTellWhenOneStartsAndStops) {
    const auto s = std::make_shared<FakeSessions>();
    Recorders recorders(s);
    CHECK(s->Subscribers() == 0);
    std::vector<RecorderList> told;
    auto watch = recorders.Watch([&](const RecorderList& list) { told.push_back(list); });
    s->Pump();
    CHECK(told.size() == 1 && told[0].empty());  // nobody, and now it is known
    s->Play(kCall, 1, L"headset").active = false;
    s->Pump();
    CHECK(told.size() == 1);  // it has only opened the device
    s->world[0].active = true;
    s->Pump();
    s->world[0].volume = 0.5f;  // not news
    s->Pump();
    CHECK(told.size() == 2 && told[1].size() == 1 && told[1][0].name == L"call.exe");
    s->world[0].device = L"webcam";
    s->Pump();
    CHECK(told.size() == 3 && told[2][0].devices == std::vector<std::wstring>{L"webcam"});
    s->Quit(1);
    s->Pump();
    CHECK(told.size() == 4 && told[3].empty());
    watch.reset();
    CHECK(s->Subscribers() == 0);
}
