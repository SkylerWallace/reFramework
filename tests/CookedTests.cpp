#include "../tools/Cooked.h"
#include "Management.h"
#include "ManagedMerge.h"
#include "Layouts.h"
namespace settings { void Trace(const char*, ...) {} }
#include <algorithm>
#include <fstream>
#include <iostream>

using namespace cooked;
namespace {
constexpr auto Table="PlayerParameter";
// A one-row frozen image. The FString points backward, as in the
// shared effect and sound names in the real CharaSpec export.
Bytes Fixture(int power,int cost,char effect,bool modern=true) {
    Bytes d(64);
    for (std::string s : {"/Game/DataObject/Resident/PlayerParameter",Table,
                          "Row","Power","Cost","Effect_Array"}) {
        d.push_back(0);
        d.push_back(uint8_t(s.size()));
        d.insert(d.end(),s.begin(),s.end());
    }
    Set(d,16,modern ? 8192 : 0);
    Set(d,24,64); Set(d,28,d.size()-64); Set(d,32,d.size()); Set(d,36,56);
    auto entry=d.size()+56, body=entry+72+32+4;
    d.resize(body+32+208+76);
    Set(d,40,entry); Set(d,44,entry); Set(d,48,entry+72); Set(d,52,body-4); Set(d,56,4);
    Set(d,entry+8,d.size()-body,8); Set(d,entry+16,1);
    Set(d,body+(modern ? 6 : 12),208);
    auto start=body+32;
    auto array=[&](size_t pos,size_t dest,size_t n) {
        Set(d,start+pos,(dest-pos)*2+1,8);
        Set(d,start+pos+8,n); Set(d,start+pos+12,n);
    };
    array(0,88,1); array(56,112,3); array(72,148,1);
    Set(d,start+120,7); Set(d,start+132,7); Set(d,start+144,10);
    Set(d,start+148,power); Set(d,start+152,cost);
    array(156,184,1); array(184,176,2);
    Set(d,start+176,effect,2);
    auto footer=start+208;
    Set(d,footer+8,4);
    for (size_t i=0;i<4;++i) {
        auto at=footer+12+16*i;
        Set(d,at,2+i); Set(d,at+8,1); Set(d,at+12,i ? 100+12*i : 88);
    }
    return d;
}

template<class E=std::runtime_error,class F> void Reject(F run,const std::string& reason) {
    try { run(); }
    catch (const E& ex) { Check(std::string(ex.what()).find(reason)!=std::string::npos,ex.what()); return; }
    throw std::runtime_error("Missing rejection for "+reason);
}

void Write(const fs::path& path,const Bytes& data) {
    std::ofstream out(path,std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()),data.size());
    Check(bool(out),"Fixture write failed");
}

void Container(const fs::path& stem, uint64_t id, Bytes data) {
    Bytes toc(144+44+24+66);
    std::copy_n("-==--==--==--==-",16,toc.begin());
    Set(toc,16,2); Set(toc,20,144); Set(toc,24,2); Set(toc,28,2);
    Set(toc,32,12); Set(toc,44,65536); Set(toc,52,1); Set(toc,56,id,8); Set(toc,80,8);
    Set(toc,144,0x35d1508ea572e86bULL,8); toc[155]=2;
    Set(toc,156,id,8); toc[167]=10;
    Set(toc,173,data.size(),5,true); Set(toc,178,65536,5,true); Set(toc,183,1,5,true);
    Set(toc,193,data.size(),3); Set(toc,196,data.size(),3);
    Set(toc,200,data.size(),5); Set(toc,205,1,3); Set(toc,208,1,3);
    auto hash=ChunkHash(data);
    std::copy(hash.begin(),hash.end(),toc.begin()+212);
    data.push_back(99);
    Write(stem.wstring()+L".utoc",toc);
    Write(stem.wstring()+L".ucas",data);
    Write(stem.wstring()+L".pak",{42});
}

