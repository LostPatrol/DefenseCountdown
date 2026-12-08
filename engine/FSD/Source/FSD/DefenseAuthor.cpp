// Author the local HUD overlay and the Pak's two cooked Blueprint assets.
#include "DefenseAuthor.h"

#include "AssetRegistry/AssetRegistryState.h"
#include "AssetRegistryModule.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/WidgetComponent.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/SaveGame.h"
#include "GameFramework/WorldSettings.h"
#include "K2Node_CallFunction.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_Self.h"
#include "K2Node_SpawnActorFromClass.h"
#include "K2Node_VariableGet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/KismetTextLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "WidgetBlueprint.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, FSD, "FSD");

namespace
{
// Bind each stock HUD to its event and the exact reflected Blueprint signature.
struct DefenseType
{
    const TCHAR* EventPath;
    const TCHAR* HudPath;
    const TCHAR* CountField;
    const TCHAR* BonusInput;
    const TCHAR* BonusOutput;
    const TCHAR* EventTitleField;
    const TCHAR* PaintFunction;
    const TCHAR* RefreshFunction;
    bool bBracketInRetainer;
};

// Uplink and Fuel Cells share the drop-pod event base and HUD.
constexpr DefenseType DropPodDefense{
    TEXT("/Game/GameElements/Objectives/Salvage/EVENT_DropPodDefense_Base"),
    TEXT("/Game/UI/MainOnscreenHUD/Events/HUD_Salvage_Defend"),
    TEXT("DefendingPlayerCount"), TEXT("DefendingPlayers"), TEXT("ReturnValue"), TEXT("EventText"),
    TEXT("PaintSeconds"), TEXT("RefreshWidget"), false
};

// Black Box retains the space-separated replicated field and an ordinary out pin.
constexpr DefenseType BlackBoxDefense{
    TEXT("/Game/GameElements/Objectives/DeepDive/Defense/EVENT_Defense_Base"),
    TEXT("/Game/UI/MainOnscreenHUD/Events/HUD_Defend_Event"),
    TEXT("Defending player count"), TEXT("DefendingPlayerCount"), TEXT("DefenseBonus"), TEXT("Event Text"),
    TEXT("PaintBlackBoxSeconds"), TEXT("RefreshBlackBoxWidget"), true
};

// Pair the reflected references with the typed stubs used to generate K2 calls.
struct DefenseBinding
{
    const DefenseType& Type;
    UClass* Event;
    UClass* Hud;
};

// The registry contains only the two owned packages. Stock paths are authoring fixtures.
constexpr TCHAR StockTitlePath[] = TEXT("/Game/UI/MainOnscreenHUD/Standard/HUD_DefaultLabel");
constexpr TCHAR LabelPath[] = TEXT("/Game/DefenseCountdown/WBP_DefenseSeconds");
constexpr TCHAR InitPath[] = TEXT("/Game/DefenseCountdown/InitCave");
// The timer calls the same local poll for both defense HUDs.
constexpr TCHAR PollFunction[] = TEXT("RefreshDefenseHud");
// Sample both replicated inputs even when team size changes between defender updates.
constexpr TCHAR RefreshSeconds[] = TEXT("0.15");
// Leave a small gap between the measured title and the matching countdown.
constexpr TCHAR HeaderGap[] = TEXT("10.0");
// Account for the stock title wrapper's line layout when aligning the glyph baselines.
constexpr TCHAR HeaderBaselineInset[] = TEXT("3.0");
// Keep the failure color distinct while sharing the title font and effects.
constexpr TCHAR FailureColor[] = TEXT("(SpecifiedColor=(R=1.0,G=0.30,B=0.24,A=1.0),ColorUseRule=UseColor_Specified)");
// The stock bracket or its retainer occupies slot zero of the canvas.
constexpr TCHAR CountdownCanvasIndex[] = TEXT("1");
constexpr TCHAR StockBracket[] = TEXT("Basic_HUD_BracketWindowBigWindowBracketBig");

#include "DefenseGraph.inl"

// Compile and persist one generated editor asset, including its dependency metadata.
void Compile(UBlueprint* Blueprint, bool bSave)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::None, &Log);
    checkf(Log.NumErrors == 0 && Blueprint->Status != BS_Error, TEXT("Blueprint did not compile: %s"), *Blueprint->GetPathName());
    if (!bSave) return;
    auto* Package = Blueprint->GetOutermost();
    FAssetRegistryModule::AssetCreated(Blueprint);
    Package->MarkPackageDirty();
    check(UPackage::SavePackage(Package, Blueprint, RF_Public | RF_Standalone,
        *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension())));
}

