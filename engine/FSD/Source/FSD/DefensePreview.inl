// Build a separate Shipping fixture that uses the real stock HUD from the game Pak.

// Keep the fixture out of the player package and its asset registry.
constexpr TCHAR PreviewMapName[] = TEXT("DC_PreviewMap");
constexpr TCHAR PreviewMapPath[] = TEXT("/Game/DefenseCountdownPreview/DC_PreviewMap");
constexpr TCHAR PreviewActorPath[] = TEXT("/Game/DefenseCountdownPreview/BP_Capture");
constexpr TCHAR PreviewSavePath[] = TEXT("/Game/DefenseCountdownPreview/SG_Capture");
constexpr TCHAR UplinkPath[] = TEXT("/Game/GameElements/Objectives/Salvage/EVENT_DropPodDefense_Uplink");
constexpr TCHAR RefuelPath[] = TEXT("/Game/GameElements/Objectives/Salvage/EVENT_DropPodDefense_Refuel");
// Render the actual UMG widgets into the world to make them capturable offscreen.
const FVector2D PreviewWidgetSize(840.0, 165.0);
constexpr float PreviewSpacing = 115.0f;
constexpr float PreviewWidth = 1300.0f;

// Declare a derived stock class for the cook while leaving the Shipping class in the stock Pak.
UClass* PreviewEventClass(const TCHAR* Path, UClass* Parent)
{
    const FName Name(*FPackageName::GetLongPackageAssetName(Path));
    auto* BP = FKismetEditorUtilities::CreateBlueprint(Parent, CreatePackage(Path), Name, BPTYPE_Normal,
        UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass(), TEXT("DefenseCountdown"));
    Compile(BP, true);
    return BP->GeneratedClass;
}

// Spawn one real stock event or the packaged local overlay controller.
UK2Node_SpawnActorFromClass* PreviewSpawn(UEdGraph* Graph, UEdGraphPin* Exec, UClass* Class)
{
    auto* Transform = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"));
    auto* Spawn = Node<UK2Node_SpawnActorFromClass>(Graph);
    Spawn->AllocateDefaultPins();
    Pin(Spawn, TEXT("Class"))->DefaultObject = Class;
    Pin(Spawn, TEXT("CollisionHandlingOverride"))->DefaultValue = TEXT("AlwaysSpawn");
    Wire(Out(Transform), Spawn, TEXT("SpawnTransform"));
    Wire(Exec, Spawn, TEXT("execute"));
    return Spawn;
}

// Display an original HUD instance backed by a controlled progress and defender count.
UEdGraphPin* PreviewHud(UEdGraph* Graph, UEdGraphPin* Exec, UClass* EventClass, const DefenseBinding& Defense,
    const TCHAR* Progress, const TCHAR* Count, UEdGraphPin* Component)
{
    auto* Spawn = PreviewSpawn(Graph, Exec, EventClass);
    auto* Event = Out(Spawn);
    auto* Freeze = Call(Graph, AActor::StaticClass(), TEXT("SetActorTickEnabled"), Then(Spawn), Event);
    Pin(Freeze, TEXT("bEnabled"))->DefaultValue = TEXT("false");
    auto* SetProgress = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("SetFloatPropertyByName"), Then(Freeze));
    Wire(Event, SetProgress, TEXT("Object"));
    Pin(SetProgress, TEXT("PropertyName"))->DefaultValue = TEXT("Progress");
    Pin(SetProgress, TEXT("Value"))->DefaultValue = Progress;
    auto* SetCount = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("SetIntPropertyByName"), Then(SetProgress));
    Wire(Event, SetCount, TEXT("Object"));
    Pin(SetCount, TEXT("PropertyName"))->DefaultValue = Defense.Type.CountField;
    Pin(SetCount, TEXT("Value"))->DefaultValue = Count;
    auto* Create = Call(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("Create"), Then(SetCount));
    Pin(Create, TEXT("WidgetType"))->DefaultObject = Defense.Hud;
    auto* Player = Call(Graph, UGameplayStatics::StaticClass(), TEXT("GetPlayerController"));
    Wire(Out(Player), Create, TEXT("OwningPlayer"));
    auto* Hud = Out(Create);
    auto* EventField = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("SetObjectPropertyByName"), Then(Create));
    Wire(Hud, EventField, TEXT("Object"));
    Wire(Event, EventField, TEXT("Value"));
    Pin(EventField, TEXT("PropertyName"))->DefaultValue = TEXT("Event");
    auto* WriteHeader = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("SetTextPropertyByName"), Then(EventField));
    Wire(Hud, WriteHeader, TEXT("Object"));
    Pin(WriteHeader, TEXT("PropertyName"))->DefaultValue = TEXT("HeaderText");
    // Use the real event's localized title in every fixture culture.
    auto* TypedEvent = CastTo(Graph, Event, Defense.Event);
    Wire(Read(Graph, Defense.Event, Defense.Type.EventTitleField, TypedEvent), WriteHeader, TEXT("Value"));
    auto* Show = Call(Graph, UWidgetComponent::StaticClass(), TEXT("SetWidget"), Then(WriteHeader), Component);
    Wire(Hud, Show, TEXT("Widget"));
    return Then(Show);
}

