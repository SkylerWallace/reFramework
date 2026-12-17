// Commandlet-only integration test. Exercise actual generated Kismet bytecode in
// a throwaway world. No player save, gameplay map, or installed mod is loaded.

void TestBoolAccess(UObject* Loader, UObject* Config)
{
    auto* Map = FindFProperty<FMapProperty>(Config->GetClass(),TEXT("ModConfiguration"));
    Require(Map != nullptr, TEXT("Option map"));
    FScriptMapHelper Options(Map,Map->ContainerPtrToValuePtr<void>(Config));
    auto* OptionType = CastFieldChecked<FStructProperty>(Map->ValueProp)->Struct;
    auto* Category = FindFProperty<FByteProperty>(OptionType, TEXT("ConfigType_23_EC8F00134F6A3C98CF7F389EC3476448"));
    auto* Label = FindFProperty<FStrProperty>(OptionType, TEXT("Label_25_EEBD9A124261D830D051759B929079D7"));
    auto* Int = FindFProperty<FIntProperty>(OptionType, TEXT("DefaultInt_13_4B75DD0846DBF6567BAED2A5D8A535E2"));
    auto* Bool = FindFProperty<FBoolProperty>(OptionType, TEXT("DefaultBool_11_AB948C2F4B970F5DAF91A78BBDEC0486"));
    Require(Category && Label && Int && Bool, TEXT("Typed option members"));
    const FName Toggle(TEXT("Toggle")), Other(TEXT("Other")), Missing(TEXT("Missing"));
    for (auto Name : {Toggle, Other}) {
        int32 Index = Options.AddDefaultValue_Invalid_NeedsRehash();
        CastFieldChecked<FNameProperty>(Map->KeyProp)->SetPropertyValue(Options.GetKeyPtr(Index),Name);
        auto* Option = Options.GetValuePtr(Index);
        Category->SetPropertyValue_InContainer(Option,Name == Toggle ? 0 : 1);
        Label->SetPropertyValue_InContainer(Option,TEXT("Preserved"));
        Int->SetPropertyValue_InContainer(Option,42);
        Bool->SetPropertyValue_InContainer(Option,false);
    }
    Options.Rehash();
    auto* Getter = Loader->FindFunctionChecked(TEXT("RF_GetBool"));
    auto* Setter = Loader->FindFunctionChecked(TEXT("RF_SetBool"));
    auto Access = [&](FName Key, bool Write, bool Value, bool Found) {
        auto* Method = Write ? Setter : Getter;
        FStructOnScope Frame(Method);
        auto* P = Frame.GetStructMemory();
        FindFProperty<FObjectPropertyBase>(Method,TEXT("Config"))->SetObjectPropertyValue_InContainer(P,Config);
        FindFProperty<FNameProperty>(Method,TEXT("Key"))->SetPropertyValue_InContainer(P,Key);
        auto* Data = FindFProperty<FBoolProperty>(Method,TEXT("Value"));
        if (Write) Data->SetPropertyValue_InContainer(P,Value);
        Loader->ProcessEvent(Method,P);
        if (!Write) {
            auto* Present = FindFProperty<FBoolProperty>(Method,TEXT("Found"));
            Require(Present->GetPropertyValue_InContainer(P) == Found,TEXT("Option presence"));
            if (Found) Require(Data->GetPropertyValue_InContainer(P) == Value,TEXT("Boolean readback"));
        }
    };
    Access(Toggle,false,false,true);
    Access(Toggle,true,true,true);
    Access(Toggle,false,true,true);
    for (auto Name : {Missing,Other}) {
        Access(Name,true,true,false);
        Access(Name,false,false,false);
    }
    Require(Options.Num() == 2,TEXT("Unexpected option insertion"));
    for (auto Name : {Toggle,Other}) {
        const int32 Index = Options.FindMapIndexWithKey(&Name);
        Require(Index != INDEX_NONE,TEXT("Missing original option"));
        const auto* Data = Options.GetValuePtr(Index);
        Require(Bool->GetPropertyValue_InContainer(Data) == (Name == Toggle),TEXT("Option value isolation"));
        Require(Int->GetPropertyValue_InContainer(Data) == 42,TEXT("Integer changed"));
        Require(Label->GetPropertyValue_InContainer(Data) == TEXT("Preserved"),TEXT("Option label changed"));
    }
    Access(Toggle,true,false,true);
    Access(Toggle,false,false,true);
    UE_LOG(LogTemp,Display,TEXT("RFProvider: bool checks passed"));
}