// Create an actor or widget Blueprint in its eventual object namespace.
UBlueprint* Make(const TCHAR* Path, bool bWidget = false)
{
    const FName Name(*FPackageName::GetLongPackageAssetName(Path));
    return FKismetEditorUtilities::CreateBlueprint(bWidget ? UUserWidget::StaticClass() : AActor::StaticClass(),
        CreatePackage(Path), Name, BPTYPE_Normal, bWidget ? UWidgetBlueprint::StaticClass() : UBlueprint::StaticClass(),
        bWidget ? UWidgetBlueprintGeneratedClass::StaticClass() : UBlueprintGeneratedClass::StaticClass(), TEXT("DefenseCountdown"));
}

// Declare a member with the UE4.27 reflected type of the stock or owned field.
void Member(UBlueprint* Blueprint, const TCHAR* Name, FName Category, UClass* Class = nullptr)
{
    check(FBlueprintEditorUtils::AddMemberVariable(Blueprint, FName(Name), Type(Category, Class)));
}

// Stub the stock event signature. The cooked shipping import resolves the real function.
UClass* MakeEventStub(const DefenseType& Defense)
{
    auto* BP = Make(Defense.EventPath);
    Member(BP, TEXT("Progress"), UEdGraphSchema_K2::PC_Float);
    Member(BP, TEXT("InitialProgress"), UEdGraphSchema_K2::PC_Float);
    Member(BP, TEXT("Duration"), UEdGraphSchema_K2::PC_Float);
    Member(BP, Defense.CountField, UEdGraphSchema_K2::PC_Int);
    Member(BP, Defense.EventTitleField, UEdGraphSchema_K2::PC_Text);
    Member(BP, TEXT("FixtureMultiplier"), UEdGraphSchema_K2::PC_Float);
    auto* Entry = Function(BP, TEXT("GetDefenderBonus"));
    Entry->AddExtraFlags(FUNC_BlueprintPure);
    Entry->CreateUserDefinedPin(Defense.BonusInput, Type(UEdGraphSchema_K2::PC_Int), EGPD_Output);
    auto* Graph = Entry->GetGraph();
    auto* Result = Node<UK2Node_FunctionResult>(Graph);
    Result->AllocateDefaultPins();
    auto* Value = Result->CreateUserDefinedPin(Defense.BonusOutput, Type(UEdGraphSchema_K2::PC_Float), EGPD_Input);
    Wire(Read(Graph, nullptr, TEXT("FixtureMultiplier")), Value);
    // The Shipping fixture uses the stock progress notification to exercise failure.
    Function(BP, TEXT("OnRep_Progress"));
    Compile(BP, true);
    return BP->GeneratedClass;
}

// Declare the text block exposed by the game's styled label Blueprint.
UClass* MakeStockTitleStub()
{
    auto* BP = Make(StockTitlePath, true);
    Member(BP, TEXT("Label"), UEdGraphSchema_K2::PC_Object, UTextBlock::StaticClass());
    Compile(BP, true);
    return BP->GeneratedClass;
}

// Declare the stock HUD members used to position the independent countdown.
UClass* MakeHudStub(const DefenseType& Defense, UClass* Event, UClass* Title)
{
    auto* BP = CastChecked<UWidgetBlueprint>(Make(Defense.HudPath, true));
    Member(BP, TEXT("Event"), UEdGraphSchema_K2::PC_Object, Event);
    Member(BP, TEXT("Header"), UEdGraphSchema_K2::PC_Object, Title);
    Member(BP, StockBracket, UEdGraphSchema_K2::PC_Object, UWidget::StaticClass());
    Member(BP, TEXT("VerticalBox_InProgress"), UEdGraphSchema_K2::PC_Object, UVerticalBox::StaticClass());
    Compile(BP, true);
    return BP->GeneratedClass;
}

