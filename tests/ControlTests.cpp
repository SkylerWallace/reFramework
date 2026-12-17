// Test the actual Windows JSON and file code inside a fresh build directory.
#include "Profiles.h"
#include "Controls.h"
#include "SettingRows.h"
#include "Ini.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <string>
#include <iterator>

namespace settings {
void Trace(const char*, ...) {}
}

namespace {
using namespace settings::mcm;
bool Load(Mod& mod) {
    auto mods = DiscoverMods();
    if (mods.size() != 1) return false;
    mod = std::move(mods.front());
    return true;
}
std::string Read(const std::filesystem::path& name) {
    std::ifstream file(name, std::ios::binary);
    assert(file);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void Write(const std::filesystem::path& name, const std::string& bytes) {
    std::ofstream file(name, std::ios::binary);
    file << bytes;
    assert(file);
}
}

int main(int argc, char** argv) {
    assert(argc == 2);
    auto sample = Read(argv[1]);
    auto controls=Read(std::filesystem::path(argv[1]).parent_path().parent_path()/"SettingControls/reFramework.json");
    namespace fs = std::filesystem;
    auto test = fs::absolute("reFramework/Mods/SampleMod");
    assert(fs::create_directories(test));
    fs::current_path(test);
    assert(!HasManifest());
    Write("reFramework.json",controls);
    Mod demo;
    assert(Load(demo) && demo.fields.size()==8);
    auto& f=demo.fields;
    assert(f[0].presentation==Presentation::Checkbox && f[1].presentation==Presentation::Switch);
    assert(f[2].presentation==Presentation::Radio && f[3].decimal && f[3].choices.size()==31);
    assert(GaugeCells(f[3])==10 && GaugePosition(f[3],30)==10);
    assert(f[3].Numeric(11)==1.05 && f[5].Numeric(0)==-1);
    SettingRows rows;
    rows.Build(demo);
    assert(rows.Count()==11 && rows.items[9]==~7 && rows.Position(7)==10);
    assert(Commit(demo,3,11) && Commit(demo,2,0));
    rows.Build(demo);
    assert(rows.Count()==10 && rows.Position(4)==5 && f[3].saved==11);
    rows.folded.insert(L"Preview");
    rows.Build(demo);
    assert(rows.Count()==9 && rows.items.back()==~7);
    ValuePopup popup;
    popup.Open(f[7]);
    assert(popup.map.size()==9 && popup.map.back()==8);
    for (int i=0;i<9;++i) assert(popup.map[i]==i);
    auto large=f[7];
    large.choices.resize(512,L"Unrelated");
    large.choices[511]=L"Last choice";
    large.saved=511;
    popup.Open(large);
    assert(popup.map.size()==512 && popup.map.back()==511 && popup.view.saved==511);
    popup.buffer=L"last";
    popup.Build(large);
    assert(popup.map.front()==511 && popup.view.saved==0);
    popup.Open(f[7]);
    popup.buffer=L"zA";
    popup.Build(f[7]);
    assert(popup.map.size()==1 && popup.map[0]==7);
    popup.buffer=L"no such choice";
    popup.Build(f[7]);
    assert(popup.map.size()==1 && popup.map.front()==ValuePopup::Empty);
    popup.Open(f[5]);
    popup.buffer=L"-0.30";
    assert(popup.NumberIndex(f[5])==7 && Commit(demo,5,7));
    popup.buffer=L"-0.35";
    assert(popup.NumberIndex(f[5])<0);
    auto number=f[5];
    number.binding={L"test.ini",L"Test",L"Step",true};
    for (auto value:{L"-0.300",L"-00.30",L"-.3"}) {
        Ini ini(std::wstring(L"[Test]\nStep=")+value+L" ; keep");
        assert(ini.Read(number)==7);
    }
    assert(number.NumberIndex(L"-0.000")==10 && number.NumberIndex(L"0.50")==15);
    for (auto value:{L"",L"-",L".",L"+.",L"0..0",L".5x",L"0,5",L"0.50001",L"1e0"}) {
        bool rejected=false;
        try { Ini(std::wstring(L"[Test]\nStep=")+value).Read(number); }
        catch (const std::runtime_error&) { rejected=true; }
        assert(rejected);
    }
    auto name=f[6];
    name.binding={L"test.ini",L"Test",L"Name",true};
    Ini ini(L"[Test]\r\nName=Old\r\nOther=kept\r\n");
    name.saved=name.Stage(L"");
    assert(name.saved>=0);
    ini.Set(name);
    assert(ini.Text()==L"[Test]\r\nName=\r\nOther=kept\r\n");
    assert(Ini(ini.Text()).Read(name)==name.saved);
    name.saved=name.Stage(L"New");
    ini.Set(name);
    assert(ini.Text()==L"[Test]\r\nName=New\r\nOther=kept\r\n");
    auto& text=f[6];
    assert(text.Stage(L"$macro")<0 && text.Stage(L"<button>")<0 && text.Stage(L"line\nbreak")<0);
    for (auto value:{L"One",L"Two",L"",L"Three",L"Four"}) {
        int slot=text.Stage(value);
        assert(slot>=0 && Commit(demo,6,slot));
        assert(text.choices.size()<=4 && text.choices[text.active]==value);
    }
    Mod again;
    assert(Load(again) && again.fields[3].saved==11 && again.fields[5].saved==7);
    assert(again.fields[6].choices[again.fields[6].saved]==L"Four");
    assert(RestoreAllDefaults(demo) && Load(again) && again.fields[6].saved==0);
    Write("reFramework.json",R"({"id":"nested","settings":[
        {"id":"a","page":"Gear/Stats","default":false},
        {"id":"b","page":"Gear/Passives","default":false},
        {"id":"c","page":"Gear/Stats","default":false},
        {"id":"d","default":false}]})");
    Mod nested;
    assert(Load(nested));
    rows={};
    rows.Build(nested);
    assert(rows.Count()==2 && rows.Link(rows.items[0]) && rows.Label(rows.items[0])==L"Gear");
    rows.scope=L"Gear";
    rows.Build(nested);
    assert(rows.Count()==2 && rows.Label(rows.items[1])==L"Passives");
    rows.scope=L"Gear/Stats";
    rows.Build(nested);
    assert((rows.items==std::vector<int>{0,2}));
    for (int i=0;i<4;++i) assert(Commit(nested,i,1));
    assert(RestoreAllDefaults(nested,rows.scope) && Load(again));
    assert(!again.fields[0].saved && again.fields[1].saved && !again.fields[2].saved && again.fields[3].saved);
    assert(RestoreAllDefaults(nested,L"Gear") && !nested.fields[1].saved && nested.fields[3].saved);
    for (auto bad:{
        R"({"id":"a","page":"Gear//Stats","default":true})",
        R"({"id":"a","page":"Gear/","default":true})",
        R"({"id":"a","page":"a/b/c/d/e/f/g","default":true})",
        R"({"id":"a","control":"radio","default":true})",
        R"({"id":"a","control":"text","default":"<x>"})",
        R"({"id":"a","visibleWhen":{"a":true},"default":true})",
        R"({"id":"a","preview":"../bad.png","default":true})",
        R"({"id":"a","preview":"CON.png","default":true})",
        R"({"id":"a","control":"number","min":0,"max":1,"step":0.00001,"default":0})"}) {
        Write("reFramework.json",std::string(R"({"id":"bad","settings":[)")+bad+"]}");
        assert(DiscoverMods().empty());
    }
    fs::remove("reFramework.json");
    std::puts("Control presentations, saved text, decimal round trips, visibility, and filtering passed");
    Write("settings.json", sample);
    assert(HasManifest());
    Mod mod;
    assert(Load(mod) && mod.fields.size() == 3);
    const auto values = ValuesFile(GameBin(), mod.id, false);
    assert(!fs::exists("values.json"));
    auto& toggle = mod.fields[0];
    auto& slider = mod.fields[1];
    auto& dropdown = mod.fields[2];
    assert(toggle.type == Control::Toggle && toggle.saved == 1);
    assert(slider.type == Control::Slider && slider.saved == 5 && slider.choices.size() == 11);
    assert(dropdown.type == Control::Dropdown && dropdown.choices[0] == L"Azure");
    Edit edit;
    edit.Begin(1, slider);
    for (int i = 0; i < 5; ++i) assert(edit.Move(slider, 1));
    assert(!edit.Move(slider, 1) && edit.draft == 10);
    for (int i = 0; i < 10; ++i) assert(edit.Move(slider, -1));
    assert(!edit.Move(slider, -1) && edit.draft == 0);
    edit.Cancel();
    assert(!edit.Active() && slider.saved == 5 && !fs::exists(values));
    assert(!Commit(mod, -1, 0) && !Commit(mod, 0, 2) && !Commit(mod, 2, -1));
    assert(Commit(mod, 0, 0) && Commit(mod, 1, 6) && Commit(mod, 2, 1));
    Mod restart;
    assert(Load(restart) && restart.fields[0].saved == 0 && restart.fields[1].saved == 6 &&
           restart.fields[2].choices[restart.fields[2].saved] == L"Emerald");

    const auto good = Read(values);
    // Restore a single value without disturbing peers or foreign keys.
    Write(values, R"({"hints":false,"intensity":6,"theme":"Emerald","extra":42})");
    assert(Commit(restart, 1, restart.fields[1].initial));
    assert(Load(restart) && restart.fields[0].saved == 0 && restart.fields[1].saved == 5 &&
           restart.fields[2].saved == 1);
    assert(!RestoreAllDefaults(mod)); // stale snapshot, no partial update
    assert(!toggle.saved && slider.saved == 6 && dropdown.saved == 1);
    assert(RestoreAllDefaults(restart));
    assert(Read(values).find("\"extra\":42") != std::string::npos);
    assert(Load(restart) && restart.fields[0].saved == 1 && restart.fields[1].saved == 5 &&
           restart.fields[2].saved == 0);
    Write(values, good);
    assert(Load(restart));
    auto changedDefault = sample;
    const std::string original = "\"default\": true";
    changedDefault.replace(changedDefault.find(original), original.size(), "\"default\": false");
    Write("settings.json", changedDefault);
    assert(!RestoreAllDefaults(mod) && Read(values) == good);
    Write("settings.json", sample);
    for (const char* bad : {"{", R"({"intensity":11})", R"({"theme":"unknown"})", R"({"hints":"true"})"}) {
        Write(values, bad);
        assert(!Load(restart) && !Commit(mod, 0, 1) && !RestoreAllDefaults(mod));
        assert(Read(values) == bad && !toggle.saved && restart.fields[1].saved == 6);
    }
    Write(values, good);
    auto reject = [&](std::string match, std::string replacement) {
        auto changed = sample;
        changed.replace(changed.find(match), match.size(), replacement);
        Write("settings.json", changed);
        assert(!Load(restart) && Read(values) == good);
    };
    reject("\"intensity\"", "\"hints\"");
    reject("\"step\": 1", "\"step\": 0");
    reject("\"max\": 10", "\"max\": 11");
    reject("\"Emerald\"", "\"Azure\"");
    reject("\"toggle\"", "\"script\"");
    reject("\"schema\": 1", "\"schema\": 2");
    Write("settings.json", sample);
    assert(Load(restart));
    reject("\"sample\"", "\"../bad\"");
    Write("settings.json", sample);
    // A long schema-1 page still owns one atomic set of values.
    auto longPage = [](unsigned count) {
        std::string json = R"({"schema":1,"id":"long","name":"Long","description":"Demo","settings":[)";
        for (unsigned i = 0; i < count; ++i) {
            if (i) json += ",";
            json += R"({"id":"flag)" + std::to_string(i) +
                    R"(","label":"Flag","type":"toggle","help":"Test","default":true})";
        }
        return json + "]}";
    };
    assert(fs::create_directory("../Long"));
    Write("../Long/settings.json", longPage(maxSettings));
    auto pages = DiscoverMods();
    assert(pages.size() == 2 && pages[0].fields.size() == maxSettings);
    assert(Commit(pages[0], maxSettings - 1, 0));
    pages = DiscoverMods();
    assert(pages[0].fields.front().saved == 1 && pages[0].fields.back().saved == 0);
    assert(!Commit(pages[0], maxSettings, 0) && Read(values) == good);
    Write("../Long/settings.json", longPage(maxSettings + 1));
    assert(Load(restart) && restart.id == L"sample");
    assert(fs::create_directory("../Other"));
    assert(fs::create_directory("../Broken"));
    Write("../Broken/settings.json", "{");
    auto other = sample;
    other.replace(other.find("sample"), 6, "EXAMPLE.alpha");
    other.replace(other.find("Sample Mod"), 10, "alpha Mod");
    other.insert(1, R"("author":"Test","version":"2","icon":"camera","banner":true,)");
    Write("../Other/settings.json", other);
    auto mods = DiscoverMods();
    assert(mods.size() == 2 && mods.front().id == L"example.alpha" && mods.back().id == L"sample");
    assert(mods[0].icon == L"camera" && mods[0].version == L"2" && mods[0].author == L"Test");
    assert(mods[0].banner && ReadBanner(mods[0]).empty());
    Write("../Other/banner.png", "bad");
    assert(ReadBanner(mods[0]).empty());
    assert(mods[0].fields[0].saved == 1 && mods[1].fields[0].saved == 0);
    assert(Commit(mods[0], 1, 4) && Read(values) == good);
    assert(DiscoverMods().front().fields[1].saved == 4);
    assert(RestoreAllDefaults(mods[0]) && Read(values) == good);
    assert(DiscoverMods().front().fields[1].saved == 5);
    Write(ValuesFile(GameBin(), L"example.alpha", false), "{");
    assert(Load(restart) && restart.id == L"sample");
    Write(ValuesFile(GameBin(), L"example.alpha", false), "{}");
    other.replace(other.find("EXAMPLE.alpha"), 13, "SAMPLE");
    Write("../Other/settings.json", other);
    assert(DiscoverMods().empty());
    assert(!Commit(mods[0], 0, 0));
    assert(Read(values) == good);
    std::puts("Discovery, metadata, isolation, collisions, and invalid banner fallback passed");
    std::puts("Sample manifest, bounds, cancel, persistence, and invalid inputs passed");
}