void TestProvider()
{
    FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().SearchAllAssets(true);
    auto Class = [](const TCHAR* Path) {
        UClass* Result = LoadClass<UObject>(nullptr, Path);
        Require(Result != nullptr, Path);
        return Result;
    };
    auto* LoaderClass = Class(TEXT("/FF7RML/ModLoaders/BP_FF7RModLoader.BP_FF7RModLoader_C"));
    auto* ActorClass = Class(TEXT("/FF7RML/Classes/BP_ModActor.BP_ModActor_C"));
    auto* ConfigClass = Class(TEXT("/FF7RML/ModLoaders/Structs/PDA_ModConfig.PDA_ModConfig_C"));
    auto* InfoClass = Class(TEXT("/FF7RML/ModLoaders/Structs/PDA_ModMetaData.PDA_ModMetaData_C"));
    auto* Library = Class(TEXT("/FF7RML/FunctionLibs/BPFL_FF7RModLoader.BPFL_FF7RModLoader_C"));
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    Require(World != nullptr, TEXT("Fixture world"));
    auto* Loader = NewObject<UUserWidget>(World, LoaderClass);
    auto* Actor = World->SpawnActor<AActor>(ActorClass);
    auto* Config = NewObject<UObject>(Loader,ConfigClass);
    auto* Meta = NewObject<UObject>(Loader,InfoClass);
    Require(Actor && Loader && Config && Meta, TEXT("Fixture object construction"));
    TestBoolAccess(Loader,Config);
    const FName Key(TEXT("TestMod"));
    auto* Registration = Loader->FindFunctionChecked(TEXT("RF_Register"));
    Require(Registration->NumParms == 5, TEXT("Expected 5 inputs"));
    FStructOnScope Args(Registration);
    auto* Params = Args.GetStructMemory();
    auto Assign = [](UStruct* Owner, void* Object, const TCHAR* Field, UObject* Value) {
        FindFProperty<FObjectPropertyBase>(Owner,Field)->SetObjectPropertyValue_InContainer(Object,Value);
    };
    auto Read = [](UStruct* Owner, void* Object, const TCHAR* Field) {
        return FindFProperty<FObjectPropertyBase>(Owner,Field)->GetObjectPropertyValue_InContainer(Object);
    };
    Assign(Registration,Params,TEXT("Actor"),Actor);
    Assign(Registration,Params,TEXT("ActorType"),ActorClass);
    Assign(Registration,Params,TEXT("Config"),Config);
    FindFProperty<FNameProperty>(Registration,TEXT("Name"))->SetPropertyValue_InContainer(Params,Key);
    auto Array = [](UStruct* Owner, void* Object, const TCHAR* Name) {
        auto* Prop = FindFProperty<FArrayProperty>(Owner,Name);
        return FScriptArrayHelper(Prop,Prop->ContainerPtrToValuePtr<void>(Object));
    };
    Loader->ProcessEvent(Registration,Params);
    Require(Array(LoaderClass,Loader,TEXT("ModActors")).Num() == 0, TEXT("Incomplete inputs mutated registry"));
    Assign(Registration,Params,TEXT("Meta"),Meta);
    Loader->ProcessEvent(Registration,Params);
    Loader->ProcessEvent(Registration,Params);
    Require(Array(LoaderClass,Loader,TEXT("ModActors")).Num() == 1, TEXT("Actor count"));
    Require(Read(ActorClass,Actor,TEXT("ModLoader")) == Loader, TEXT("Actor.ModLoader"));
    Require(Read(ActorClass,Actor,TEXT("ModConfig")) == Config, TEXT("Actor.ModConfig"));
    Require(FindFProperty<FNameProperty>(ActorClass,TEXT("ModName"))->GetPropertyValue_InContainer(Actor) == Key, TEXT("Actor.ModName"));
    for (auto* MapName : {TEXT("ModConfig"), TEXT("ModMetaData")}) {
        auto* Map = FindFProperty<FMapProperty>(LoaderClass,MapName);
        FScriptMapHelper Values(Map,Map->ContainerPtrToValuePtr<void>(Loader));
        Require(Values.Num() == 1 && Values.FindMapIndexWithKey(&Key) != INDEX_NONE, MapName);
    }
    auto* Get = Loader->FindFunctionChecked(TEXT("GetModExports"));
    FStructOnScope Output(Get);
    Loader->ProcessEvent(Get,Output.GetStructMemory());
    auto Items = Array(Get,Output.GetStructMemory(),TEXT("ModExports"));
    Require(Items.Num() == 1, TEXT("GetModExports count"));
    auto* Exports = FindFProperty<FArrayProperty>(Get,TEXT("ModExports"));
    auto* ObjectType = CastFieldChecked<FObjectPropertyBase>(Exports->Inner);
    auto* Export = ObjectType->GetObjectPropertyValue(Items.GetRawPtr(0));
    Require(Export != nullptr, TEXT("Null export"));
    Require(Read(Export->GetClass(),Export,TEXT("ModLoader")) == Loader, TEXT("Export.ModLoader"));
    Require(FindFProperty<FNameProperty>(Export->GetClass(),TEXT("ModName"))->GetPropertyValue_InContainer(Export) == Key, TEXT("Export.ModName"));
    Require(FindFProperty<FBoolProperty>(Export->GetClass(),TEXT("IsActive"))->GetPropertyValue_InContainer(Export), TEXT("Export.IsActive"));
    Require(Read(Export->GetClass(),Export,TEXT("ModConfig")) == Config, TEXT("Export.ModConfig"));
    auto* Member = FindFProperty<FInterfaceProperty>(Export->GetClass(),TEXT("ModObject"));
    Require(Member->ContainerPtrToValuePtr<FScriptInterface>(Export)->GetObject() == Actor, TEXT("Export.ModObject"));
    auto* SecondActor = World->SpawnActor<AActor>(ActorClass);
    Require(SecondActor != nullptr, TEXT("Second actor"));
    Assign(Registration,Params,TEXT("Actor"),SecondActor);
    FindFProperty<FNameProperty>(Registration,TEXT("Name"))->SetPropertyValue_InContainer(Params,TEXT("SecondMod"));
    Loader->ProcessEvent(Registration,Params);
    FStructOnScope Both(Get);
    Loader->ProcessEvent(Get,Both.GetStructMemory());
    auto Entries = Array(Get,Both.GetStructMemory(),TEXT("ModExports"));
    Require(Entries.Num() == 2, TEXT("Expected two exports"));
    auto Classes = Array(LoaderClass,Loader,TEXT("ModActorClasses"));
    Require(Classes.Num()==2 && ObjectType->GetObjectPropertyValue(Classes.GetRawPtr(0))==ActorClass &&
            ObjectType->GetObjectPropertyValue(Classes.GetRawPtr(1))==ActorClass, TEXT("Class array indices"));
    auto* Other = ObjectType->GetObjectPropertyValue(Entries.GetRawPtr(1));
    Require(Other != nullptr && ObjectType->GetObjectPropertyValue(Entries.GetRawPtr(0)) == Export &&
            Member->ContainerPtrToValuePtr<FScriptInterface>(Other)->GetObject() == SecondActor, TEXT("Export registration order"));
    UE_LOG(LogTemp,Display,TEXT("RFProvider: registration checks passed"));
    auto* Find = Library->FindFunctionByName(TEXT("GetModLoader"));
    Require(Find != nullptr, TEXT("Library.GetModLoader"));
    FStructOnScope Input(Find);
    Assign(Find,Input.GetStructMemory(),TEXT("__WorldContext"),Actor);
    Library->GetDefaultObject()->ProcessEvent(Find,Input.GetStructMemory());
    Require(Read(Find,Input.GetStructMemory(),TEXT("ModLoader")) == Loader, TEXT("Library lookup"));
    auto* ExtensionClass = Class(TEXT("/FF7RML/ModLoaders/BP_FF7RModLoaderExtension_Base.BP_FF7RModLoaderExtension_Base_C"));
    auto* Extension = NewObject<UUserWidget>(World,ExtensionClass);
    auto* Add = Loader->FindFunctionChecked(TEXT("RF_AddExtension"));
    FStructOnScope AddInput(Add);
    Assign(Add,AddInput.GetStructMemory(),TEXT("Instance"),Actor);
    Loader->ProcessEvent(Add,AddInput.GetStructMemory());
    Require(Array(LoaderClass,Loader,TEXT("Extensions")).Num() == 0, TEXT("Invalid extension accepted"));
    Assign(Add,AddInput.GetStructMemory(),TEXT("Instance"),Extension);
    Loader->ProcessEvent(Add,AddInput.GetStructMemory());
    Loader->ProcessEvent(Add,AddInput.GetStructMemory());
    Require(Read(ExtensionClass,Extension,TEXT("ModLoader")) == Loader, TEXT("Extension owner"));
    auto* Sub = Library->FindFunctionByName(TEXT("GetSubLoaders"));
    Require(Sub != nullptr, TEXT("GetSubLoaders"));
    FStructOnScope SubInput(Sub);
    Assign(Sub,SubInput.GetStructMemory(),TEXT("__WorldContext"),Actor);
    Library->GetDefaultObject()->ProcessEvent(Sub,SubInput.GetStructMemory());
    auto Registered = Array(Sub,SubInput.GetStructMemory(),TEXT("SubLoaders"));
    Require(Registered.Num()==1 && ObjectType->GetObjectPropertyValue(Registered.GetRawPtr(0))==Extension,
            TEXT("Extension lookup or duplicate"));
    UE_LOG(LogTemp,Display,TEXT("RFProvider: extension checks passed"));
    auto* Conflict = NewObject<UUserWidget>(World, LoaderClass);
    Require(Conflict != nullptr, TEXT("Second widget"));
    FStructOnScope Ambiguous(Find);
    Assign(Find,Ambiguous.GetStructMemory(),TEXT("__WorldContext"),Actor);
    Library->GetDefaultObject()->ProcessEvent(Find,Ambiguous.GetStructMemory());
    Require(Read(Find,Ambiguous.GetStructMemory(),TEXT("ModLoader")) == nullptr, TEXT("Ambiguous owner selected"));
    World->DestroyWorld(false);
    UE_LOG(LogTemp,Display,TEXT("RFProvider: editor checks passed"));
}
