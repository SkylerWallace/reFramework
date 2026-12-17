#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>
#include "PartyInput.h"
#include "Startup.h"
#include "ReunionOptions.h"
#include "Blueprints.h"
#include "BlueprintConfig.h"
#include "BlueprintSettings.h"
#include "Widgets.h"
#include "Settings.h"
#include "Management.h"
#include "Layouts.h"
#include "rebirth_addr.h"
#include <cstring>
#include "SharedLists.h"
#include "../sdk/BlueprintConfig.h"
#include "PluginContext.h"
#include <list>

namespace settings::ui {
namespace {
// Synchronous, game thread only. The engine owns the resulting actor.
// Retained identities are weak. Check the live object, class, and generated
// instance name before every later dispatch.
struct StringView { const wchar_t* data; int count,capacity; };
struct SoftPath { uint64_t asset; StringView subpath; };
struct SoftClass { uint8_t weak[16]; SoftPath path; };
struct Transform {
    float rotation[4]={0,0,0,1};
    float translation[4]{};
    float scale[4]={1,1,1,0};
};
struct Begin {
    Obj world{}, type{};
    Transform transform;
    uint8_t collision=1; // AlwaysSpawn
    uint8_t padding[7]{};
    Obj owner{}, actor{};
};
struct Finish { Obj actor{},padding{}; Transform transform; Obj result{}; };
static_assert(sizeof(SoftClass)==40 && sizeof(Begin)==88 && sizeof(Finish)==72);

Obj Default(const char* type,const char* name) {
    int32_t cursor=0;
    return rebirth_addr::live_find_instance(type,name,cursor);
}

bool Failed(const char* step) {
    Trace("Blueprint unavailable step=%s",step);
    return false;
}

Obj LoadClass(const std::wstring& path,bool isClass=true,const char* assetType="PrimaryDataAsset") {
    constexpr auto library="KismetSystemLibrary";
    auto system=Default(library,"Default__KismetSystemLibrary");
    if (!system) { Failed("system"); return 0; }
    auto count=static_cast<int>(path.size()+1);
    struct { StringView input; SoftPath value; } make{{path.c_str(),count,count},{}};
    if (!Invoke(system,library,isClass ? "MakeSoftClassPath" : "MakeSoftObjectPath",&make,sizeof make) ||
        !make.value.asset || make.value.subpath.count) {
        Failed("MakeSoftClassPath"); return 0;
    }
    struct { SoftPath path; SoftClass value; } convert{make.value,{}};
    if (!Invoke(system,library,isClass ? "Conv_SoftClassPathToSoftClassRef" : "Conv_SoftObjPathToSoftObjRef",&convert,sizeof convert) ||
        convert.value.path.asset!=make.value.asset) {
        Failed("SoftClassReference"); return 0;
    }
    struct { SoftClass input; Obj value; } load{convert.value,0};
    if (!Invoke(system,library,isClass ? "LoadClassAsset_Blocking" : "LoadAsset_Blocking",&load,sizeof load) ||
        !IsA(load.value,isClass ? "BlueprintGeneratedClass" : assetType)) {
        Failed("LoadClassAsset_Blocking"); return 0;
    }
    return load.value;
}
 
using Event=blueprint::Event;
struct Identity {
    Obj address{}, type{};
    std::string name;
    bool Live() const { return ScriptActor(address,type,name); }
};
struct Hosted {
    mcm::Mod mod;
    Identity actor;
    Obj state{}, pawn{};
    std::string stateName,pawnName;
    bool Alive() const { return actor.Live(); }
    bool Call(Event event,bool* answer=nullptr) const {
        return Alive() && ScriptEvent(actor.address,event,false,answer);
    }
    void Stop() {
        if (Alive()) {
            if (blueprint::Has(mod.manager.events,Event::Shutdown)) Call(Event::Shutdown);
            if (Alive()) Invoke(actor.address,"Actor","K2_DestroyActor",nullptr,0);
        }
        actor={};
    }
};
std::list<Hosted>& Actors() {
    static std::list<Hosted> hosted;
    return hosted;
}
bool visiting{};

Obj GameState(Obj context) {
    struct { Obj context, state; } args{context,0};
    auto library=Default("GameplayStatics","Default__GameplayStatics");
    if (!library || !Invoke(library,"GameplayStatics","GetGameState",&args,sizeof args) ||
        !IsA(args.state,"GameStateBase")) return 0;
    return args.state;
}

void Character(Hosted& entry,Obj context) {
    if (!entry.Alive() || !blueprint::Has(entry.mod.manager.events,Event::OnNewChar)) return;
    auto library=Default("GameplayStatics","Default__GameplayStatics");
    struct { Obj context; int index,padding; Obj pawn; } args{context,0,0,0};
    if (!library || !Invoke(library,"GameplayStatics","GetPlayerPawn",&args,sizeof args) ||
        !IsA(args.pawn,"Pawn")) return;
    std::string name=Name(args.pawn);
    if (entry.pawn==args.pawn && entry.pawnName==name) return;
    Obj old=IsA(entry.pawn,"Pawn") && entry.pawnName==Name(entry.pawn) ? entry.pawn : 0;
    entry.pawn=args.pawn;
    entry.pawnName=name;
    ScriptEvent(entry.actor.address,Event::OnNewChar,false,nullptr,old,args.pawn);
}

bool SpawnActor(Hosted& entry,Obj context,bool defer=false) {
    const auto& mod=entry.mod;
    const auto& actor=mod.manager.actor;
    auto root=std::filesystem::path(mod.folder).filename().wstring();
    auto path=L"/"+root+L"/"+actor+L"."+actor+L"_C";
    Trace("Blueprint loading id=%ls class=%ls",mod.id.c_str(),path.c_str());
    auto type=LoadClass(path);
    if (!type || !ActorClass(type,path)) return Failed("actor identity");
    auto gameplay=Default("GameplayStatics","Default__GameplayStatics");
    if (!gameplay || !rebirth_addr::live_object_valid(context)) return Failed("world context");
    alignas(16) Begin begin;
    begin.world=context;
    begin.type=type;
    if (!Invoke(gameplay,"GameplayStatics","BeginDeferredActorSpawnFromClass",&begin,sizeof begin)
        || !IsA(begin.actor,"Actor")) return Failed("begin spawn");
    alignas(16) Finish finish;
    finish.actor=begin.actor;
    if (!Invoke(gameplay,"GameplayStatics","FinishSpawningActor",&finish,sizeof finish) ||
        finish.result!=begin.actor || !IsA(finish.result,"Actor")) return Failed("finish spawn");
    entry.actor={finish.result,type,Name(finish.result)};
    Trace("Blueprint spawned id=%ls class=%s instance=%s",mod.id.c_str(),ClassName(finish.result),Name(finish.result));
    for (auto event : mod.manager.events) if (!entry.Alive() ||
            !ScriptEvent(finish.result,event,true)) {
        Trace("Blueprint signature unavailable id=%ls event=%s",mod.id.c_str(),blueprint::names[unsigned(event)]);
        if (entry.Alive()) Invoke(finish.result,"Actor","K2_DestroyActor",nullptr,0);
        entry.actor={};
        return false;
    }
    if (defer) return entry.Alive();
    if (mod.manager.settingsFunction && (!entry.Alive() || !ScriptSettings(entry.actor.address,mod))) {
        Trace("Blueprint settings unavailable id=%ls",mod.id.c_str());
        if (entry.Alive()) Invoke(entry.actor.address,"Actor","K2_DestroyActor",nullptr,0);
        entry.actor={};
        return false;
    }
    if (!blueprint::Initialize(mod.manager.events,[&](Event e,bool* result) { return entry.Call(e,result); })) {
        entry.Stop();
        return false;
    }
    Character(entry,context);
    return entry.Alive();
}

// Use the independent provider's Kismet API, or the narrow, verified
// asset adapter for Get Lei'd under original Reunion.
struct ClientSettings {
    uint64_t registration{};
    bool original{};
    Obj loader{},config{};
    std::string loaderName,configName;
    std::vector<uint64_t> keys;