// Change zone occupancy with fixed progress so readback isolates the rate change.
UEdGraphPin* PreviewSetDefenders(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Event,
    const DefenseType& Defense, const TCHAR* Count)
{
    auto* Set = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("SetIntPropertyByName"), Exec);
    Wire(Event, Set, TEXT("Object"));
    Pin(Set, TEXT("PropertyName"))->DefaultValue = Defense.CountField;
    Pin(Set, TEXT("Value"))->DefaultValue = Count;
    auto* Wait = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("Delay"), Then(Set));
    Pin(Wait, TEXT("Duration"))->DefaultValue = TEXT("0.45");
    return Then(Wait);
}

// Give each real stock HUD a separate render surface without changing its widget tree.
void PreviewSurface(UBlueprint* BP, USCS_Node* Root, const TCHAR* Name, float Z)
{
    auto* Node = BP->SimpleConstructionScript->CreateNode(UWidgetComponent::StaticClass(), FName(Name));
    auto* Widget = CastChecked<UWidgetComponent>(Node->ComponentTemplate);
    Widget->SetRelativeLocation(FVector(0, 0, Z));
    Widget->SetRelativeRotation(FRotator(0, 180, 0));
    Widget->SetDrawSize(PreviewWidgetSize);
    Widget->SetBlendMode(EWidgetBlendMode::Transparent);
    Widget->SetTwoSided(true);
    Widget->SetTickWhenOffscreen(true);
    Widget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Root->AddChildNode(Node);
}

// Read the rendered UMG surface directly because offscreen viewports can omit Slate.
UEdGraphPin* ExportPreview(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Component, const TCHAR* File)
{
    auto* Target = Call(Graph, UWidgetComponent::StaticClass(), TEXT("GetRenderTarget"), nullptr, Component);
    auto* Export = Call(Graph, UKismetRenderingLibrary::StaticClass(), TEXT("ExportRenderTarget"), Exec);
    Wire(Out(Target), Export, TEXT("TextureRenderTarget"));
    Wire(Out(Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("GetProjectSavedDirectory"))), Export, TEXT("FilePath"));
    Pin(Export, TEXT("FileName"))->DefaultValue = File;
    return Then(Export);
}

// Capture the local widget tree alongside the rendered image for Shipping verification.
UEdGraphPin* PreviewReadback(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Component, const DefenseBinding& Defense,
    UClass* LabelClass, UClass* SaveClass, const TCHAR* SlotName)
{
    auto* Hud = CastTo(Graph, Out(Call(Graph, UWidgetComponent::StaticClass(), TEXT("GetUserWidgetObject"), nullptr, Component)), Defense.Hud);
    auto* Bracket = Read(Graph, Defense.Hud, StockBracket, Hud);
    auto* Panel = FindCountdownCanvas(Graph, Bracket, Defense.Type);
    auto* Count = Out(Call(Graph, UPanelWidget::StaticClass(), TEXT("GetChildrenCount"), nullptr, Panel));
    auto* CountString = Call(Graph, UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"));
    Wire(Count, CountString, TEXT("InInt"));
    auto* CountColumn = Call(Graph, UKismetStringLibrary::StaticClass(), TEXT("Concat_StrStr"));
    Wire(Out(CountString), CountColumn, TEXT("A"));
    Pin(CountColumn, TEXT("B"))->DefaultValue = TEXT("|");
    auto* Child = Call(Graph, UPanelWidget::StaticClass(), TEXT("GetChildAt"), nullptr, Panel);
    Pin(Child, TEXT("Index"))->DefaultValue = CountdownCanvasIndex;
    auto* Label = CastTo(Graph, Out(Child), LabelClass);
    auto* Text = Read(Graph, LabelClass, TEXT("CountdownText"), Label);
    auto* Current = Out(Call(Graph, UTextBlock::StaticClass(), TEXT("GetText"), nullptr, Text));
    auto* String = Call(Graph, UKismetTextLibrary::StaticClass(), TEXT("Conv_TextToString"));
    Wire(Current, String, TEXT("InText"));
    auto* VisibleText = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("SelectString"));
    Wire(Out(Call(Graph, UWidget::StaticClass(), TEXT("IsVisible"), nullptr, Label)), VisibleText, TEXT("bPickA"));
    Wire(Out(String), VisibleText, TEXT("A"));
    Pin(VisibleText, TEXT("B"))->DefaultValue = TEXT("hidden");
    auto* Result = Call(Graph, UKismetStringLibrary::StaticClass(), TEXT("Concat_StrStr"));
    Wire(Out(CountColumn), Result, TEXT("A"));
    Wire(Out(VisibleText), Result, TEXT("B"));
    auto* Create = Call(Graph, UGameplayStatics::StaticClass(), TEXT("CreateSaveGameObject"), Exec);
    Pin(Create, TEXT("SaveGameClass"))->DefaultObject = SaveClass;
    auto* Set = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("SetStringPropertyByName"), Then(Create));
    Wire(Out(Create), Set, TEXT("Object"));
    Pin(Set, TEXT("PropertyName"))->DefaultValue = TEXT("Readback");
    Wire(Out(Result), Set, TEXT("Value"));
    auto* Save = Call(Graph, UGameplayStatics::StaticClass(), TEXT("SaveGameToSlot"), Then(Set));
    Wire(Out(Create), Save, TEXT("SaveGameObject"));
    Pin(Save, TEXT("SlotName"))->DefaultValue = SlotName;
    return Then(Save);
}