// Keep the add-on widget to one non-interactive text block.
UClass* MakeLabel()
{
    auto* BP = CastChecked<UWidgetBlueprint>(Make(LabelPath, true));
    auto* Tree = BP->WidgetTree;
    auto* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CountdownText"));
    Tree->RootWidget = Text;
    Text->bIsVariable = true;
    Text->SetVisibility(ESlateVisibility::HitTestInvisible);
    Compile(BP, true);
    return BP->GeneratedClass;
}

// Convert the right edge of the centered title from title space to canvas space.
UEdGraphPin* PositionAtHeader(UEdGraph* Graph, UEdGraphPin* Exec,
    UEdGraphPin* Header, UEdGraphPin* Canvas, UEdGraphPin* Label, UEdGraphPin* Visible)
{
    auto* Slate = USlateBlueprintLibrary::StaticClass();
    auto* HeaderGeometry = Out(Call(Graph, UWidget::StaticClass(), TEXT("GetCachedGeometry"), nullptr, Header));
    auto* FullSize = Call(Graph, Slate, TEXT("GetLocalSize"));
    Wire(HeaderGeometry, FullSize, TEXT("Geometry"));
    auto* Center = Math(Graph, TEXT("Multiply_Vector2DFloat"), Out(FullSize), nullptr, TEXT("0.5"));
    auto* DesiredSize = Out(Call(Graph, UWidget::StaticClass(), TEXT("GetDesiredSize"), nullptr, Header));
    auto* TextSize = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("BreakVector2D"));
    Wire(DesiredSize, TextSize, TEXT("InVec"));
    auto* Ready = Math(Graph, TEXT("Greater_FloatFloat"), Pin(TextSize, TEXT("X")), nullptr, TEXT("0.0"));
    auto* Show = Branch(Graph, Exec, Math(Graph, TEXT("BooleanAND"), Visible, Ready));
    auto* Hide = Call(Graph, UWidget::StaticClass(), TEXT("SetVisibility"), Pin(Show, TEXT("else")), Label);
    Pin(Hide, TEXT("InVisibility"))->DefaultValue = TEXT("Collapsed");

    auto* HalfTextWidth = Math(Graph, TEXT("Multiply_FloatFloat"), Pin(TextSize, TEXT("X")), nullptr, TEXT("0.5"));
    auto* Offset = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("MakeVector2D"));
    Wire(Math(Graph, TEXT("Add_FloatFloat"), HalfTextWidth, nullptr, HeaderGap), Offset, TEXT("X"));
    Pin(Offset, TEXT("Y"))->DefaultValue = HeaderBaselineInset;
    auto* ToAbsolute = Call(Graph, Slate, TEXT("LocalToAbsolute"));
    Wire(HeaderGeometry, ToAbsolute, TEXT("Geometry"));
    Wire(Math(Graph, TEXT("Add_Vector2DVector2D"), Center, Out(Offset)), ToAbsolute, TEXT("LocalCoordinate"));
    auto* ToCanvas = Call(Graph, Slate, TEXT("AbsoluteToLocal"));
    Wire(Out(Call(Graph, UWidget::StaticClass(), TEXT("GetCachedGeometry"), nullptr, Canvas)), ToCanvas, TEXT("Geometry"));
    Wire(Out(ToAbsolute), ToCanvas, TEXT("AbsoluteCoordinate"));
    auto* Slot = Call(Graph, UWidgetLayoutLibrary::StaticClass(), TEXT("SlotAsCanvasSlot"));
    Wire(Label, Slot, TEXT("Widget"));
    auto* Move = Call(Graph, UCanvasPanelSlot::StaticClass(), TEXT("SetPosition"), Then(Show), Out(Slot));
    Wire(Out(ToCanvas), Move, TEXT("InPosition"));
    auto* Reveal = Call(Graph, UWidget::StaticClass(), TEXT("SetVisibility"), Then(Move), Label);
    Pin(Reveal, TEXT("InVisibility"))->DefaultValue = TEXT("HitTestInvisible");
    return Then(Reveal);
}