void Managed(const fs::path& bin) {
    using namespace settings::mcm;
    const auto end=bin.parent_path().parent_path();
    auto root=bin/"reFramework/Mods", profiles=bin/"reFramework/Merges";
    auto deployed=end/"Content/Paks/~reFramework";
    auto cache=end/"reFramework-merge-cache";
    fs::create_directories(deployed.parent_path());
    Write(bin/"ff7rebirth_.exe",{1});
    for (std::string id : {"main","other"}) {
        fs::create_directories(root/id/"Packages");
        fs::create_directories(profiles/id);
        std::ofstream(root/id/"reFramework.json")
            <<"{\"schema\":2,\"id\":\""<<id<<"\",\"name\":\""<<id
            <<"\",\"description\":\"Merge fixture\",\"management\":{\"type\":\"archive\",\"preserveName\":true}}";
    }
    auto a=root/"main/Packages/Main", b=root/"other/Packages/Other";
    Container(a,1,Fixture(3,2,'A'));
    Container(b,2,Fixture(1,9,'B',false));
    Write(profiles/"main/PlayerParameter.uasset",Fixture(1,2,'A'));
    Write(profiles/"other/PlayerParameter.uasset",Fixture(1,9,'A',false));
    std::wofstream(profiles/"party.txt")<<Digest(bin/"ff7rebirth_.exe")<<L"\nmain\nother\n";
    auto mods=DiscoverMods();
    Check(mods.size()==2 && mods.front().id==L"main","Fixture discovery");
    Check(mods[0].fields[0].saved && mods[1].fields[0].saved,"Local archive defaults");
    mods[1].fields[0].saved=0; // First verify the single-pack case.
    auto primary=Digest(root/"main/Packages/Main.ucas");
    Check(ApplyArchives(bin,mods) && !fs::exists(cache),"Single original");
    mods[1].fields[0].saved=1;
    std::wstring reason;
    Check(CheckArchives(bin,mods,reason),"Merge preflight");
    auto cached=fs::directory_iterator(cache)->path();
    auto receipt=Digest(cached/"verified.txt");
    Check(!receipt.empty() && Digest(deployed/"Main.ucas")==primary,"Preflight affected live files");
    Check(RefreshMerges(bin,mods,reason),"Pending merged deployment missed");
    Check(ApplyArchives(bin,mods) && !RefreshMerges(bin,mods,reason),"Merge deployment");
    auto merged=Digest(deployed/"Main.ucas");
    Check(merged!=primary && merged==Digest(deployed/"Other.ucas") &&
          Digest(cached/"verified.txt")==receipt && fs::exists(deployed/"merged.txt"),"Merge cache");
    auto page=mods;
    AddCompatibilityPage(page,bin);
    auto shows=[&](const wchar_t* status) {
        for (auto& f : page.front().fields)
            if (f.label==L"Data Object merge" && f.choices.front()==status) return true;
        return false;
    };
    Check(shows(L"Deployed"),"Missing deployed status");
    Container(b,2,Fixture(5,9,'B',false));
    Check(!CheckArchives(bin,mods,reason) && reason.find(L"Row / Power")!=reason.npos &&
          !ApplyArchives(bin,mods) && Digest(deployed/"Main.ucas")==merged,"Conflict rollback");
    page=mods;
    AddCompatibilityPage(page,bin);
    Check(shows(L"Blocked"),"Missing conflict status");
    Container(b,2,Fixture(1,9,'C',false));
    Check(RefreshMerges(bin,mods,reason),"Changed mod missed");
    Check(ApplyArchives(bin,mods) && Digest(deployed/"Main.ucas")!=merged,"Stale mod cache");
    Write(profiles/"other/PlayerParameter.uasset",Fixture(1,9,'C',false));
    Check(RefreshMerges(bin,mods,reason) && ApplyArchives(bin,mods) &&
          Digest(deployed/"Main.ucas")==primary,"Changed baseline did not invalidate cache");
    Write(profiles/"other/PlayerParameter.uasset",Fixture(1,9,'A',false));
    Write(bin/"ff7rebirth_.exe",{2});
    Check(!ApplyArchives(bin,mods),"Wrong target build accepted");
    Write(bin/"ff7rebirth_.exe",{1});
    Container(b,2,Fixture(1,9,'B',false));
    Check(ApplyArchives(bin,mods),"Could not restore cached pair");
    Write(cached/"Other.ucas",{0});
    Check(Digest(deployed/"Other.ucas")==merged,"Cache writes affected live data");
    Check(!ApplyArchives(bin,mods),"Changed cache accepted");
    mods[1].fields[0].saved=0;
    Check(ApplyArchives(bin,mods) && Digest(deployed/"Main.ucas")==primary &&
          !fs::exists(deployed/"Other.ucas") && !fs::exists(deployed/"merged.txt"),"Original not restored");
    std::cout<<"Managed merge, conflicts, cache, rollback, and removal passed\n";
}