    bool Valid(uint32_t count) const {
        return count==keys.size() && (original ? count==reunion::count :
            IsA(loader,"BP_FF7RModLoader_C") && loaderName==Name(loader)) &&
            IsA(config,"PDA_ModConfig_C") && configName==Name(config);
    }
    static int Read(void* p,RF_BPValue* values,uint32_t count) {
        const auto& self=*static_cast<ClientSettings*>(p);
        if (!self.Valid(count)) return 0;
        if (self.original) {
            uint8_t flags[reunion::count]{};
            if (!OriginalOptions(self.config,self.keys,flags,false)) return 0;
            for (size_t i=0;i<count;++i) values[i]={RF_BP_BOOL,int(flags[i])};
            return 1;
        }
        for (size_t i=0;i<count;++i) {
            bool value=false;
            if (!LegacyBoolean(self.loader,self.config,self.keys[i],false,value)) return 0;
            values[i]={RF_BP_BOOL,int(value)};
        }
        return 1;
    }
    static int Apply(void* p,const RF_BPValue* values,uint32_t count) {
        const auto& self=*static_cast<ClientSettings*>(p);
        if (!self.Valid(count)) return 0;
        for (size_t i=0;i<count;++i)
            if (values[i].type!=RF_BP_BOOL || unsigned(values[i].number)>1) return 0;
        if (self.original) {
            uint8_t flags[reunion::count]{};
            for (size_t i=0;i<count;++i) flags[i]=uint8_t(values[i].number);
            return OriginalOptions(self.config,self.keys,flags,true);
        }
        for (size_t i=0;i<count;++i) {
            bool value=values[i].number!=0;
            if (!LegacyBoolean(self.loader,self.config,self.keys[i],true,value)) return 0;
        }
        return 1;
    }
    void Disconnect() {
        if (registration) RF_GetBlueprintConfig(1)->unregisterProvider(registration);
        registration=0;
        keys.clear();
    }
    void Connect(Obj owner,Obj data,Obj meta,const wchar_t* plugin,std::initializer_list<const wchar_t*> known={}) {
        auto defaults=mcm::ExtractClientDefaults(plugin);
        defaults.thumbnail=LegacyThumbnail(meta);
        if (defaults.thumbnail) defaults.textureName=Name(defaults.thumbnail);
        // Preserve existing file order and the shortcut key at index zero.
        // Additional reviewed clients use their own typed Boolean keys.
        std::vector<const wchar_t*> labels(known);
        if (labels.empty()) {
            for (const auto& option : defaults.data.options) {
                if (option.kind==mcm::BlueprintKind::Boolean) labels.push_back(option.id.c_str());
            }
        }
        if (labels.empty() || labels.size()>mcm::maxSettings) return;
        loader=owner;
        config=data;
        if (owner) loaderName=Name(owner);
        configName=Name(data);
        std::vector<RF_BPField> fields;
        auto library=Default("KismetStringLibrary","Default__KismetStringLibrary");
        for (auto label : labels) {
            auto size=int(std::wcslen(label)+1);
            struct { StringView text; uint64_t name; } key{{label,size,size},0};
            if (!Invoke(library,"KismetStringLibrary","Conv_StringToName",&key,sizeof key) || !key.name) return;
            keys.push_back(key.name);
            fields.push_back({label,RF_BP_BOOL,0,nullptr});
        }
        RF_BPProvider provider{sizeof provider,plugin,uint32_t(fields.size()),fields.data(),this,Read,Apply};
        registration=defaults.config.empty() ? RF_GetBlueprintConfig(1)->registerProvider(&provider)
                                             : mcm::RegisterClientConfig(&provider,defaults);
        Trace("Blueprint live settings plugin=%ls count=%zu ready=%d",plugin,fields.size(),!!registration);
    }
};

// Reuse the original client's DA_ModConfig without starting a second
// loader or actor. Rebind on travel after Reunion restores its settings.
struct OriginalClient {
    ClientSettings page;
    Obj state{};
    std::string world;
    bool attempted{};