// Add seconds using the original per-tick rate, including its empty-zone failure rule.
void MakePaint(UBlueprint* Blueprint, const DefenseBinding& Defense, UClass* LabelClass)
{
    auto* EventClass = Defense.Event;
    auto* Entry = Function(Blueprint, Defense.Type.PaintFunction);
    auto* Event = Entry->CreateUserDefinedPin(TEXT("DefenseEvent"), Type(UEdGraphSchema_K2::PC_Object, EventClass), EGPD_Output);
    auto* Label = Entry->CreateUserDefinedPin(TEXT("Label"), Type(UEdGraphSchema_K2::PC_Object, LabelClass), EGPD_Output);
    auto* Header = Entry->CreateUserDefinedPin(TEXT("Header"), Type(UEdGraphSchema_K2::PC_Object, UTextBlock::StaticClass()), EGPD_Output);
    auto* Canvas = Entry->CreateUserDefinedPin(TEXT("Canvas"), Type(UEdGraphSchema_K2::PC_Object, UCanvasPanel::StaticClass()), EGPD_Output);
    auto* InProgress = Entry->CreateUserDefinedPin(TEXT("InProgress"), Type(UEdGraphSchema_K2::PC_Object, UVerticalBox::StaticClass()), EGPD_Output);
    auto* Graph = Entry->GetGraph();
    auto* PanelVisible = Out(Call(Graph, UWidget::StaticClass(), TEXT("IsVisible"), nullptr, InProgress));
    auto* Visible = Math(Graph, TEXT("BooleanAND"), PanelVisible, Valid(Graph, Event));
    auto* Placed = PositionAtHeader(Graph, Then(Entry), Header, Canvas, Label, Visible);
    auto* Progress = Read(Graph, EventClass, TEXT("Progress"), Event);
    auto* Initial = Read(Graph, EventClass, TEXT("InitialProgress"), Event);
    auto* Duration = Read(Graph, EventClass, TEXT("Duration"), Event);
    auto* Count = Read(Graph, EventClass, Defense.Type.CountField, Event);
    auto* HasDefenders = Math(Graph, TEXT("Greater_IntInt"), Count, nullptr, TEXT("0"));
    auto* Bonus = Call(Graph, EventClass, TEXT("GetDefenderBonus"), nullptr, Event);
    Wire(Count, Bonus, Defense.Type.BonusInput);

    // The stock tick subtracts twice the base speed if the zone is empty.
    auto* Factor = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("SelectFloat"));
    Wire(HasDefenders, Factor, TEXT("bPickA"));
    Wire(Pin(Bonus, Defense.Type.BonusOutput), Factor, TEXT("A"));
    Pin(Factor, TEXT("B"))->DefaultValue = TEXT("2.0");
    auto* Remaining = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("SelectFloat"));
    Wire(HasDefenders, Remaining, TEXT("bPickA"));
    auto* ToFull = Math(Graph, TEXT("Subtract_FloatFloat"), nullptr, Progress);
    Pin(ToFull->GetOwningNode(), TEXT("A"))->DefaultValue = TEXT("1.0");
    Wire(ToFull, Remaining, TEXT("A"));
    Wire(Progress, Remaining, TEXT("B"));
    auto* Span = Math(Graph, TEXT("Subtract_FloatFloat"), nullptr, Initial);
    Pin(Span->GetOwningNode(), TEXT("A"))->DefaultValue = TEXT("1.0");
    auto* Denominator = Math(Graph, TEXT("Multiply_FloatFloat"), Span, Out(Factor));
    auto* SafeDenominator = Math(Graph, TEXT("FMax"), Denominator, nullptr, TEXT("0.000001"));
    auto* Distance = Math(Graph, TEXT("FMax"), Out(Remaining), nullptr, TEXT("0.0"));
    auto* Numerator = Math(Graph, TEXT("Multiply_FloatFloat"), Distance, Duration);
    auto* Seconds = Math(Graph, TEXT("Divide_FloatFloat"), Numerator, SafeDenominator);
    auto* Round = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("FCeil"));
    // Keep a float rounding error at an integer boundary from adding a second.
    Wire(Math(Graph, TEXT("Subtract_FloatFloat"), Seconds, nullptr, TEXT("0.0001")), Round, TEXT("A"));
    auto* String = Call(Graph, UKismetStringLibrary::StaticClass(), TEXT("Conv_IntToString"));
    Wire(Out(Round), String, TEXT("InInt"));
    auto* Prefix = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("SelectString"));
    Wire(HasDefenders, Prefix, TEXT("bPickA"));
    Pin(Prefix, TEXT("B"))->DefaultValue = TEXT("FAIL  ");
    auto* WithPrefix = Call(Graph, UKismetStringLibrary::StaticClass(), TEXT("Concat_StrStr"));
    Wire(Out(Prefix), WithPrefix, TEXT("A"));
    Wire(Out(String), WithPrefix, TEXT("B"));
    auto* WithUnit = Call(Graph, UKismetStringLibrary::StaticClass(), TEXT("Concat_StrStr"));
    Wire(Out(WithPrefix), WithUnit, TEXT("A"));
    Pin(WithUnit, TEXT("B"))->DefaultValue = TEXT(" s");
    auto* DisplayString = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("SelectString"));
    Wire(Math(Graph, TEXT("Greater_FloatFloat"), Denominator, nullptr, TEXT("0.0")), DisplayString, TEXT("bPickA"));
    Wire(Out(WithUnit), DisplayString, TEXT("A"));
    Pin(DisplayString, TEXT("B"))->DefaultValue = TEXT("--");
    auto* DisplayText = Call(Graph, UKismetTextLibrary::StaticClass(), TEXT("Conv_StringToText"));
    Wire(Out(DisplayString), DisplayText, TEXT("InString"));
    auto* Text = Read(Graph, LabelClass, TEXT("CountdownText"), Label);
    // Read the live title style so locale-dependent fonts and outlines are retained.
    auto* Style = UTextBlock::StaticClass();
    auto* Font = Call(Graph, Style, TEXT("SetFont"), Placed, Text);
    Wire(Read(Graph, Style, TEXT("Font"), Header), Font, TEXT("InFontInfo"));
    auto* ShadowOffset = Call(Graph, Style, TEXT("SetShadowOffset"), Then(Font), Text);
    Wire(Read(Graph, Style, TEXT("ShadowOffset"), Header), ShadowOffset, TEXT("InShadowOffset"));
    auto* ShadowColor = Call(Graph, Style, TEXT("SetShadowColorAndOpacity"), Then(ShadowOffset), Text);
    Wire(Read(Graph, Style, TEXT("ShadowColorAndOpacity"), Header), ShadowColor, TEXT("InShadowColorAndOpacity"));
    auto* SetText = Call(Graph, Style, TEXT("SetText"), Then(ShadowColor), Text);
    Wire(Out(DisplayText), SetText, TEXT("InText"));
    auto* State = Branch(Graph, Then(SetText), HasDefenders);
    auto* Normal = Call(Graph, Style, TEXT("SetColorAndOpacity"), Then(State), Text);
    Wire(Read(Graph, Style, TEXT("ColorAndOpacity"), Header), Normal, TEXT("InColorAndOpacity"));
    auto* Failure = Call(Graph, Style, TEXT("SetColorAndOpacity"), Pin(State, TEXT("else")), Text);
    Pin(Failure, TEXT("InColorAndOpacity"))->DefaultValue = FailureColor;
}