void Test(const fs::path& root) {
    Check(ChunkHash({})==Bytes{0xaf,0x13,0x49,0xb9,0xf5,0xf9,0xa1,0xa6,0xa0,0x40,
                              0x4d,0xea,0x36,0xdc,0xc9,0x49,0x9b,0xcb,0x25,0xc9},"BLAKE3");
    const auto base=Fixture(1,2,'A'), primary=Fixture(3,2,'A');
    const auto old=Fixture(1,9,'A',false), secondary=Fixture(1,9,'B',false);
    auto merged=MergeTable(Table,base,primary,{{old,secondary}});
    Check(merged.size()>primary.size(),"Expected new FString storage");
    // Reapplying both edits must be a no-op, including the untouched cost.
    Check(MergeTable(Table,base,merged,{{base,Fixture(3,2,'B')}})==merged,"Duplicate change");
    Check(MergeTable(Table,base,merged,{{base,Fixture(1,4,'A')}}).size()==merged.size(),
          "Imported an unrelated older vanilla cost");
    Reject<Conflict>([&]{MergeTable(Table,base,primary,{{base,Fixture(4,2,'A')}});},"Row / Power");
    Reject<Conflict>([&]{MergeTable(Table,base,primary,{{old,Fixture(1,4,'A',false)}});},"Row / Cost");
    Reject([&]{MergeTable(Table,base,primary,{{base,secondary}});},"serialization");
    Reject([&]{MergeTable("CharaSpec",base,primary,{});},"Wrong resident");
    auto differentClass=secondary;
    differentClass[Get(differentClass,44)+32]^=1;
    Reject([&]{MergeTable(Table,base,primary,{{old,differentClass}});},"dependencies");
    auto bad=base;
    Set(bad,Get(bad,52)+4+32+184,999999,8);
    Reject([&]{MergeTable(Table,base,bad,{});},"displacement");

    Check(fs::create_directory(root),"Expected new fixture directory");
    Write(root/"PlayerParameter.uasset",base);
    Write(root/"old.uasset",old);
    Container(root/"Main",1,primary);
    Container(root/"Other",2,secondary);
    std::wstring args[]={L"tool",L"--cooked",root.wstring(),(root/"Output").wstring(),
        (root/"Main.utoc").wstring(),(root/"old.uasset").wstring(),(root/"Other.utoc").wstring()};
    wchar_t* argv[7]{};
    for (int i=0;i<7;++i) argv[i]=args[i].data();
    Check(!Run(7,argv),"Cooked CLI failed");
    Reject([&]{Run(7,argv);},"new output");
    merged.push_back(99);
    for (auto file : {"Main.ucas","Other.ucas"}) {
        std::ifstream in(root/"Output"/file,std::ios::binary);
        Check(Bytes(std::istreambuf_iterator<char>(in),{})==merged,"Unexpected output payload");
    }
    args[3]=(root/"Failed").wstring(); argv[3]=args[3].data();
    auto broken=secondary;
    broken[0]^=1;
    broken.push_back(99);
    Write(root/"Other.ucas",broken);
    Reject([&]{Run(7,argv);},"hash mismatch");
    Check(!fs::exists(args[3]),"Output on failure");
}
}

int wmain(int argc,wchar_t** argv) {
    try {
        Check(argc==2,"Expected fixture directory");
        Test(argv[1]);
        Managed(settings::mcm::GameBin());
        std::cout<<"Cooked Data Object tests passed\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr<<ex.what()<<"\n";
        return 1;
    }
}
