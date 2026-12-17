// Generate K2 nodes rather than implementing runtime ABI-specific access to
// FScriptMap, FScriptArray, and FScriptInterface from the native host.

struct RegistrationGraph
{
    UEdGraph* Graph;
    UEdGraphPin* Next;

    UEdGraphPin* Read(FName Name, UClass* Owner=nullptr, UEdGraphPin* Instance=nullptr)
    {
        auto* Node = NewObject<UK2Node_VariableGet>(Graph);
        InitProperty(Node, Name, Owner, Instance);
        return Node->FindPinChecked(Name);
    }

    void Write(FName Name, UEdGraphPin* Value, UClass* Owner=nullptr, UEdGraphPin* Instance=nullptr)
    {
        auto* Node = NewObject<UK2Node_VariableSet>(Graph);
        InitProperty(Node, Name, Owner, Instance);
        if (Value) Connect(Value, Node->FindPinChecked(Name));
        else Graph->GetSchema()->TrySetDefaultValue(*Node->FindPinChecked(Name), TEXT("true"));
        Execute(Node);
    }

    void InitProperty(UK2Node_Variable* Node, FName Name, UClass* Owner, UEdGraphPin* Instance)
    {
        Graph->AddNode(Node, false, false);
        Node->CreateNewGuid();
        if (Owner) Node->VariableReference.SetExternalMember(Name, Owner);
        else Node->VariableReference.SetSelfMember(Name);
        static_cast<UEdGraphNode*>(Node)->AllocateDefaultPins();
        if (Instance) Connect(Instance,Node->FindPinChecked(K2::PN_Self));
    }

    void Execute(UEdGraphNode* Node)
    {
        Connect(Next,Node->FindPinChecked(K2::PN_Execute));
        Next = Node->FindPinChecked(K2::PN_Then);
    }

    UEdGraphPin* RequireCast(UEdGraphPin* Object, UClass* Class)
    {
        auto* CastNode = NewObject<UK2Node_DynamicCast>(Graph);
        Graph->AddNode(CastNode, false, false);
        CastNode->CreateNewGuid();
        CastNode->TargetType = Class;
        CastNode->SetPurity(false);
        static_cast<UEdGraphNode*>(CastNode)->AllocateDefaultPins();
        Connect(Object,CastNode->GetCastSourcePin());
        Connect(Next,CastNode->FindPinChecked(K2::PN_Execute));
        Next = CastNode->GetValidCastPin();
        return CastNode->GetCastResultPin();
    }

    void RejectDuplicate(UEdGraphPin* Actor)
    {
        auto* Check = CallFunction<UK2Node_CallArrayFunction>(Graph,UKismetArrayLibrary::StaticClass(),TEXT("Array_Contains"));
        Connect(Read(TEXT("ModActors")),Check->FindPinChecked(TEXT("TargetArray")));
        Connect(Actor,Check->FindPinChecked(TEXT("ItemToFind")));
        auto* Branch = NewNode<UK2Node_IfThenElse>(Graph);
        Connect(Check->FindPinChecked(K2::PN_ReturnValue),Branch->FindPinChecked(K2::PN_Condition));
        Connect(Next,Branch->FindPinChecked(K2::PN_Execute));
        Next = Branch->FindPinChecked(K2::PN_Else);
    }

    void Add(FName ArrayName, UEdGraphPin* Item, bool Unique=true)
    {
        auto* Append = CallFunction<UK2Node_CallArrayFunction>(Graph,UKismetArrayLibrary::StaticClass(),Unique ? TEXT("Array_AddUnique") : TEXT("Array_Add"));
        Connect(Read(ArrayName),Append->FindPinChecked(TEXT("TargetArray")));
        Connect(Item,Append->FindPinChecked(TEXT("NewItem")));
        Execute(Append);
    }

    void Put(FName MapName, UEdGraphPin* Key, UEdGraphPin* Value)
    {
        auto* Insert = CallFunction(Graph,UBlueprintMapLibrary::StaticClass(),TEXT("Map_Add"));
        Connect(Read(MapName),Insert->FindPinChecked(TEXT("TargetMap")));
        Connect(Key,Insert->FindPinChecked(TEXT("Key")));
        Connect(Value,Insert->FindPinChecked(TEXT("Value")));
        Execute(Insert);
    }
};