    void Visit(Obj context) {
        if (mcm::startup::Safe()) return;
        static const bool supported=mcm::OriginalLeidPair();
        if (!supported) return;
        const auto current=GameState(context);
        const std::string name=current ? Name(current) : "";
        if (attempted && current==state && world==name && (!page.registration || page.Valid(reunion::count))) return;
        page.Disconnect();
        state=current;
        world=name;
        attempted=true;
        if (InspectDresscode(context)==DresscodeState::NoReunion) return;
        const auto config=LoadClass(L"/GetLeid/MetaData/DA_ModConfig.DA_ModConfig",false);
        if (!config) return;
        page.original=true;
        page.Connect(0,config,0,L"GetLeid");
        Trace("Reunion original settings GetLeid ready=%d",!!page.registration);
    }
};
thread_local OriginalClient original;

// One registry per world. The extension belongs to the command client.
// Every client must register before the first PostInit callback.
struct PartyHost {
    Hosted commands;
    std::list<Hosted> clients;
    bool ClientsAlive() const {
        for (const auto& client : clients) if (!client.Alive()) return false;
        return commands.Alive();
    }
    blueprint::CommandLookup lookup;
    ClientSettings commandSettings;
    std::list<ClientSettings> clientSettings;
    Obj loader{},state{};
    std::string name,world;
    mcm::Mod package;
    unsigned lastStatus{~0u};
    Obj fieldMenu{},fieldController{};
    std::string menuName,controllerName;

