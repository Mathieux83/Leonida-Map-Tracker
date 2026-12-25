// Surveys: pickups seen from the category counters, records and pictures (no game needed)
#include <windows.h>
#include <wincodec.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include "../src/config.h"
#include "../src/game_capture.h"
#include "../src/pickup_watch.h"
#include "../src/survey_desk.h"
#include "../src/survey_pending.h"
#include "../src/survey_recorder.h"
#include "../src/survey_rules.h"
#include "../src/survey_store.h"

#define CHECK(expr) do { \
    if (!(expr)) { \
        std::fprintf(stderr, "[FAIL] Line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

#ifndef LEONIDA_ASSETS_DIR
#define LEONIDA_ASSETS_DIR "../assets"
#endif

using namespace lmap;

namespace {
std::filesystem::path freshFolder(const char* name) {
    const auto dir = std::filesystem::temp_directory_path() / "leonida_test_surveys" / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

int testPickupWatch() {
    PickupWatch w;
    CHECK(w.update(1, 10) == 0);   // where it starts
    CHECK(w.update(1, 11) == 1);
    CHECK(w.update(1, 11) == 0);
    CHECK(w.update(1, 13) == 2);
    CHECK(w.update(1, 17) == 4);
    CHECK(w.update(1, 22) == 0);   // five: another save
    CHECK(w.update(1, 23) == 1);
    CHECK(w.update(1, 20) == 0);   // down: starts again
    CHECK(w.update(1, 21) == 1);
    CHECK(w.update(2, 5) == 0);    // each category has its own start
    w.reset();
    CHECK(w.update(1, 23) == 0);   // another save, two more: nothing

    // Two of a category within a second: each its own id, the oldest first
    OpenPickups open;
    open.add({1, 7, 0, {}, 1000});
    open.add({2, 7, 0, {}, 1200});
    open.add({3, 9, 0, {}, 1300});
    CHECK(open.wants(7) && open.wants(9) && !open.wants(8));
    Pickup p;
    CHECK(open.take(7, p) && p.serial == 1);
    CHECK(open.take(7, p) && p.serial == 2);
    CHECK(!open.take(7, p) && !open.wants(7));
    open.expire(6299);
    CHECK(open.wants(9));
    open.expire(6301);  // 5 s without an id
    CHECK(!open.wants(9));
    std::printf("[PASS] Pickups seen from the counters\n");
    return 0;
}

SurveyRecord sample() {
    SurveyRecord r;
    r.id = "20261225-204512-3";
    r.hash = 0xDDC7AB2B;
    r.category = 0xB04BDC3A;
    r.marker = "mg:1099445";
    r.link = MarkerLink::Learnt;
    r.x = -830.25; r.y = 769.5; r.z = 3.75;
    r.headingRad = 1.5f; r.speedMs = 2.25f;
    r.gameBuild = 1021;
    r.photos = {"20261225-204512-3-1.jpg", "20261225-204512-3-0.jpg"};
    return r;
}

int testSurveyStore() {
    const auto dir = freshFolder("store é");
    SurveyStore store(dir);
    const SurveyRecord a = sample();
    const std::string line = SurveyStore::toJson(a);
    CHECK(line.find('\n') == std::string::npos && line.find("\\\\") == std::string::npos && line.find(":/") == std::string::npos);
    CHECK(line.find("\"DDC7AB2B\"") != std::string::npos && line.find("\"auto\"") != std::string::npos);
    CHECK(store.append(a));
    SurveyRecord b = a;
    b.id = "20261225-204600-4";
    b.byKey = true;
    b.onFoot = false;
    b.marker.clear();
    b.link = MarkerLink::None;
    b.photos.clear();
    CHECK(store.append(b));
    auto all = store.readAll();
    CHECK(all.size() == 2 && all[0] == a && all[1] == b);

    // Cut in the middle of a line (power cut): the others stay, the next one starts a line of its own
    { std::ofstream f(dir / "releves.jsonl", std::ios::app | std::ios::binary); f << line.substr(0, 40); }
    CHECK(store.readAll().size() == 2);
    SurveyRecord c = a;
    c.id = "20261225-204700-5";
    CHECK(store.append(c));
    CHECK(store.readAll().size() == 3);

    // Held by another program: said, not waited for; then written
    HANDLE held = CreateFileW((dir / "releves.jsonl").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(held != INVALID_HANDLE_VALUE);
    const ULONGLONG before = GetTickCount64();
    c.id = "20261225-204800-6";
    CHECK(!store.append(c) && GetTickCount64() - before < 1000);
    CloseHandle(held);
    CHECK(store.append(c) && store.readAll().size() == 4);

    // Pictures up to the limit, those of earlier sessions counted; positions go on
    SurveyStore tight(dir, 1000);
    CHECK(tight.writePhoto("a", 0, std::vector<uint8_t>(600, 1)) == "a-0.jpg");
    CHECK(tight.photoRoom(400) && !tight.photoRoom(401));
    CHECK(tight.writePhoto("a", 1, std::vector<uint8_t>(500, 1)).empty());
    SurveyStore again(dir, 1000);
    CHECK(!again.photoRoom(401) && again.append(a));

    // The last line of a survey is the right one; one taken back is no more
    SurveyStore versions(freshFolder("versions"));
    SurveyRecord v = sample();
    v.marker.clear();
    CHECK(versions.append(v) && versions.append(b));
    v.marker = "mg:7";
    CHECK(versions.append(v));
    all = versions.readAll();
    CHECK(all.size() == 2 && all[0] == v && all[1] == b);
    b.cancelled = true;
    CHECK(versions.append(b) && versions.readAll().size() == 1);
    std::printf("[PASS] Survey file\n");
    return 0;
}

int testSurveyRules() {
    PlayerTelemetry foot;
    foot.valid = true;
    CHECK(photoWanted(true, foot, false, false, 39.9));
    CHECK(!photoWanted(true, foot, false, false, 40.1));
    CHECK(!photoWanted(true, foot, false, false, -1.0));
    CHECK(!photoWanted(false, foot, false, false, 5.0));
    CHECK(!photoWanted(true, foot, true, false, 5.0));
    CHECK(!photoWanted(true, foot, false, true, 5.0));
    PlayerTelemetry t = foot;
    t.inVehicle = true;
    CHECK(!photoWanted(true, t, false, false, 5.0));
    t = foot;
    t.screenFadedOut = true;
    CHECK(!photoWanted(true, t, false, false, 5.0));
    t = foot;
    t.valid = false;
    CHECK(!photoWanted(true, t, false, false, 5.0));
    std::printf("[PASS] When to take pictures\n");
    return 0;
}

struct FakeWorld {
    int grabs = 0, opened = 0;
    bool works = true, exists = true;
};
class FakeSource : public PictureSource {
public:
    explicit FakeSource(FakeWorld& w) : m_w(w) { ++w.opened; }
    bool grab(Picture& out) override {
        ++m_w.grabs;
        if (!m_w.works) return false;
        out.w = 16;
        out.h = 8;
        out.bgra.assign(16 * 8 * 4, static_cast<uint8_t>(m_w.grabs * 10));
        return true;
    }
private:
    FakeWorld& m_w;
};

int jpegGrey(const std::filesystem::path& path, UINT& w, UINT& h) {
    IWICImagingFactory* wic = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    BYTE px[3] = {};
    int grey = -1;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
        SUCCEEDED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder)) &&
        SUCCEEDED(decoder->GetFrame(0, &frame))) {
        frame->GetSize(&w, &h);
        WICRect one{4, 4, 1, 1};
        if (SUCCEEDED(frame->CopyPixels(&one, 3, 3, px))) grey = px[0];
    }
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (wic) wic->Release();
    return grey;
}

int testSurveyRecorder() {
    const auto dir = freshFolder("recorder");
    FakeWorld world;
    const auto open = [&world]() -> std::unique_ptr<PictureSource> {
        if (!world.exists) return nullptr;
        return std::make_unique<FakeSource>(world);
    };
    SurveyRecorder rec(SurveyStore(dir), open, false);
    SurveyRecord r = sample();
    r.photos.clear();

    rec.step(500);
    CHECK(world.grabs == 0 && world.opened == 0);  // nothing asked, nothing opened
    rec.watch(true);
    for (uint64_t t = 1000; t <= 10000; t += 250) rec.step(t);
    CHECK(world.grabs == 10);  // one a second
    // The pickup at 10.2 s, target 9.2 s: the four before and one now, the one of about a second before first
    rec.keep(1, 10200);
    rec.write(1, r);
    rec.step(10500);
    auto all = SurveyStore(dir).readAll();
    CHECK(all.size() == 1 && all[0].photos.size() == 5);
    UINT w = 0, h = 0;
    const int first = jpegGrey(dir / "photos" / all[0].photos[0], w, h);
    CHECK(w == 16 && h == 8 && std::abs(first - 90) <= 4);  // the ninth, of 9 s

    // Two within a second: each its own pictures
    rec.keep(2, 10700);
    rec.keep(3, 10900);
    r.id = "b"; rec.write(2, r);
    r.id = "c"; rec.write(3, r);
    rec.step(10900);
    all = SurveyStore(dir).readAll();
    CHECK(all.size() == 3 && !all[1].photos.empty() && !all[2].photos.empty() && all[1].photos[0] != all[2].photos[0]);

    // Long after: the old pictures are of another place
    rec.watch(false);
    const int before = world.grabs;
    for (uint64_t t = 11000; t <= 15000; t += 250) rec.step(t);
    CHECK(world.grabs == before);
    rec.keep(4, 30000);
    r.id = "d"; rec.write(4, r);
    rec.step(30000);
    all = SurveyStore(dir).readAll();
    CHECK(all.size() == 4 && all[3].photos.size() == 1);

    // After a teleport the pictures before it are dropped, none for two seconds
    rec.watch(true);
    for (uint64_t t = 40000; t <= 43000; t += 250) rec.step(t);
    rec.forget();
    const int atJump = world.grabs;
    for (uint64_t t = 43250; t <= 45000; t += 250) rec.step(t);
    CHECK(world.grabs == atJump);
    rec.keep(5, 45100);
    r.id = "e"; rec.write(5, r);
    rec.step(45100);
    all = SurveyStore(dir).readAll();
    CHECK(all.size() == 5 && all[4].photos.size() == 1);

    // The photo key: that instant only
    for (uint64_t t = 46000; t <= 50000; t += 250) rec.step(t);
    rec.keep(6, 50100, true);
    r.id = "f"; rec.write(6, r);
    rec.step(50100);
    all = SurveyStore(dir).readAll();
    CHECK(all.size() == 6 && all[5].photos.size() == 1);

    // The window gives nothing (minimised), or cannot be captured: written without a picture, tried again later
    world.works = false;
    rec.forget();
    rec.keep(7, 60000);
    r.id = "g"; rec.write(7, r);
    rec.step(60000);
    all = SurveyStore(dir).readAll();
    CHECK(all.size() == 7 && all[6].photos.empty());
    for (uint64_t t = 63000; t <= 66000; t += 250) rec.step(t);
    world.works = true;
    for (uint64_t t = 66250; t <= 75000; t += 250) rec.step(t);
    rec.keep(8, 75100);
    r.id = "h"; rec.write(8, r);
    rec.step(75100);
    CHECK(SurveyStore(dir).readAll().back().photos.size() == 5);

    // The file held: told once, kept, written later
    rec.takeResults();
    HANDLE held = CreateFileW((dir / "releves.jsonl").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    r.id = "i"; rec.keep(9, 76000); rec.write(9, r);
    rec.step(76000);
    auto results = rec.takeResults();
    CHECK(results.size() == 1 && results[0].serial == 9 && !results[0].written);
    CloseHandle(held);
    rec.step(76500);
    rec.step(81100);
    CHECK(rec.takeResults().empty());
    CHECK(SurveyStore(dir).readAll().back().id == "i");

    // Written a second time, complete: the same pictures, not taken nor written again
    rec.keep(20, 90000);
    r.id = "w"; r.marker.clear(); rec.write(20, r);
    rec.step(90000);
    const auto once = SurveyStore(dir).readAll().back();
    const int grabsThen = world.grabs;
    r.marker = "mg:20"; rec.write(20, r);
    rec.step(90100);
    const auto twice = SurveyStore(dir).readAll().back();
    CHECK(!once.photos.empty() && twice.id == "w" && twice.marker == "mg:20" && twice.photos == once.photos && world.grabs == grabsThen);

    // Stopped with one waiting, with its own thread
    const auto dir2 = freshFolder("recorder2");
    {
        SurveyRecorder own(SurveyStore(dir2), open);
        own.watch(true);
        Sleep(200);
        own.keep(1, GetTickCount64());
        r.id = "z";
        own.write(1, r);
        own.stop();
    }
    CHECK(SurveyStore(dir2).readAll().size() == 1);
    std::printf("[PASS] Survey pictures\n");
    return 0;
}

int testSurveyPending() {
    using Items = std::vector<std::pair<uint32_t, SurveyRecord>>;
    SurveyPending pending;
    Pickup p{1, 77, 0, {}, 1000};
    p.at.wx = 5.0;
    p.at.wz = 9.0;
    pending.seen(p, "one");
    pending.resolved(1, 0xAB);
    pending.matched(0xAB, "mg:1", MarkerLink::Exact, 1300);
    CHECK(pending.ready(3999).empty());  // held three seconds: a save loading would take it back
    Items ready = pending.ready(4000);
    CHECK(ready.size() == 1 && ready[0].first == 1 && ready[0].second.x == 5.0 && ready[0].second.z == 9.0);
    CHECK(ready[0].second.id == "one" && ready[0].second.marker == "mg:1" && ready[0].second.link == MarkerLink::Exact &&
          ready[0].second.hash == 0xAB && ready[0].second.category == 77);
    CHECK(pending.ready(90000).empty());

    // Still without its marker: written all the same (the game may be quit), and again once it is complete
    pending.seen({2, 77, 0, {}, 100000}, "two");
    ready = pending.ready(103000);
    CHECK(ready.size() == 1 && ready[0].second.marker.empty());
    CHECK(pending.ready(104000).empty());
    pending.matched(77, "mg:2", MarkerLink::Near, 113000);  // a find only counted: confirmed 13 s later
    ready = pending.ready(113000);
    CHECK(ready.size() == 1 && ready[0].second.id == "two" && ready[0].second.marker == "mg:2" && ready[0].second.hash == 0);

    // A late match of a category is never kept for the next object of that category
    pending.matched(77, "mg:late", MarkerLink::Near, 120000);
    pending.seen({3, 77, 0, {}, 121000}, "three");
    pending.resolved(3, 0xCD);
    ready = pending.ready(124000);
    CHECK(ready.size() == 1 && ready[0].second.marker.empty() && ready[0].second.hash == 0xCD);
    pending.matched(0xCD, "mg:3", MarkerLink::Near, 125000);
    ready = pending.ready(125000);
    CHECK(ready.size() == 1 && ready[0].second.marker == "mg:3");

    // The marker known before the id
    pending.seen({4, 77, 0, {}, 130000}, "four");
    pending.matched(0xEE, "mg:4", MarkerLink::Near, 130100);
    pending.resolved(4, 0xEE);
    ready = pending.ready(133000);
    CHECK(ready.size() == 1 && ready[0].second.marker == "mg:4");

    // Never matched: nothing new to write at the end; an id come late is
    pending.seen({5, 77, 0, {}, 200000}, "five");
    pending.seen({6, 78, 0, {}, 200000}, "six");
    CHECK(pending.ready(203000).size() == 2);
    pending.resolved(6, 0xFF);
    ready = pending.ready(225000);
    CHECK(ready.size() == 1 && ready[0].second.id == "six" && ready[0].second.hash == 0xFF);
    CHECK(pending.ready(900000).empty());

    // A set's item: known, no marker of its own
    pending.seen({7, 78, 0, {}, 1000000}, "seven");
    pending.resolved(7, 0xEF);
    pending.matched(0xEF, "", MarkerLink::None, 1000000);
    CHECK(pending.ready(1003000).size() == 1 && pending.ready(1100000).empty());

    // Unloaded just after
    pending.seen({8, 78, 0, {}, 2000000}, "eight");
    CHECK(pending.ready(2000100, true).size() == 1);

    // A save loading: only what was just seen goes, unwritten. Another save seen after the fact: all of them, and
    // what was written of them is taken back
    pending.seen({9, 78, 0, {}, 3000000}, "nine");
    CHECK(pending.ready(3003000).size() == 1);
    pending.seen({10, 78, 0, {}, 3004000}, "ten");
    CHECK(pending.cancel(false, 3005000).empty());
    pending.matched(78, "mg:9", MarkerLink::Near, 3006000);
    ready = pending.ready(3010000);
    CHECK(ready.size() == 1 && ready[0].second.id == "nine");
    pending.seen({11, 78, 0, {}, 4000000}, "eleven");
    CHECK(pending.ready(4003000).size() == 1);
    pending.seen({12, 78, 0, {}, 4004000}, "twelve");
    ready = pending.cancel(true, 4005000);
    CHECK(ready.size() == 1 && ready[0].second.id == "eleven" && ready[0].second.cancelled);
    CHECK(pending.ready(9000000, true).empty());
    std::printf("[PASS] Pickups waiting for their marker\n");
    return 0;
}

int testSurveySettings() {
    const auto ini = freshFolder("ini") / "a.ini";
    Config fresh;
    CHECK(!fresh.surveys && fresh.photoKey == 0 && fresh.keyNameOf(KeyAction::Photo) == "none");
    fresh.surveys = true;
    fresh.setKey(KeyAction::Photo, 'K');
    CHECK(fresh.save(ini));
    Config back;
    CHECK(back.load(ini) && back.surveys && back.photoKey == 'K');
    back.resetKeys();
    CHECK(back.photoKey == 0 && back.surveys);
    { std::ofstream f(ini, std::ios::trunc); f << "menu_key=N\n"; }
    Config old;
    CHECK(old.load(ini) && !old.surveys && old.photoKey == 0);
    std::printf("[PASS] Survey settings\n");
    return 0;
}
// The whole way but the game and its window: pickup, marker, file
int testSurveyDesk(const std::filesystem::path& assets) {
    OverlayAppState st;
    st.baseDir = freshFolder("desk");
    CHECK(st.data.loadAll(assets));
    st.data.progressPath = st.baseDir / "progress.json";  // never the one of the assets
    GameItemMap items;
    CHECK(items.load(assets / "data" / "game_items.txt"));
    st.cfg.source = MapSource::MapGenie;
    SharedBridge bridge;
    SurveyDesk desk;
    desk.init(items);
    PlayerTelemetry tel;
    tel.valid = true;

    // Off: nothing read, nothing written, not even a folder
    st.photoAsked = true;
    desk.tick(st, bridge, tel, items, nullptr);
    CHECK(!bridge.surveysOn && !st.photoAsked && !std::filesystem::exists(st.baseDir / "releves"));

    const GameItem* card = nullptr;
    for (const auto& item : items.items()) {
        if (item.kind == 'c') { card = &item; break; }
    }
    CHECK(card);
    const Marker* marker = nullptr;
    for (const auto& m : st.data.mapgenie.markers) {
        if (m.progressKey == card->progressKey) marker = &m;
    }
    CHECK(marker);
    tel.wx = marker->wx + 1.0;
    tel.wy = marker->wy;
    tel.wz = 12.5;

    st.cfg.surveys = true;
    st.cfg.gameSync = false;
    desk.tick(st, bridge, tel, items, nullptr);
    CHECK(!bridge.surveysOn);  // the pickups come with the game sync; the key works without
    st.cfg.gameSync = true;
    desk.tick(st, bridge, tel, items, nullptr);
    CHECK(bridge.surveysOn);

    // Of another save: dropped, the one waiting and the one just come
    bridge.pushPickup({9, 6, 0, tel, GetTickCount64()});
    desk.tick(st, bridge, tel, items, nullptr);
    bridge.pushPickup({2, 6, 0, tel, GetTickCount64()});
    bridge.cancelPickups(true);
    desk.tick(st, bridge, tel, items, nullptr);
    bridge.pushPickup({1, 5, 0, tel, GetTickCount64()});
    bridge.resolvePickup(1, card->hash);
    desk.tick(st, bridge, tel, items, nullptr);
    st.photoAsked = true;
    desk.tick(st, bridge, tel, items, nullptr);
    // One matched by position by the game sync, one waiting as the mod is unloaded
    bridge.pushPickup({3, 6, 0, tel, GetTickCount64()});
    bridge.resolvePickup(3, 0x1234);
    desk.tick(st, bridge, tel, items, nullptr);
    desk.matched(0x1234, "mg:1", false);
    desk.tick(st, bridge, tel, items, nullptr);
    bridge.pushPickup({4, 6, 0, tel, GetTickCount64()});
    desk.tick(st, bridge, tel, items, nullptr);
    desk.stop();
    const auto all = SurveyStore(st.baseDir / "releves").readAll();
    CHECK(all.size() == 4);  // the key's at once, the others once the mod stops
    CHECK(all[1].hash == card->hash && all[1].marker == card->progressKey && all[1].link == MarkerLink::Exact && all[1].z == 12.5 && !all[1].byKey);
    CHECK(all[0].byKey && all[0].link == MarkerLink::Near && !all[0].marker.empty());
    CHECK(all[2].hash == 0x1234 && all[2].marker == "mg:1" && all[2].link == MarkerLink::Near);
    CHECK(all[3].hash == 0 && all[3].marker.empty());

    // The photo key's marker: found or not, within reach, of the source shown
    const MarkerRef near1 = st.data.nearestMarker(MapSource::MapGenie, marker->wx, marker->wy, 30.0);
    CHECK(near1.valid() && near1.source == MapSource::MapGenie);
    st.data.toggleCollected(near1);
    CHECK(st.data.nearestMarker(MapSource::MapGenie, marker->wx, marker->wy, 30.0) == near1);
    CHECK(!st.data.nearestMarker(MapSource::MapGenie, 90000.0, 90000.0, 30.0).valid());
    std::printf("[PASS] Surveys from the pickup to the file\n");
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    const std::filesystem::path assets = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path(LEONIDA_ASSETS_DIR);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (testPickupWatch() || testSurveyStore() || testSurveyRules() || testSurveyRecorder() || testSurveyPending() || testSurveySettings() ||
        testSurveyDesk(assets)) return 1;
    std::printf("All survey tests passed\n");
    return 0;
}