// A split struct pin exposes every typed member of the cooked option. Copy all
// members on update so an in-memory edit cannot drop a label or another value.
UEdGraphPin* MemberPin(UEdGraphPin* Pin, const TCHAR* Prefix)
{
    const FString Start = Pin->PinName.ToString() + TEXT("_") + Prefix;
    for (auto* Part : Pin->SubPins)
        if (Part->PinName.ToString().StartsWith(Start)) return Part;
    Require(false, Start);
    return nullptr;
}

void AddBoolAccess(UBlueprint* Loader, UClass* ConfigClass, bool Write)
{
    const Param Config{TEXT("Config"),Type(K2::PC_Object,UObject::StaticClass())};
    const Param Key{TEXT("Key"),Type(K2::PC_Name)};
    const Param Value{TEXT("Value"),Type(K2::PC_Boolean)};
    const Param Found{TEXT("Found"),Type(K2::PC_Boolean)};
    auto* Graph = Write ? Function(Loader,TEXT("RF_SetBool"),{Config,Key,Value})
                        : Function(Loader,TEXT("RF_GetBool"),{Config,Key},{Value,Found});
    TArray<UK2Node_FunctionEntry*> Entries;
    TArray<UK2Node_FunctionResult*> Results;
    Graph->GetNodesOfClass(Entries);
    Graph->GetNodesOfClass(Results);
    auto* Entry = Entries[0];
    auto* Result = Results[0];
    RegistrationGraph Steps{Graph,Entry->FindPinChecked(K2::PN_Then)};
    Steps.Next->BreakAllPinLinks();
    auto* Data = Steps.RequireCast(Entry->FindPinChecked(Config.Name), ConfigClass);
    auto* Options = Steps.Read(TEXT("ModConfiguration"),ConfigClass,Data);
    auto* Name = Entry->FindPinChecked(Key.Name);
    auto* Find = CallFunction(Graph,UBlueprintMapLibrary::StaticClass(),TEXT("Map_Find"));
    Connect(Options,Find->FindPinChecked(TEXT("TargetMap")));
    Connect(Name,Find->FindPinChecked(TEXT("Key")));
    auto* Option = Find->FindPinChecked(TEXT("Value"));
    Graph->GetSchema()->SplitPin(Option);
    auto* IsBool = CallFunction(Graph,UKismetMathLibrary::StaticClass(),TEXT("EqualEqual_ByteByte"));
    Connect(MemberPin(Option,TEXT("ConfigType_")),IsBool->FindPinChecked(TEXT("A")));
    Graph->GetSchema()->TrySetDefaultValue(*IsBool->FindPinChecked(TEXT("B")),TEXT("0"));
    auto* Success = CallFunction(Graph,UKismetMathLibrary::StaticClass(),TEXT("BooleanAND"));
    Connect(Find->FindPinChecked(K2::PN_ReturnValue),Success->FindPinChecked(TEXT("A")));
    Connect(IsBool->FindPinChecked(K2::PN_ReturnValue),Success->FindPinChecked(TEXT("B")));
    auto* Valid = Success->FindPinChecked(K2::PN_ReturnValue);
    auto* Original = MemberPin(Option,TEXT("DefaultBool_"));
    if (Write) {
        auto* Branch = NewNode<UK2Node_IfThenElse>(Graph);
        Connect(Valid,Branch->FindPinChecked(K2::PN_Condition));
        Steps.Execute(Branch);
        auto* Update = CallFunction(Graph,UBlueprintMapLibrary::StaticClass(),TEXT("Map_Add"));
        Connect(Options,Update->FindPinChecked(TEXT("TargetMap")));
        Connect(Name,Update->FindPinChecked(TEXT("Key")));
        auto* NewValue = Update->FindPinChecked(TEXT("Value"));
        Graph->GetSchema()->SplitPin(NewValue);
        Require(NewValue->SubPins.Num() == Option->SubPins.Num(), TEXT("Option member count"));
        for (auto* Old : Option->SubPins) {
            auto* To = Update->FindPinChecked(Old->PinName);
            Connect(Old == Original ? Entry->FindPinChecked(Value.Name) : Old,To);
        }
        Steps.Execute(Update);
    } else {
        Connect(Valid,Result->FindPinChecked(Found.Name));
        Connect(Original,Result->FindPinChecked(Value.Name));
    }
    Connect(Steps.Next,Result->FindPinChecked(K2::PN_Execute));
}