// The Black Box puts the bracket and the progress title inside a retainer.
UEdGraphPin* FindCountdownCanvas(UEdGraph* Graph, UEdGraphPin* Bracket, const DefenseType& Defense)
{
    auto* Panel = Out(Call(Graph, UWidget::StaticClass(), TEXT("GetParent"), nullptr, Bracket));
    if (Defense.bBracketInRetainer)
        Panel = Out(Call(Graph, UWidget::StaticClass(), TEXT("GetParent"), nullptr, Panel));
    return CastTo(Graph, Panel, UCanvasPanel::StaticClass());
}

// Connect one local label to an existing stock HUD instance.
void MakeRefresh(UBlueprint* Blueprint, const DefenseBinding& Defense, UClass* TitleClass, UClass* LabelClass)
{
    auto* HudClass = Defense.Hud;
    auto* Entry = Function(Blueprint, Defense.Type.RefreshFunction);
    auto* Hud = Entry->CreateUserDefinedPin(TEXT("Hud"), Type(UEdGraphSchema_K2::PC_Object, HudClass), EGPD_Output);
    auto* Graph = Entry->GetGraph();
    auto* Event = Read(Graph, HudClass, TEXT("Event"), Hud);
    auto* Header = Read(Graph, HudClass, TEXT("Header"), Hud);
    auto* Bracket = Read(Graph, HudClass, StockBracket, Hud);
    auto* InProgress = Read(Graph, HudClass, TEXT("VerticalBox_InProgress"), Hud);
    auto* HasHeader = Branch(Graph, Then(Entry), Valid(Graph, Header));
    auto* Title = Read(Graph, TitleClass, TEXT("Label"), Header);
    auto* HasTitle = Branch(Graph, Then(HasHeader), Valid(Graph, Title));
    auto* HasBracket = Branch(Graph, Then(HasTitle), Valid(Graph, Bracket));
    auto* HasPanel = Branch(Graph, Then(HasBracket), Valid(Graph, InProgress));
    auto* Canvas = FindCountdownCanvas(Graph, Bracket, Defense.Type);
    auto* CheckParent = Branch(Graph, Then(HasPanel), Valid(Graph, Canvas));
    auto* Child = Call(Graph, UPanelWidget::StaticClass(), TEXT("GetChildAt"), nullptr, Canvas);
    Pin(Child, TEXT("Index"))->DefaultValue = CountdownCanvasIndex;
    auto* Label = CastTo(Graph, Out(Child), LabelClass);
    auto* Existing = Branch(Graph, Then(CheckParent), Valid(Graph, Label));
    auto Paint = [&](UEdGraphPin* Exec, UEdGraphPin* CurrentLabel) {
        auto* Update = Call(Graph, Blueprint->SkeletonGeneratedClass, Defense.Type.PaintFunction, Exec);
        Wire(Event, Update, TEXT("DefenseEvent"));
        Wire(CurrentLabel, Update, TEXT("Label"));
        Wire(Title, Update, TEXT("Header"));
        Wire(Canvas, Update, TEXT("Canvas"));
        Wire(InProgress, Update, TEXT("InProgress"));
    };
    Paint(Then(Existing), Label);

    // Add only the countdown to the stock canvas, leaving the existing HUD layout intact.
    auto* Occupied = Branch(Graph, Pin(Existing, TEXT("else")), Valid(Graph, Out(Child)));
    auto* Create = Call(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("Create"), Pin(Occupied, TEXT("else")));
    Pin(Create, TEXT("WidgetType"))->DefaultObject = LabelClass;
    Wire(Out(Call(Graph, UUserWidget::StaticClass(), TEXT("GetOwningPlayer"), nullptr, Hud)), Create, TEXT("OwningPlayer"));
    auto* NewLabel = CastTo(Graph, Out(Create), LabelClass);
    auto* CheckLabel = Branch(Graph, Then(Create), Valid(Graph, NewLabel));
    auto* Attach = Call(Graph, UCanvasPanel::StaticClass(), TEXT("AddChildToCanvas"), Then(CheckLabel), Canvas);
    Wire(NewLabel, Attach, TEXT("Content"));
    auto* Attached = Branch(Graph, Then(Attach), Valid(Graph, Out(Attach)));
    auto* Alignment = Call(Graph, UCanvasPanelSlot::StaticClass(), TEXT("SetAlignment"), Then(Attached), Out(Attach));
    Pin(Alignment, TEXT("InAlignment"))->DefaultValue = TEXT("(X=0.0,Y=0.5)");
    auto* AutoSize = Call(Graph, UCanvasPanelSlot::StaticClass(), TEXT("SetAutoSize"), Then(Alignment), Out(Attach));
    Pin(AutoSize, TEXT("InbAutoSize"))->DefaultValue = TEXT("true");
    Paint(Then(AutoSize), NewLabel);
}