    using Input=blueprint::PartyInput;
    Input input;
    UINT_PTR timer{};
    decltype(&XInputGetState) readPad{};
    uint64_t reconnect{};
    Obj priorMenu{};
    static void CALLBACK Poll(HWND,UINT,UINT_PTR,DWORD);

    void StartInput() {
        input.Reset();
        if (timer) return;
        // Only use Rebirth's existing XInput module. No new loader or simulated keys.
        auto module=GetModuleHandleW(L"xinput1_3.dll");
        if (module) readPad=reinterpret_cast<decltype(readPad)>(GetProcAddress(module,"XInputGetState"));
        if (readPad) timer=SetTimer(nullptr,0,16,Poll);
        Trace("Blueprint field controller available=%d",!!timer);
    }

    bool CurrentField() const {
        return ClientsAlive() && IsA(fieldMenu,"EndFieldCommandMenu") &&
            menuName==Name(fieldMenu) && IsA(fieldController,"PlayerController") &&
            controllerName==Name(fieldController) && state && GameState(fieldMenu)==state &&
            world==Name(state) && Property(commands.actor.address,"Command Menu Cache");
    }

    bool FreeRoam() const {
        uint8_t field{},closed{},during{},battle{};
        auto map=Default("EndFieldAPI","Default__EndFieldAPI");
        auto menu=Default("EndMenuAPI","Default__EndMenuAPI");
        auto combat=Default("EndBattleAPI","Default__EndBattleAPI");
        const bool checked=Invoke(map,"EndFieldAPI","IsEnableFieldFullScreenMainMenu",&field,1) &&
            Invoke(menu,"EndMenuAPI","IsPauseMenuClosed",&closed,1) &&
            Invoke(map,"EndFieldAPI","IsDuringBattle",&during,1) &&
            Invoke(combat,"EndBattleAPI","IsInBattle",&battle,1);
        if (Input::CanOpen(checked,field,closed,during,battle)) return true;
        Trace("Blueprint shortcut blocked checked=%d field=%d closed=%d during=%d battle=%d",
              checked,field,closed,during,battle);
        return false;
    }