// Cook a standalone map that captures the stock HUDs and countdown transitions.
void MakePreviewFixture(const DefenseBinding& DropPod, const DefenseBinding& BlackBox, UClass* Label, UClass* Controller)
{
    auto* Uplink = PreviewEventClass(UplinkPath, DropPod.Event);
    auto* Refuel = PreviewEventClass(RefuelPath, DropPod.Event);
    auto* SaveBP = FKismetEditorUtilities::CreateBlueprint(USaveGame::StaticClass(), CreatePackage(PreviewSavePath),
        TEXT("SG_Capture"), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass(), TEXT("DefenseCountdown"));
    Member(SaveBP, TEXT("Readback"), UEdGraphSchema_K2::PC_String);
    Compile(SaveBP, true);
    auto* BP = Make(PreviewActorPath);
    auto* Root = BP->SimpleConstructionScript->CreateNode(USceneComponent::StaticClass(), TEXT("Root"));
    BP->SimpleConstructionScript->AddNode(Root);
    PreviewSurface(BP, Root, TEXT("UplinkScreen"), PreviewSpacing);
    PreviewSurface(BP, Root, TEXT("RefuelScreen"), 0.0f);
    PreviewSurface(BP, Root, TEXT("BlackBoxScreen"), -PreviewSpacing);
    Compile(BP, false);
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Begin = Node<UK2Node_Event>(Graph);
    Begin->EventReference.SetExternalMember(TEXT("ReceiveBeginPlay"), AActor::StaticClass());
    Begin->bOverrideFunction = true;
    Begin->AllocateDefaultPins();
    auto* WaitForPlayer = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("Delay"), Then(Begin));
    Pin(WaitForPlayer, TEXT("Duration"))->DefaultValue = TEXT("1.0");
    auto* Camera = Call(Graph, UGameplayStatics::StaticClass(), TEXT("GetActorOfClass"), Then(WaitForPlayer));
    Pin(Camera, TEXT("ActorClass"))->DefaultObject = ACameraActor::StaticClass();
    auto* Player = Out(Call(Graph, UGameplayStatics::StaticClass(), TEXT("GetPlayerController")));
    auto* View = Call(Graph, APlayerController::StaticClass(), TEXT("SetViewTargetWithBlend"), Then(Camera), Player);
    Wire(Out(Camera), View, TEXT("NewViewTarget"));
    auto* SpawnController = PreviewSpawn(Graph, Then(View), Controller);
    auto* UplinkScreen = Read(Graph, nullptr, TEXT("UplinkScreen"));
    auto* RefuelScreen = Read(Graph, nullptr, TEXT("RefuelScreen"));
    auto* BlackBoxScreen = Read(Graph, nullptr, TEXT("BlackBoxScreen"));
    auto* Active = PreviewHud(Graph, Then(SpawnController), Uplink, DropPod,
        TEXT("0.70"), TEXT("1"), UplinkScreen);
    auto* Empty = PreviewHud(Graph, Active, Refuel, DropPod,
        TEXT("0.34"), TEXT("0"), RefuelScreen);
    auto* BlackBoxEmpty = PreviewHud(Graph, Empty, BlackBox.Event, BlackBox,
        TEXT("0.35"), TEXT("0"), BlackBoxScreen);
    auto* Wait = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("Delay"), BlackBoxEmpty);
    Pin(Wait, TEXT("Duration"))->DefaultValue = TEXT("1.5");
    auto* Save = SaveBP->GeneratedClass.Get();
    auto* UplinkRead = PreviewReadback(Graph, Then(Wait), UplinkScreen, DropPod, Label, Save, TEXT("DC_Uplink"));
    auto* RefuelRead = PreviewReadback(Graph, UplinkRead, RefuelScreen, DropPod, Label, Save, TEXT("DC_Refuel"));
    auto* First = ExportPreview(Graph, RefuelRead, UplinkScreen, TEXT("DefenseUplink.exr"));
    auto* Second = ExportPreview(Graph, First, RefuelScreen, TEXT("DefenseRefuel.exr"));
    auto* RefuelHud = CastTo(Graph, Out(Call(Graph, UWidgetComponent::StaticClass(), TEXT("GetUserWidgetObject"), nullptr, RefuelScreen)), DropPod.Hud);
    auto* Recover = PreviewSetDefenders(Graph, Second, Read(Graph, DropPod.Hud, TEXT("Event"), RefuelHud), DropPod.Type, TEXT("1"));
    auto* Recovered = PreviewReadback(Graph, Recover, RefuelScreen, DropPod, Label, Save, TEXT("DC_RefuelRecovered"));

    auto* BlackBoxHud = CastTo(Graph, Out(Call(Graph, UWidgetComponent::StaticClass(), TEXT("GetUserWidgetObject"), nullptr, BlackBoxScreen)), BlackBox.Hud);
    auto* Event = Read(Graph, BlackBox.Hud, TEXT("Event"), BlackBoxHud);
    auto* Draining = PreviewReadback(Graph, Recovered, BlackBoxScreen, BlackBox, Label, Save, TEXT("DC_BlackBoxDraining"));
    auto* FailureImage = ExportPreview(Graph, Draining, BlackBoxScreen, TEXT("BlackBoxDraining.exr"));
    auto* One = PreviewSetDefenders(Graph, FailureImage, Event, BlackBox.Type, TEXT("1"));
    auto* OneRead = PreviewReadback(Graph, One, BlackBoxScreen, BlackBox, Label, Save, TEXT("DC_BlackBoxOne"));
    auto* Two = PreviewSetDefenders(Graph, OneRead, Event, BlackBox.Type, TEXT("2"));
    auto* TwoRead = PreviewReadback(Graph, Two, BlackBoxScreen, BlackBox, Label, Save, TEXT("DC_BlackBoxTwo"));
    auto* ActiveImage = ExportPreview(Graph, TwoRead, BlackBoxScreen, TEXT("BlackBoxCharging.exr"));

    // Cross the real stock failure threshold and let the HUD respond to the stock notification.
    auto* Nobody = PreviewSetDefenders(Graph, ActiveImage, Event, BlackBox.Type, TEXT("0"));
    auto* Depleted = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("SetFloatPropertyByName"), Nobody);
    Wire(Event, Depleted, TEXT("Object"));
    Pin(Depleted, TEXT("PropertyName"))->DefaultValue = TEXT("Progress");
    Pin(Depleted, TEXT("Value"))->DefaultValue = TEXT("-0.01");
    auto* Notify = Call(Graph, BlackBox.Event, TEXT("OnRep_Progress"), Then(Depleted), Event);
    auto* WaitForFailure = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("Delay"), Then(Notify));
    Pin(WaitForFailure, TEXT("Duration"))->DefaultValue = TEXT("0.45");
    auto* ResetRead = PreviewReadback(Graph, Then(WaitForFailure), BlackBoxScreen, BlackBox, Label, Save, TEXT("DC_BlackBoxReset"));
    auto* Shot = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("ExecuteConsoleCommand"), ResetRead);
    Pin(Shot, TEXT("Command"))->DefaultValue = TEXT("Shot");
    Compile(BP, true);

    auto* Map = UWorld::CreateWorld(EWorldType::Editor, false, PreviewMapName, CreatePackage(PreviewMapPath));
    Map->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    const FVector Viewpoint(-900, 0, 0);
    auto* CameraActor = Map->SpawnActor<ACameraActor>(Viewpoint, FRotator::ZeroRotator);
    CameraActor->GetCameraComponent()->SetProjectionMode(ECameraProjectionMode::Orthographic);
    CameraActor->GetCameraComponent()->SetOrthoWidth(PreviewWidth);
    check(Map->SpawnActor(APlayerStart::StaticClass(), &Viewpoint));
    check(Map->SpawnActor(BP->GeneratedClass));
    const FString File = FPackageName::LongPackageNameToFilename(PreviewMapPath, FPackageName::GetMapPackageExtension());
    check(UPackage::SavePackage(Map->GetOutermost(), Map, RF_Public | RF_Standalone, *File,
        GError, nullptr, false, true, SAVE_NoError));
}
