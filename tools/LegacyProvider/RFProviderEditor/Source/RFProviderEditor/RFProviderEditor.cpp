// Original UE 4.26 editor-only authoring module. No runtime module or Reunion assets.
#include "CoreMinimal.h"
#include "Engine/World.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"
#include "Modules/ModuleManager.h"
#include "Misc/CoreDelegates.h"
#include "AssetRegistryModule.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/DataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/UserDefinedStruct.h"
#include "GameFramework/Actor.h"
#include "GameFramework/SaveGame.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/StructureEditorUtils.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "UObject/Package.h"
#include "UserDefinedStructure/UserDefinedStructEditorData.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "K2Node_Self.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_GenericCreateObject.h"
#include "Kismet/BlueprintMapLibrary.h"
#include "K2Node_CallArrayFunction.h"
#include "K2Node_GetArrayItem.h"
#include "K2Node_IfThenElse.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet2/EnumEditorUtils.h"
#include "Engine/UserDefinedEnum.h"
#include "Engine/Texture2D.h"

namespace {
using K2 = UEdGraphSchema_K2;
using BP = FBlueprintEditorUtils;
using Struct = FStructureEditorUtils;

void Require(bool Condition, const FString& What)
{
    if (!Condition) UE_LOG(LogTemp, Fatal, TEXT("RFProvider: %s"), *What);
}

void Save(UObject* Asset)
{
    UPackage* Package = Asset->GetOutermost();
    FString File = FPackageName::LongPackageNameToFilename(
        Package->GetName(), FPackageName::GetAssetPackageExtension());
    Require(UPackage::SavePackage(Package, Asset, RF_Public | RF_Standalone, *File), File);
    UE_LOG(LogTemp, Display, TEXT("RFProvider saved %s"), *Package->GetName());
}

UPackage* PackageAt(const TCHAR* Path)
{
    FString Name = *Path == '/' ? FString(Path) : FString(TEXT("/FF7RML/")) + Path;
    Require(!FPackageName::DoesPackageExist(Name), TEXT("Refusing to overwrite ") + Name);
    return CreatePackage(*Name);
}

UBlueprint* Blueprint(const TCHAR* Path, UClass* Parent, EBlueprintType Type=BPTYPE_Normal)
{
    UPackage* Package = PackageAt(Path);
    UBlueprint* Asset = FKismetEditorUtilities::CreateBlueprint(
        Parent, Package, FName(*FPackageName::GetShortName(Package)), Type,
        UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
    Require(Asset != nullptr, Path);
    FAssetRegistryModule::AssetCreated(Asset);
    return Asset;
}

UClass* Finish(UBlueprint* Asset)
{
    BP::MarkBlueprintAsStructurallyModified(Asset);
    FKismetEditorUtilities::CompileBlueprint(Asset);
    Require(Asset->Status != BS_Error && Asset->GeneratedClass, Asset->GetName());
    Save(Asset);
    return Asset->GeneratedClass;
}

FEdGraphPinType Type(FName Category, UObject* Class = nullptr)
{
    FEdGraphPinType Pin;
    Pin.PinCategory = Category;
    Pin.PinSubCategoryObject = Class;
    return Pin;
}

struct Param {
    const TCHAR* Name;
    FEdGraphPinType Pin;
};

template<class T>
T* NewNode(UEdGraph* Graph)
{
    T* Node = NewObject<T>(Graph);
    Graph->AddNode(Node, false, false);
    Node->CreateNewGuid();
    static_cast<UEdGraphNode*>(Node)->AllocateDefaultPins();
    return Node;
}

UEdGraph* Function(UBlueprint* Owner, const TCHAR* Name, std::initializer_list<Param> Inputs={},
              std::initializer_list<Param> Outputs={}, bool Pure=false)
{
    UEdGraph* Graph = BP::CreateNewGraph(Owner, Name, UEdGraph::StaticClass(), K2::StaticClass());
    BP::AddFunctionGraph(Owner, Graph, true, static_cast<UClass*>(nullptr));
    TArray<UK2Node_FunctionEntry*> Entries;
    Graph->GetNodesOfClass(Entries);
    Require(Entries.Num() == 1, Name);
    auto* Entry = Entries[0];
    if (Pure) Entry->AddExtraFlags(FUNC_BlueprintPure);
    for (const auto& Input : Inputs)
        Require(Entry->CreateUserDefinedPin(Input.Name, Input.Pin, EGPD_Output) != nullptr, Input.Name);
    TArray<UK2Node_FunctionResult*> Results;
    Graph->GetNodesOfClass(Results);
    if (Outputs.size() || !Results.Num()) {
        auto* Result = Results.Num() ? Results[0] : NewNode<UK2Node_FunctionResult>(Graph);
        Result->NodePosX = 400;
        for (const auto& Output : Outputs)
            Require(Result->CreateUserDefinedPin(Output.Name, Output.Pin, EGPD_Input) != nullptr, Output.Name);
        auto* Then = Entry->FindPin(K2::PN_Then);
        auto* Exec = Result->FindPin(K2::PN_Execute);
        if (Then && Exec && !Then->LinkedTo.Num()) Then->MakeLinkTo(Exec);
    }
    return Graph;
}

UBlueprint* Interface(const TCHAR* Name)
{
    return Blueprint(Name, UInterface::StaticClass(), BPTYPE_Interface);
}

UUserDefinedStruct* Structure(const TCHAR* Name)
{
    UPackage* Package = PackageAt(Name);
    auto* Asset = Struct::CreateUserDefinedStruct(Package, FName(*FPackageName::GetShortName(Package)), RF_Public | RF_Standalone);
    Require(Asset != nullptr, Name);
    FAssetRegistryModule::AssetCreated(Asset);
    return Asset;
}


FEdGraphPinType Array(FEdGraphPinType Item)
{
    Item.ContainerType = EPinContainerType::Array;
    return Item;
}

FEdGraphPinType MapTo(const FEdGraphPinType& Value)
{
    auto Map = Type(K2::PC_Name);
    Map.ContainerType = EPinContainerType::Map;
    Map.PinValueType.TerminalCategory = Value.PinCategory;
    Map.PinValueType.TerminalSubCategoryObject = Value.PinSubCategoryObject;
    return Map;
}

void Fields(UBlueprint* Owner, std::initializer_list<Param> Variables)
{
    for (const auto& Field : Variables)
        Require(BP::AddMemberVariable(Owner, Field.Name, Field.Pin), Field.Name);
}

// Compiled consumers refer to the complete property names and the shared struct
// identifiers, so re-creating the friendly labels through the editor isn't enough.
UUserDefinedStruct* Record(const TCHAR* Name, FGuid Id, std::initializer_list<Param> Members)
{
    auto* Asset = Structure(Name);
    Asset->Guid = Id;
    auto& Variables = Struct::GetVarDesc(Asset);
    Variables.Reset();
    for (const auto& Field : Members) {
        FStructVariableDescription Variable;
        Variable.VarName = Field.Name;
        FString Key(Field.Name);
        Require(FGuid::Parse(Key.Right(32), Variable.VarGuid), Key);
        Variable.FriendlyName = Key.Left(Key.Find(TEXT("_")));
        Require(Variable.SetPinType(Field.Pin), Key);
        Variables.Add(Variable);
    }
    Struct::OnStructureChanged(Asset);
    Require(Asset->Status == UDSS_UpToDate, Name);
    Save(Asset);
    return Asset;
}

void ConstructionScript(UBlueprint* Actor)
{
    // Without an explicit graph UE optimizes away the inherited export.
    auto* Graph = BP::FindUserConstructionScript(Actor);
    Require(Graph != nullptr, TEXT("Missing default construction graph"));
    TArray<UK2Node_FunctionEntry*> Entries;
    Graph->GetNodesOfClass(Entries);
    Require(Entries.Num() == 1, TEXT("Construction entry"));
    auto* Call = NewObject<UK2Node_CallFunction>(Graph);
    Graph->AddNode(Call, false, false);
    Call->CreateNewGuid();
    auto* Parent = Actor->GeneratedClass->FindFunctionByName(TEXT("RFConstruct"));
    Require(Parent != nullptr, TEXT("Actor construction function"));
    static_cast<UK2Node_CallFunction*>(Call)->SetFromFunction(Parent);
    static_cast<UEdGraphNode*>(Call)->AllocateDefaultPins();
    Entries[0]->FindPinChecked(K2::PN_Then)->MakeLinkTo(Call->FindPinChecked(K2::PN_Execute));
}


void Connect(UEdGraphPin* Output, UEdGraphPin* Input)
{
    Require(Output && Input && Output->GetSchema()->TryCreateConnection(Output,Input), TEXT("Invalid graph connection"));
}

void ReturnVariable(UEdGraph* Graph, FName Name)
{
    auto* Get = NewObject<UK2Node_VariableGet>(Graph);
    Graph->AddNode(Get,false,false);
    Get->CreateNewGuid();
    Get->VariableReference.SetSelfMember(Name);
    static_cast<UEdGraphNode*>(Get)->AllocateDefaultPins();
    TArray<UK2Node_FunctionResult*> Results;
    Graph->GetNodesOfClass(Results);
    Connect(Get->FindPinChecked(Name), Results[0]->FindPinChecked(Name));
}

template<typename T=UK2Node_CallFunction>
T* CallFunction(UEdGraph* Graph, UClass* Owner, FName Name)
{
    auto* Call = NewObject<T>(Graph);
    Graph->AddNode(Call,false,false);
    Call->CreateNewGuid();
    auto* FunctionToCall = Owner->FindFunctionByName(Name);
    Require(FunctionToCall != nullptr, Name.ToString());
    static_cast<UK2Node_CallFunction*>(Call)->SetFromFunction(FunctionToCall);
    static_cast<UEdGraphNode*>(Call)->AllocateDefaultPins();
    return Call;
}

// Resolve one managed widget in the supplied world. Never select arbitrarily
// between two owners. This lookup does not require a replacement game instance.
void Lookup(UEdGraph* Graph, UClass* Loader, bool Extensions=false)
{
    TArray<UK2Node_FunctionEntry*> Entries;
    TArray<UK2Node_FunctionResult*> Results;
    Graph->GetNodesOfClass(Entries);
    Graph->GetNodesOfClass(Results);
    auto* Entry = Entries[0];
    auto* Result = Results[0];
    auto* Find = CallFunction(Graph,UWidgetBlueprintLibrary::StaticClass(),TEXT("GetAllWidgetsOfClass"));
    auto* Schema = Graph->GetSchema();
    Schema->TrySetDefaultObject(*Find->FindPinChecked(TEXT("WidgetClass")),Loader);
    Schema->TrySetDefaultValue(*Find->FindPinChecked(TEXT("TopLevelOnly")),TEXT("false"));
    auto* ArrayPin = Find->FindPinChecked(TEXT("FoundWidgets"));
    auto* Count = CallFunction<UK2Node_CallArrayFunction>(Graph, UKismetArrayLibrary::StaticClass(), TEXT("Array_Length"));
    auto* One = CallFunction(Graph, UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"));
    auto* Branch = NewNode<UK2Node_IfThenElse>(Graph);
    auto* Get = NewNode<UK2Node_GetArrayItem>(Graph);
    Schema->TrySetDefaultValue(*One->FindPinChecked(TEXT("B")),TEXT("1"));
    Connect(ArrayPin,Count->FindPinChecked(TEXT("TargetArray")));
    Connect(Count->FindPinChecked(K2::PN_ReturnValue), One->FindPinChecked(TEXT("A")));
    Connect(One->FindPinChecked(K2::PN_ReturnValue), Branch->FindPinChecked(K2::PN_Condition));
    Connect(ArrayPin,Get->GetTargetArrayPin());
    if (Extensions) {
        auto* Read = NewObject<UK2Node_VariableGet>(Graph);
        Graph->AddNode(Read,false,false);
        Read->CreateNewGuid();
        Read->VariableReference.SetExternalMember(TEXT("Extensions"),Loader);
        static_cast<UEdGraphNode*>(Read)->AllocateDefaultPins();
        Connect(Get->GetResultPin(),Read->FindPinChecked(K2::PN_Self));
        Connect(Read->FindPinChecked(TEXT("Extensions")),Result->FindPinChecked(TEXT("SubLoaders")));
    } else Connect(Get->GetResultPin(),Result->FindPinChecked(TEXT("ModLoader")));
    Entry->FindPinChecked(K2::PN_Then)->BreakAllPinLinks();
    Connect(Entry->GetAutoWorldContextPin(), Find->FindPinChecked(TEXT("WorldContextObject")));
    Connect(Entry->FindPinChecked(K2::PN_Then), Find->FindPinChecked(K2::PN_Execute));
    Connect(Find->FindPinChecked(K2::PN_Then), Branch->FindPinChecked(K2::PN_Execute));
    Connect(Branch->FindPinChecked(K2::PN_Then), Result->FindPinChecked(K2::PN_Execute));
}

UUserDefinedEnum* OptionEnum()
{
    UPackage* Package = PackageAt(TEXT("Enums/UDE_ModConfigType"));
    auto* Asset = CastChecked<UUserDefinedEnum>(FEnumEditorUtils::CreateUserDefinedEnum(
        Package, TEXT("UDE_ModConfigType"), RF_Public | RF_Standalone));
    FAssetRegistryModule::AssetCreated(Asset);
    int32 Index = 0;
    for (auto* Label : {TEXT("Bool"),TEXT("Int"),TEXT("Float"),TEXT("String")}) {
        FEnumEditorUtils::AddNewEnumeratorForUserDefinedEnum(Asset);
        Require(FEnumEditorUtils::SetEnumeratorDisplayName(Asset, Index++, FText::FromString(Label)), Label);
    }
    Save(Asset);
    return Asset;
}

#include "Registration.inl"
#include "EditorChecks.inl"

// Ordinary Actor, no provider classes or interface dependencies.
void BuildSettings()
{
    FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().SearchAllAssets(true);
    auto* Actor = Blueprint(TEXT("/RFSettings/BP_RFSettings"), AActor::StaticClass());
    const auto Bool = Type(K2::PC_Boolean);
    const auto Int = Type(K2::PC_Int);
    const auto String = Type(K2::PC_String);
    Fields(Actor, {{TEXT("CurrentHints"),Bool}, {TEXT("CurrentZoom"),Int}, {TEXT("CurrentTheme"),String}});
    FKismetEditorUtilities::CompileBlueprint(Actor);

    // Deliberately different from manifest order to exercise binding by name.
    auto* Graph = Function(Actor,TEXT("RF_ApplySettings"),
        {{TEXT("Theme"),String}, {TEXT("ShowHints"),Bool}, {TEXT("Zoom"),Int}}, {{TEXT("Applied"),Bool}});
    TArray<UK2Node_FunctionEntry*> Entries;
    TArray<UK2Node_FunctionResult*> Results;
    Graph->GetNodesOfClass(Entries);
    Graph->GetNodesOfClass(Results);
    auto* Entry = Entries[0];
    auto* Result = Results[0];
    RegistrationGraph Steps{Graph,Entry->FindPinChecked(K2::PN_Then)};
    Steps.Next->BreakAllPinLinks();
    Steps.Write(TEXT("CurrentHints"),Entry->FindPinChecked(TEXT("ShowHints")));
    Steps.Write(TEXT("CurrentZoom"),Entry->FindPinChecked(TEXT("Zoom")));
    Steps.Write(TEXT("CurrentTheme"),Entry->FindPinChecked(TEXT("Theme")));
    Connect(Steps.Next,Result->FindPinChecked(K2::PN_Execute));
    auto* Check = CallFunction(Graph,UKismetMathLibrary::StaticClass(),TEXT("EqualEqual_IntInt"));
    Connect(Steps.Read(TEXT("CurrentZoom")),Check->FindPinChecked(TEXT("A")));
    Connect(Entry->FindPinChecked(TEXT("Zoom")),Check->FindPinChecked(TEXT("B")));
    Connect(Check->FindPinChecked(K2::PN_ReturnValue),Result->FindPinChecked(TEXT("Applied")));
    Finish(Actor);
}

void BuildEvents()
{
    FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().SearchAllAssets(true);
    auto* Actor = Blueprint(TEXT("/RFEvents/BP_RFEvents"), AActor::StaticClass());
    for (auto* Name : {TEXT("Activate"), TEXT("BindEvents"), TEXT("LoadData"), TEXT("PostGameInstanceInit"), TEXT("PostInit"), TEXT("Shutdown")})
        Function(Actor, Name);
    Finish(Actor);
}

void Build()
{
    FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().SearchAllAssets(true);
    auto* EndSave = LoadClass<USaveGame>(nullptr, TEXT("/Script/EndDataBase.EndSaveGame"));
    Require(EndSave != nullptr, TEXT("EndSaveGame"));
    const auto Bool = Type(K2::PC_Boolean);
    const auto Object = Type(K2::PC_Object, UObject::StaticClass());
    const auto SaveGame = Type(K2::PC_Object, EndSave);

    const auto String = Type(K2::PC_String);
    const auto Int = Type(K2::PC_Int);
    const auto NamePin = Type(K2::PC_Name);
    auto* Game = LoadClass<UGameInstance>(nullptr, TEXT("/Script/EndGame.EndGameInstance"));
    Require(Game != nullptr, TEXT("EndGameInstance"));
    const auto GameObject = Type(K2::PC_Object, Game);
    auto* Options = Record(TEXT("ModLoaders/Structs/UDS_ModConfigOption"),
        FGuid(0x7F5B2BB3,0x46667C7A,0x591B6F99,0xAABBC940), {
        {TEXT("Label_25_EEBD9A124261D830D051759B929079D7"),String},
        {TEXT("ConfigType_23_EC8F00134F6A3C98CF7F389EC3476448"),Type(K2::PC_Byte,OptionEnum())},
        {TEXT("DefaultBool_11_AB948C2F4B970F5DAF91A78BBDEC0486"),Bool},
        {TEXT("DefaultInt_13_4B75DD0846DBF6567BAED2A5D8A535E2"),Int},
        {TEXT("DefaultFloat_17_D230CC244231AF05217ABDAE32E5A77E"),Type(K2::PC_Float)},
        {TEXT("DefaultString_19_F7C6CF234C9524717EDD159C94AF0AC5"),String}});
    auto* Dependencies = Record(TEXT("ModLoaders/Structs/UDS_Dependencies"),
        FGuid(0x1EA0DB11,0x47FD5041,0x456064AE,0xD1FA54FB), {
        {TEXT("Name_4_110F605C4362FF430CAFB99EE28CCB8C"),NamePin},
        {TEXT("Enabled_6_F7505E1B441FB41D1A6884AC6DC98BDE"),Bool},
        {TEXT("SemVersion_7_3ECACD7F437B9165B311CD9A98FF4B86"),String}});
    auto* Metadata = Record(TEXT("ModLoaders/Structs/UDS_ModMetaData"),
        FGuid(0x87EAA686,0x4048A6B2,0xBDE7F5A5,0xBFD3C675), {
        {TEXT("Version_2_515CB83F43F6E9396EB759BC9B6845D5"),Int},
        {TEXT("VersionName_11_A74F647646846E322D22069261812E8D"),String},
        {TEXT("FriendlyName_12_C07EA6A34E4FFF2BAB8F1BA65AC4A8DF"),String},
        {TEXT("Description_13_A25F0843431EACF0BC46EDB5730614F7"),String},
        {TEXT("Thumbnail_41_671E8B53470D848DCAF860BDCD707C79"),Type(K2::PC_Object,UTexture2D::StaticClass())},
        {TEXT("Category_14_5E073DB04D88E44458A795B8456DC342"),String},
        {TEXT("CreatedBy_15_E789BC57487D4B72CBC323951F03CCB8"),String},
        {TEXT("CreatedByURL_16_A60FA18544C00457DC507194F14ED693"),String},
        {TEXT("DocsURL_17_C7B007C148FD663E2C1DA78C6D9DF52B"),String},
        {TEXT("MarketplaceURL_22_7567B8954295BD26D9006CB649FB4247"),String},
        {TEXT("SupportURL_23_8D3D98E440FE32520070C49CA1FE01AF"),String},
        {TEXT("CanContainContent_25_22F51CD941A71563960E9AB480803240"),Bool},
        {TEXT("IsBetaVersion_26_76665A58458DC4FC95A5398271679870"),String},
        {TEXT("IsExperimentalVersion_36_391339B44257CECE5F60D083F6064C35"),String},
        {TEXT("Installed_32_F4B8BC7044FA3BC79F6FD883FCE09F9D"),Bool},
        {TEXT("SemVersion_35_FA8CC3DC49F3C372FDF852B563D16E72"),String},
        {TEXT("Plugins_38_F22C2F934AE3514CCE27E2B67E9EC58E"),Array(Type(K2::PC_Struct,Dependencies))}});
    const auto MetadataPin = Type(K2::PC_Struct, Metadata);
    auto* PDA = Blueprint(TEXT("ModLoaders/Structs/PDA_ModConfig"), UPrimaryDataAsset::StaticClass());
    Fields(PDA, {{TEXT("ModConfiguration"),MapTo(Type(K2::PC_Struct,Options))}});
    const auto PDAObject = Type(K2::PC_Object,Finish(PDA));
    auto* Info = Blueprint(TEXT("ModLoaders/Structs/PDA_ModMetaData"), UPrimaryDataAsset::StaticClass());
    Fields(Info, {{TEXT("MetaData"),MetadataPin}});
    Finish(Info);
    auto* ConfigClass = Finish(Blueprint(TEXT("Classes/BP_ModSaveGame"), USaveGame::StaticClass()));
    auto* Export = Blueprint(TEXT("Classes/BP_ModExport"), UObject::StaticClass());
    auto* ExportClass = Finish(Export);
    auto* Mods = Interface(TEXT("Interfaces/BPI_Mods"));
    for (auto* Name : {TEXT("Activate"), TEXT("BindEvents"), TEXT("LoadData"), TEXT("PostGameInstanceInit"), TEXT("PostInit"), TEXT("Shutdown")})
        Function(Mods, Name);
    Function(Mods, TEXT("OnNewChar"), {{TEXT("InBefore"),Object}, {TEXT("InAfter"),Object}, {TEXT("InNewCharacter"),Bool}});
    Function(Mods, TEXT("PrintToModLoader"), {{TEXT("Message"),Type(K2::PC_String)}});
    Function(Mods, TEXT("SaveData"), {{TEXT("InSave"),SaveGame}});
    Function(Mods, TEXT("SetConfig"), {{TEXT("InConfig"),Type(K2::PC_Object, ConfigClass)}});
    Function(Mods, TEXT("GetConfig"), {}, {{TEXT("Config"),Type(K2::PC_Object, ConfigClass)}});
    Function(Mods, TEXT("IsDeactivated"), {}, {{TEXT("Deactivated"),Bool}});
    Function(Mods, TEXT("OpenWidget"), {}, {{TEXT("Success"),Bool}});
    Finish(Mods);
    auto* Configs = Interface(TEXT("Interfaces/BPI_ModConfigs"));
    Function(Configs, TEXT("SetModExport"), {{TEXT("ModExport"),Type(K2::PC_Object, ExportClass)}});
    Finish(Configs);
    auto* Objects = Interface(TEXT("Interfaces/BPI_ModObjects"));
    Function(Objects, TEXT("PreInit"));
    Function(Objects, TEXT("Init"));
    Function(Objects, TEXT("DelayUntilNextTickCallback"), {{TEXT("CallbackIndex"),Type(K2::PC_Int)}});
    Finish(Objects);
    auto* Loaders = Interface(TEXT("Interfaces/BPI_Modloaders"));
    Function(Loaders, TEXT("RespawnMods"));
    Function(Loaders, TEXT("ReloadConfigs"));
    Finish(Loaders);

    auto* BaseBP = Blueprint(TEXT("ModLoaders/BP_FF7RModLoader_Base"), UUserWidget::StaticClass());
    Function(BaseBP, TEXT("PostInit"));
    Function(BaseBP, TEXT("PreInit"));
    Function(BaseBP, TEXT("GetModNameFromPath"), {{TEXT("SourceString"),String}}, {{TEXT("ReturnValue"),NamePin}}, true);
    Function(BaseBP, TEXT("GetMetaDataDA"), {{TEXT("ModName"),NamePin}}, {{TEXT("DA_MetaData"),MetadataPin}});
    Fields(BaseBP, {{TEXT("bLoggingEnabled"),Bool}, {TEXT("bWriteLogsToFile"),Bool}});
    auto* Base = Finish(BaseBP);
    auto* Loader = Blueprint(TEXT("ModLoaders/BP_FF7RModLoader"), Base);
    const auto LoaderObject = Type(K2::PC_Object, Loader->GeneratedClass);
    const auto BaseObject = Type(K2::PC_Object, Base);
    const auto ExportObject = Type(K2::PC_Object, ExportClass);
    Fields(Loader, {{TEXT("Extensions"),Array(BaseObject)}, {TEXT("ModMetaData"),MapTo(MetadataPin)},
        {TEXT("ModConfig"),MapTo(PDAObject)}, {TEXT("ModExports"),Array(ExportObject)},
        {TEXT("ExtensionModExports"),Array(ExportObject)}, {TEXT("GameInstace"),GameObject}});
    ReturnVariable(Function(Loader, TEXT("GetModExports"), {}, {{TEXT("ModExports"),Array(ExportObject)}}, true), TEXT("ModExports"));
    Finish(Loader);
    auto* Extension = Blueprint(TEXT("ModLoaders/BP_FF7RModLoaderExtension_Base"), Base);
    Fields(Extension, {{TEXT("ModLoader"), LoaderObject}});
    Finish(Extension);

    Fields(Export, {{TEXT("HasSettings"),Bool}, {TEXT("ModObject"),Type(K2::PC_Interface, Mods->GeneratedClass)},
        {TEXT("ModConfig"),PDAObject}, {TEXT("GameInstance"),GameObject}, {TEXT("ModMetaData"),MetadataPin},
        {TEXT("ModLoader"),LoaderObject}, {TEXT("ModName"),NamePin}, {TEXT("IsActive"),Bool}});
    Finish(Export);
    auto* Actor = Blueprint(TEXT("Classes/BP_ModActor"), AActor::StaticClass());
    Function(Actor, TEXT("RFConstruct"));
    FKismetEditorUtilities::CompileBlueprint(Actor);
    ConstructionScript(Actor);
    Fields(Actor, {{TEXT("bEnsureSingleton"),Bool}, {TEXT("SpawnTiming"),Type(K2::PC_Byte)},
        {TEXT("HasSettings"),Bool}, {TEXT("ModConfig"),PDAObject}, {TEXT("OwningGameInstance"),GameObject},
        {TEXT("ModLoader"),LoaderObject}, {TEXT("ModName"),NamePin}});
    const FName InterfaceName = Mods->GeneratedClass->GetFName();
    Require(BP::ImplementNewInterface(Actor, InterfaceName), TEXT("BPI_Mods adoption"));
    // UE creates graphs for interface functions with outputs automatically.
    // Add explicit parent implementations for the remaining callbacks so
    // unchanged child packages can resolve their imported super functions.
    auto& Implementation = Actor->ImplementedInterfaces.Last();
    for (TFieldIterator<UFunction> It(Mods->GeneratedClass, EFieldIteratorFlags::ExcludeSuper); It; ++It) {
        const auto CallbackName = It->GetFName();
        if (Implementation.Graphs.ContainsByPredicate(
                [=](UEdGraph* G) { return G->GetFName() == CallbackName; })) continue;
        auto* Graph = BP::CreateNewGraph(Actor, CallbackName, UEdGraph::StaticClass(), K2::StaticClass());
        BP::CreateFunctionGraph(Actor, Graph, false, Mods->GeneratedClass.Get());
        Implementation.Graphs.Add(Graph);
    }
    Finish(Actor);
    Fields(Loader, {{TEXT("ModActors"),Array(Type(K2::PC_Object,Actor->GeneratedClass))},
                    {TEXT("ModActorClasses"),Array(Type(K2::PC_Class,Actor->GeneratedClass))}});
    RegisterExtension(Loader,Extension->GeneratedClass);
    AddBoolAccess(Loader,PDA->GeneratedClass,false);
    AddBoolAccess(Loader,PDA->GeneratedClass,true);
    Register(Loader,Actor->GeneratedClass,Export->GeneratedClass,PDA->GeneratedClass,Info->GeneratedClass);
    Finish(Loader);
    auto* Instance = Blueprint(TEXT("BP_EndGameInstance"), Game);
    Fields(Instance, {{TEXT("ModLoader"),LoaderObject}, {TEXT("ModLoaderClass"),Type(K2::PC_Class,Loader->GeneratedClass)}});
    Finish(Instance);

    auto* Library = Blueprint(TEXT("FunctionLibs/BPFL_FF7RModLoader"), UBlueprintFunctionLibrary::StaticClass(), BPTYPE_FunctionLibrary);
    auto* GameState = LoadClass<UObject>(nullptr, TEXT("/Script/EndGame.EndGameState"));
    Require(GameState != nullptr, TEXT("EndGameState"));
    Function(Library, TEXT("Get Game State"), {}, {{TEXT("OutGameMode"),Type(K2::PC_Object,GameState)}});
    Lookup(Function(Library, TEXT("GetModLoader"), {}, {{TEXT("ModLoader"),LoaderObject}}, true), Loader->GeneratedClass);
    Lookup(Function(Library, TEXT("GetSubLoaders"), {}, {{TEXT("SubLoaders"),Array(BaseObject)}}), Loader->GeneratedClass, true);
    Function(Library, TEXT("PrintToModLoader"), {{TEXT("Message"),String}});
    Finish(Library);
    UE_LOG(LogTemp, Display, TEXT("RFProvider authoring complete"));
}
}

class FRFProviderEditor : public IModuleInterface {
public:
    void StartupModule() override
    {
        if (IsRunningCommandlet() && FParse::Param(FCommandLine::Get(), TEXT("RFBuildProvider")))
            FCoreDelegates::OnPostEngineInit.AddStatic(&Build);
        if (IsRunningCommandlet() && FParse::Param(FCommandLine::Get(), TEXT("RFBuildSettings")))
            FCoreDelegates::OnPostEngineInit.AddStatic(&BuildSettings);
        if (IsRunningCommandlet() && FParse::Param(FCommandLine::Get(), TEXT("RFBuildEvents")))
            FCoreDelegates::OnPostEngineInit.AddStatic(&BuildEvents);
        if (IsRunningCommandlet() && FParse::Param(FCommandLine::Get(), TEXT("RFTestProvider")))
            FCoreDelegates::OnPostEngineInit.AddStatic(&TestProvider);
    }
};
IMPLEMENT_MODULE(FRFProviderEditor, RFProviderEditor)