    void ReadShortcut() {
        const auto now=GetTickCount64();
        DWORD process{};
        GetWindowThreadProcessId(GetForegroundWindow(),&process);
        if (process!=GetCurrentProcessId() || now<reconnect) return input.Reset();
        XINPUT_STATE pad{};
        if (readPad(0,&pad)!=ERROR_SUCCESS) {
            reconnect=now+1000;
            return input.Reset();
        }
        using Buttons=Input::Buttons;
        Buttons buttons=Buttons::Other;
        switch (pad.Gamepad.wButtons) {
            case 0: buttons=Buttons::Neutral; break;
            case XINPUT_GAMEPAD_A: buttons=Buttons::OnlyA; break;
            case XINPUT_GAMEPAD_X: buttons=Buttons::OnlyX; break;
            case XINPUT_GAMEPAD_LEFT_SHOULDER: buttons=Buttons::Shoulder; break;
            case XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_A: buttons=Buttons::Confirm; break;
            case XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_X: buttons=Buttons::Square; break;
        }
        const auto action=input.Sample(buttons,now);
        if (action==Input::Action::None) return;
        if (!CurrentField()) {
            Trace("Blueprint shortcut inactive field");
            return input.Reset();
        }
        const Obj actor=commands.actor.address;
        if (!CommandMenuClosed(actor)) {
            Trace("Blueprint shortcut existing menu");
            return input.Reset();
        }
        if (action!=Input::Action::Open) {
            bool square=false;
            if (!commandSettings.Valid(2) || !LegacyBoolean(loader,commandSettings.config,
                    commandSettings.keys.front(),false,square)) return input.Reset();
            if (!Input::MatchesShortcut(action,square)) {
                Trace("Blueprint shortcut alternate=%d",square);
                return input.Reset();
            }
            priorMenu=Property(actor,"ModdedCommandMenu");
            return;
        }
        if (priorMenu==Property(actor,"ModdedCommandMenu") && FreeRoam())
            Trace("Blueprint controller command opened=%d",OpenCommandMenu(actor));
    }

    void EnterField(Obj context) {
        if (!commands.Alive() || !IsA(context,"EndFieldCommandMenu")) return;
        struct { Obj context; int index,pad; Obj controller; } player{context,0,0,0};
        auto game=Default("GameplayStatics","Default__GameplayStatics");
        if (!Invoke(game,"GameplayStatics","GetPlayerController",&player,sizeof player) ||
            !IsA(player.controller,"PlayerController")) return;
        if (context==fieldMenu && menuName==Name(context) && player.controller==fieldController &&
            controllerName==Name(player.controller) && Property(commands.actor.address,"Command Menu Cache")) return;
        if (!VerifyCommandLookup(commands.actor.address,Property(commands.actor.address,"Extension")) ||
            !CacheCommandMenus(commands.actor.address,player.controller)) return;
        fieldMenu=context;
        fieldController=player.controller;
        controllerName=Name(fieldController);
        menuName=Name(context);
        StartInput();
    }

    // Observe actual field bindings instead of inferring readiness from
    // actor construction. Log only transitions on native menu refresh.
    void InspectField() {
        unsigned status{};
        if (commands.Alive()) {
            auto actor=commands.actor.address;
            status=1;
            uint8_t tick{};
            if (Invoke(actor,"Actor","IsActorTickEnabled",&tick,1) && tick) status|=2;
            if (IsA(Property(actor,"Extension"),"BP_ModToolsAPIExtension_C")) status|=4;
            if (IsA(Property(actor,"ModdedCommandMenu"),"UserWidget")) status|=8;
            if (Property(actor,"Command Menu Cache")) status|=16;
        }
        if (status==lastStatus) return;
        lastStatus=status;
        Trace("Blueprint commands alive=%d tick=%d extension=%d menu=%d field=%d",
              !!(status&1),!!(status&2),!!(status&4),!!(status&8),!!(status&16));
    }

    bool BindExtension(Obj widget) {
        auto actor=commands.actor.address;
        if (!commands.Alive() || !IsA(widget,"BP_ModToolsAPIExtension_C")) return false;
        auto previous=Property(actor,"Extension");
        if (previous) return previous==widget;
        auto strings=Default("KismetStringLibrary","Default__KismetStringLibrary");
        struct { StringView text; uint64_t name; } key{{L"Extension",10,10},0};
        if (!Invoke(strings,"KismetStringLibrary","Conv_StringToName",&key,sizeof key) || !key.name)
            return false;
        auto system=Default("KismetSystemLibrary","Default__KismetSystemLibrary");
        struct { Obj owner; uint64_t field; Obj value; } assign{actor,key.name,widget};
        return Invoke(system,"KismetSystemLibrary","SetObjectPropertyByName",&assign,sizeof assign) &&
            Property(actor,"Extension")==widget;
    }

    void LeaveField() {
        if (timer) KillTimer(nullptr,timer);
        timer=0;
        input.Reset();
        fieldMenu=fieldController=priorMenu=0;
        reconnect=0;
    }