void Register(UBlueprint* Loader, UClass* ActorClass, UClass* ExportClass,
              UClass* ConfigClass, UClass* InfoClass)
{
    const auto Object = Type(K2::PC_Object,UObject::StaticClass());
    auto* Graph = Function(Loader,TEXT("RF_Register"), {
        {TEXT("Actor"),Type(K2::PC_Object,AActor::StaticClass())}, {TEXT("Config"),Object},
        {TEXT("Meta"),Object}, {TEXT("Name"),Type(K2::PC_Name)},
        {TEXT("ActorType"),Type(K2::PC_Class,ActorClass)}});
    TArray<UK2Node_FunctionEntry*> Entries;
    TArray<UK2Node_FunctionResult*> Results;
    Graph->GetNodesOfClass(Entries);
    Graph->GetNodesOfClass(Results);
    auto* Entry = Entries[0];
    RegistrationGraph Steps{Graph, Entry->FindPinChecked(K2::PN_Then)};
    Steps.Next->BreakAllPinLinks();

    auto* Name = Entry->FindPinChecked(TEXT("Name"));
    auto* Actor = Steps.RequireCast(Entry->FindPinChecked(TEXT("Actor")),ActorClass);
    auto* Config = Steps.RequireCast(Entry->FindPinChecked(TEXT("Config")),ConfigClass);
    auto* Meta = Steps.RequireCast(Entry->FindPinChecked(TEXT("Meta")),InfoClass);
    Steps.RejectDuplicate(Actor);
    auto* Self = NewNode<UK2Node_Self>(Graph)->FindPinChecked(K2::PN_Self);
    auto* Construct = NewNode<UK2Node_GenericCreateObject>(Graph);
    Graph->GetSchema()->TrySetDefaultObject(*Construct->GetClassPin(),ExportClass);
    Connect(Self,Construct->GetOuterPin());
    Steps.Execute(Construct);
    auto* Export = Construct->GetResultPin();
    auto* Data = Steps.Read(TEXT("MetaData"),InfoClass,Meta);
    auto* Settings = Steps.Read(TEXT("HasSettings"),ActorClass,Actor);
    Steps.Write(TEXT("ModLoader"),Self,ActorClass,Actor);
    Steps.Write(TEXT("ModConfig"),Config,ActorClass,Actor);
    Steps.Write(TEXT("ModName"),Name,ActorClass,Actor);
    Steps.Write(TEXT("ModLoader"),Self,ExportClass,Export);
    Steps.Write(TEXT("ModConfig"),Config,ExportClass,Export);
    Steps.Write(TEXT("ModMetaData"),Data,ExportClass,Export);
    Steps.Write(TEXT("ModName"),Name,ExportClass,Export);
    Steps.Write(TEXT("ModObject"),Actor,ExportClass,Export);
    Steps.Write(TEXT("HasSettings"),Settings,ExportClass,Export);
    Steps.Write(TEXT("IsActive"),nullptr,ExportClass,Export);
    Steps.Put(TEXT("ModConfig"),Name,Config);
    Steps.Put(TEXT("ModMetaData"),Name,Data);
    // The command-menu client resolves the singleton by class index.
    // Keep a slot per actor even when two actors share the same class.
    Steps.Add(TEXT("ModActorClasses"),Entry->FindPinChecked(TEXT("ActorType")),false);
    Steps.Add(TEXT("ModActors"),Actor);
    Steps.Add(TEXT("ModExports"),Export);
    Connect(Steps.Next,Results[0]->FindPinChecked(K2::PN_Execute));
}

void RegisterExtension(UBlueprint* Loader, UClass* ExtensionClass)
{
    auto* Graph = Function(Loader,TEXT("RF_AddExtension"), {
        {TEXT("Instance"),Type(K2::PC_Object,UObject::StaticClass())}});
    TArray<UK2Node_FunctionEntry*> Entries;
    TArray<UK2Node_FunctionResult*> Results;
    Graph->GetNodesOfClass(Entries);
    Graph->GetNodesOfClass(Results);
    RegistrationGraph Steps{Graph,Entries[0]->FindPinChecked(K2::PN_Then)};
    Steps.Next->BreakAllPinLinks();
    auto* Extension = Steps.RequireCast(Entries[0]->FindPinChecked(TEXT("Instance")),ExtensionClass);
    auto* Self = NewNode<UK2Node_Self>(Graph)->FindPinChecked(K2::PN_Self);
    Steps.Write(TEXT("ModLoader"),Self,ExtensionClass,Extension);
    Steps.Add(TEXT("Extensions"),Extension);
    Connect(Steps.Next,Results[0]->FindPinChecked(K2::PN_Execute));
}