// Poll live local HUDs without adding a network actor or changing mission data.
UClass* MakeController(TArrayView<const DefenseBinding> Defenses, UClass* Title, UClass* Label)
{
    auto* BP = Make(InitPath);
    for (const auto& Defense : Defenses) MakePaint(BP, Defense, Label);
    Compile(BP, false);
    for (const auto& Defense : Defenses) MakeRefresh(BP, Defense, Title, Label);
    Compile(BP, false);
    auto* Poll = Function(BP, PollFunction);
    auto* Graph = Poll->GetGraph();
    auto* Next = Then(Poll);
    for (const auto& Defense : Defenses)
    {
        auto* Find = Call(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("GetAllWidgetsOfClass"), Next);
        Pin(Find, TEXT("WidgetClass"))->DefaultObject = Defense.Hud;
        Pin(Find, TEXT("TopLevelOnly"))->DefaultValue = TEXT("false");
        auto* Loop = ForEach(Graph, Then(Find), Pin(Find, TEXT("FoundWidgets")));
        auto* Update = Call(Graph, BP->SkeletonGeneratedClass, Defense.Type.RefreshFunction, Pin(Loop, TEXT("LoopBody")));
        Wire(CastTo(Graph, Pin(Loop, TEXT("Array Element")), Defense.Hud), Update, TEXT("Hud"));
        Next = Pin(Loop, TEXT("Completed"));
    }
    auto* Events = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Begin = Node<UK2Node_Event>(Events);
    Begin->EventReference.SetExternalMember(TEXT("ReceiveBeginPlay"), AActor::StaticClass());
    Begin->bOverrideFunction = true;
    Begin->AllocateDefaultPins();
    auto* Self = Node<UK2Node_Self>(Events);
    Self->AllocateDefaultPins();
    auto* Timer = Call(Events, UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"), Then(Begin));
    Wire(Pin(Self, TEXT("self")), Timer, TEXT("Object"));
    Pin(Timer, TEXT("FunctionName"))->DefaultValue = PollFunction;
    Pin(Timer, TEXT("Time"))->DefaultValue = RefreshSeconds;
    Pin(Timer, TEXT("bLooping"))->DefaultValue = TEXT("true");
    Compile(BP, true);
    return BP->GeneratedClass;
}

#include "DefensePreview.inl"

// Exclude all editor-only stock-path stubs from the installable registry.
bool WriteRegistry(const FString& Input, const FString& Output)
{
    TUniquePtr<FArchive> Source(IFileManager::Get().CreateFileReader(*Input));
    FAssetRegistryState State;
    if (!Source || !State.Load(*Source))
    {
        UE_LOG(LogTemp, Error, TEXT("Could not read cooked asset registry: %s"), *Input);
        return false;
    }
    TSet<FName> Packages{ FName(InitPath), FName(LabelPath) };
    FAssetRegistrySerializationOptions Options;
    Options.bSerializeAssetRegistry = true;
    Options.bSerializePackageData = true;
    State.PruneAssetData(Packages, {}, Options);
    for (const auto& Package : Packages)
    {
        if (State.GetAssetsByPackageName(Package).Num() != 0) continue;
        UE_LOG(LogTemp, Error, TEXT("Cooked registry has no entry for %s"), *Package.ToString());
        return false;
    }
    TArray<FAssetData> Assets;
    State.GetAllAssets({}, Assets);
    if (Assets.ContainsByPredicate([&Packages](const FAssetData& Asset) { return !Packages.Contains(Asset.PackageName); }))
        return false;
    TUniquePtr<FArchive> Target(IFileManager::Get().CreateFileWriter(*Output));
    return Target && State.Save(*Target, Options);
}
}

// Build the local UI assets or write the release registry from cooked output.
int32 UDefenseAuthorCommandlet::Main(const FString& Params)
{
    FString Input, Output;
    if (FParse::Value(*Params, TEXT("RegistryInput="), Input) && FParse::Value(*Params, TEXT("RegistryOutput="), Output))
        return WriteRegistry(Input, Output) ? 0 : 1;
    auto* Title = MakeStockTitleStub();
    auto* DropPod = MakeEventStub(DropPodDefense);
    auto* BlackBox = MakeEventStub(BlackBoxDefense);
    const DefenseBinding Defenses[]{
        {DropPodDefense, DropPod, MakeHudStub(DropPodDefense, DropPod, Title)},
        {BlackBoxDefense, BlackBox, MakeHudStub(BlackBoxDefense, BlackBox, Title)}
    };
    auto* Label = MakeLabel();
    auto* Controller = MakeController(Defenses, Title, Label);
    if (FParse::Param(*Params, TEXT("PreviewFixture"))) MakePreviewFixture(Defenses[0], Defenses[1], Label, Controller);
    UE_LOG(LogTemp, Display, TEXT("DEFENSE_COUNTDOWN_GENERATED"));
    return 0;
}