    void Stop() {
        LeaveField();
        lastStatus=~0u;
        for (auto& settings : clientSettings) settings.Disconnect();
        clientSettings.clear();
        commandSettings.Disconnect();
        for (auto it=clients.rbegin();it!=clients.rend();++it) it->Stop();
        clients.clear();
        commands.Stop();
        DisconnectCommandLookup(lookup);
        if (IsA(loader,"BP_FF7RModLoader_C") && name==Name(loader))
            Invoke(loader,"Widget","RemoveFromParent",nullptr,0);
        loader=0;
    }
    bool Attach(Hosted& entry,const wchar_t* plugin,const wchar_t* actor,Obj context,unsigned count) {
        entry.mod.id=plugin;
        entry.mod.folder=plugin;
        entry.mod.manager.actor=actor;
        entry.mod.manager.events={Event::PostGameInstanceInit,Event::PostInit,Event::LoadData,
                                  Event::BindEvents,Event::Activate,Event::Shutdown};
        auto root=L"/"+std::wstring(plugin)+L"/MetaData/";
        auto config=LoadClass(root+L"DA_ModConfig.DA_ModConfig",false);
        auto meta=LoadClass(root+L"DA_ModMetaData.DA_ModMetaData",false);
        if (!config || !meta) return Failed("client metadata");
        auto library=Default("KismetStringLibrary","Default__KismetStringLibrary");
        int size=int(std::wcslen(plugin)+1);
        struct { StringView text; uint64_t name; } key{{plugin,size,size},0};
        if (!Invoke(library,"KismetStringLibrary","Conv_StringToName",&key,sizeof key) || !key.name)
            return Failed("plugin name");
        if (!SpawnActor(entry,context,true)) return false;
        if (!RegisterLegacy(loader,entry.actor.address,config,meta,key.name,count))
            return Failed("client registration");
        if (count==1) commandSettings.Connect(loader,config,meta,plugin,{L"SquareMenuTrigger",L"ActiveIsDefault"});
        else if (!std::wcscmp(plugin,L"PartyModMenu")) clientSettings.emplace_back().Connect(loader,config,meta,plugin,
            {L"MemberControl",L"OverrideOptions",L"DebugOptions",L"BrokenOptions"});
        else clientSettings.emplace_back().Connect(loader,config,meta,plugin);
        return true;
    }

    bool Launch(Obj context) {
        // Only the inspected command menu beta uses the cast result
        // solely as a world context. Never adapt an unknown client cook.
        const auto end=mcm::GameBin().parent_path().parent_path();
        const auto content=end/L"Mods/FF7RModToolsAPI/Content/Paks/WindowsNoEditor";
        if (mcm::Digest(content/L"FF7RModToolsAPIEnd-WindowsNoEditor.ucas")!=
            L"6f7722a5208cfef5ea90c82cdaf30c737f9976cae1d866c62f1c40c2d9d3bbd4")
            return Failed("command menu client version");
        // Automatic groups repeat ownership verification in BlueprintDigest
        // immediately before launch. The original manifest path still needs it.
        if (package.manager.reunion.empty() && !mcm::PartyPackagesExclusive(end))
            return Failed("party archive ownership");
        state=GameState(context);
        if (state) world=Name(state);
        auto game=Default("GameplayStatics","Default__GameplayStatics");
        struct { Obj context,instance; } instance{context,0};
        if (!Invoke(game,"GameplayStatics","GetGameInstance",&instance,sizeof instance) ||
            std::strcmp(ClassName(instance.instance),"EndGameInstance")) return Failed("stock game instance");
        int32_t cursor=0;
        if (rebirth_addr::live_find_instance("BP_FF7RModLoader_C",nullptr,cursor))
            return Failed("existing loader");
        struct { Obj context; int index,pad; Obj controller; } controller{context,0,0,0};
        if (!Invoke(game,"GameplayStatics","GetPlayerController",&controller,sizeof controller) ||
            !IsA(controller.controller,"PlayerController")) return Failed("player controller");
        auto type=LoadClass(L"/FF7RML/ModLoaders/BP_FF7RModLoader.BP_FF7RModLoader_C");
        if (!type || type!=rebirth_addr::live_find_class("BP_FF7RModLoader_C")) return Failed("provider identity");
        auto factory=Default("WidgetBlueprintLibrary","Default__WidgetBlueprintLibrary");
        struct { Obj context,type,owner,widget; } make{context,type,controller.controller,0};
        if (!Invoke(factory,"WidgetBlueprintLibrary","Create",&make,sizeof make) ||
            !IsA(make.widget,"BP_FF7RModLoader_C")) return Failed("create loader");
        loader=make.widget;
        name=Name(loader);
        int z=-1;
        if (!Visibility(loader,1) || !Invoke(loader,"UserWidget","AddToViewport",&z,sizeof z))
            return Failed("retain loader");
        Trace("Blueprint provider created class=%s",ClassName(loader));
        const auto plan=package.manager.reunion.empty() ? blueprint::PartyClients() : package.manager.reunion;
        if (plan.front().plugin!=L"FF7RModToolsAPI") return Failed("missing command client");
        std::vector<Hosted*> registered;
        for (const auto& client : plan) {
            auto& target=registered.empty() ? commands : clients.emplace_back();
            if (!Attach(target,client.plugin.c_str(),client.actor.c_str(),context,
                        static_cast<unsigned>(registered.size()+1))) return false;
            registered.push_back(&target);
            Trace("Blueprint registered client=%ls count=%zu",client.plugin.c_str(),registered.size());
        }
        constexpr auto child="BP_ModToolsAPIExtension_C";
        auto extension=LoadClass(L"/FF7RModToolsAPI/BP_ModToolsAPIExtension.BP_ModToolsAPIExtension_C");
        if (!extension || extension!=rebirth_addr::live_find_class(child)) return Failed("extension identity");
        make.type=extension;
        make.widget=0;
        if (!Invoke(factory,"WidgetBlueprintLibrary","Create",&make,sizeof make) ||
            !BindExtension(make.widget)) return Failed("command menu extension");
        if (!ConnectCommandLookup(lookup,instance.instance)) return Failed("command menu lookup binding");
        if (!RegisterExtension(loader,make.widget) || !VerifyCommandLookup(commands.actor.address,make.widget))
            return Failed("command menu lookup verification");
        if (!blueprint::ActivateClients(registered.size(),[&](size_t i,Event event) {
                return registered[i]->Call(event);
            }) || !ClientsAlive()) return Failed("client activation");
        if (registered.size()==2 && plan[1].plugin==L"PartyModMenu") Trace("Blueprint legacy pair activated clients=2");
        else Trace("Blueprint legacy group activated clients=%zu",registered.size());
        return true;
    }
};
PartyHost& Party() {
    static PartyHost host;
    return host;
}

bool OfferWidget(Hosted& entry) {
    if (!blueprint::Has(entry.mod.manager.events,Event::OpenWidget)) return true;
    auto api=RF_GetLists(RF_LISTS_V1);
    if (!api) return false;
    mcm::PluginContext registration(entry.mod);
    RF_ListItem row{L"open",entry.mod.name.c_str(),L"",entry.mod.description.c_str(),0,0};
    RF_ListSpec spec{sizeof spec,RF_PARTY_LIST,&row,1,
        [](void* user,int,const wchar_t*) -> int {
            auto& owner=*static_cast<Hosted*>(user);
            bool opened=false;
            return owner.Call(Event::OpenWidget,&opened) && opened ? RF_CLOSE_LIST : RF_KEEP_OPEN;
        },&entry};
    if (!api->attach(&spec)) return false;
    registration.Commit();
    return true;
}

struct VisitScope {
    VisitScope() { visiting=true; }
    ~VisitScope() { visiting=false; }
};
// Keep a process-effective snapshot for the next world. Never redirect an
// edit to a replacement package with the same ID or expose pending values.
void SettingsChanged(const mcm::Mod& page) {
    if (visiting) return;
    VisitScope lock;
    for (auto& entry : Actors()) {
        auto& mod=entry.mod;
        if (!mod.manager.settingsFunction || mod.id!=page.id || mod.folder!=page.folder ||
            mod.manager.digest!=page.manager.digest || mod.manager.first!=page.manager.first) continue;
        if (!blueprint::UpdateLiveInputs(mod,page)) {
            Trace("Blueprint settings snapshot rejected id=%ls",mod.id.c_str());
            return;
        }
        if (entry.Alive() && !ScriptSettings(entry.actor.address,mod))
            Trace("Blueprint live settings declined id=%ls",mod.id.c_str());
        return;
    }
}

// Windows delivers this timer on the thread that entered the field.
// Keep Unreal dispatch synchronous and reject nested world notifications.
void CALLBACK PartyHost::Poll(HWND,UINT,UINT_PTR id,DWORD) {
    auto& host=Party();
    if (!id || host.timer!=id || visiting) return;
    VisitScope guard;
    try { host.ReadShortcut(); }
    catch (...) { host.input.Reset(); }
}
}

Obj LoadMenuSprite(const wchar_t* path) {
    return LoadClass(path,false,"PaperSprite");
}

bool StartBlueprintActor(const mcm::Mod& mod,Obj context) {
    if (visiting) return false;
    VisitScope lock;
    if (mod.manager.legacyParty) {
        auto& host=Party();
        if (host.loader) return false;
        host.package=mod;
        try { if (host.Launch(context)) return true; } catch (...) {}
        host.Stop();
        host.package={};
        return false;
    }
    if (mod.manager.settingsFunction) mcm::blueprintSettingsChanged=SettingsChanged;
    auto& actors=Actors();
    for (const auto& entry : actors) if (entry.mod.id==mod.id) return false;
    auto& entry=actors.emplace_back();
    try {
        entry.mod=mod;
        if (mod.manager.followWorld) {
            entry.state=GameState(context);
            if (entry.state) entry.stateName=Name(entry.state);
        }
        if (SpawnActor(entry,context) && OfferWidget(entry)) return true;
    } catch (...) { Trace("Blueprint initialization failed"); }
    entry.Stop();
    actors.pop_back();
    return false;
}

void VisitBlueprintWorld(Obj context) noexcept {
    if (visiting || !context) return;
    VisitScope lock;
    LiveField(context);
    try {
        auto& party=Party();
        if (!party.loader) original.Visit(context);
        Obj state{};
        if (party.loader) {
            state=GameState(context);
            if (state && (party.state!=state || party.world!=Name(state))) {
                party.Stop();
                bool restored{};
                try {
                    restored=mcm::BlueprintDigest(party.package)==party.package.manager.digest && party.Launch(context);
                } catch (...) {}
                if (!restored) {
                    party.Stop();
                    Trace("Blueprint provider unavailable after travel");
                }
            }
            if (party.loader) {
                if (IsA(context,"EndStartMenu")) party.LeaveField();
                else party.EnterField(context);
                party.InspectField();
            }
        }
        if (Actors().empty()) return;
        for (auto& entry : Actors()) {
            if (!entry.mod.manager.followWorld) continue;
            if (!state) state=GameState(context);
            if (!state) return;
            std::string name=Name(state);
            if (state!=entry.state || name!=entry.stateName) {
                // A disposed world owns cleanup of its old actor. Never
                // issue calls on an object removed from the live registry.
                entry.Stop();
                entry.state=state;
                entry.stateName=name;
                entry.pawn=0;
                if (mcm::BlueprintDigest(entry.mod)!=entry.mod.manager.digest || !SpawnActor(entry,context))
                    Trace("Blueprint unavailable in new world id=%ls",entry.mod.id.c_str());
            } else Character(entry,context);
        }
    } catch (...) { Trace("Blueprint world notification unavailable"); }
}

void StopBlueprintActors() noexcept {
    if (visiting) return;
    VisitScope lock;
    original.page.Disconnect();
    try { Party().Stop(); } catch (...) { Trace("Blueprint provider teardown failed"); }
    auto& actors=Actors();
    for (auto it=actors.rbegin();it!=actors.rend();++it) {
        try {
            if (mcm::removeActions) mcm::removeActions(it->mod.id);
            it->Stop();
        } catch (...) { Trace("Blueprint shutdown failed"); }
    }
    mcm::blueprintSettingsChanged=nullptr;
    actors.clear();
}
}
