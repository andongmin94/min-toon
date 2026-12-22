#include "MinToonLibrary.h"

#include "Components/MeshComponent.h"
#include "Editor.h"
#include "Misc/MessageDialog.h"
#include "Modules/ModuleManager.h"
#include "ScopedTransaction.h"
#include "Subsystems/EditorActorSubsystem.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "MinToonEditor"

namespace
{
const FString Root = TEXT("/Game/MinToon");

void Report(const FString& Error)
{
    if (!Error.IsEmpty())
    {
        FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Error), LOCTEXT("Title", "MinToon"));
    }
}

void CreateStarter()
{
    FString Error;
    const TArray<UObject*> Assets = UMinToonLibrary::CreateStarterAssets(Root, FMinToonSettings{}, Error);
    if (Error.IsEmpty())
    {
        GEditor->SyncBrowserToObjects(Assets);
    }
    Report(Error);
}

void StylizeSelected()
{
    const FScopedTransaction Transaction(LOCTEXT("Apply", "MinToon stylize"));
    bool bApplied = false;
    for (AActor* Actor : GEditor->GetEditorSubsystem<UEditorActorSubsystem>()->GetSelectedLevelActors())
    {
        if (Actor && Actor->FindComponentByClass<UMeshComponent>())
        {
            FString Error;
            UMinToonLibrary::StylizeActor(Actor, Root / TEXT("V13"), FString(), true, Error);
            if (!Error.IsEmpty())
            {
                Report(Error);
                return;
            }
            bApplied = true;
        }
    }
    if (!bApplied)
    {
        Report(TEXT("Select one or more actors with static or skeletal meshes."));
    }
}

void ApplyLighting()
{
    const FScopedTransaction Transaction(LOCTEXT("Lighting", "MinToon lighting preset"));
    Report(UMinToonLibrary::ApplyLightingPreset());
}
}

class FMinToonEditorModule final : public IModuleInterface
{
public:
    void StartupModule() override
    {
        UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(
            this, &FMinToonEditorModule::RegisterMenus));
    }

    void ShutdownModule() override
    {
        UToolMenus::UnRegisterStartupCallback(this);
        UToolMenus::UnregisterOwner(this);
    }

private:
    void RegisterMenus()
    {
        FToolMenuOwnerScoped Owner(this);
        UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
        UToolMenu* Submenu = Menu->AddSubMenu(this, "Tools", "MinToon", LOCTEXT("Title", "MinToon"),
            LOCTEXT("Tooltip", "Native toon material authoring"));
        FToolMenuSection& Section = Submenu->FindOrAddSection("MinToon");
        Section.AddMenuEntry("MinToon.CreateStarter", LOCTEXT("Create", "Create starter materials"),
            LOCTEXT("CreateTip", "Create a profile, material and instance in /Game/MinToon."),
            FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(CreateStarter)));
        Section.AddMenuEntry("MinToon.StylizeSelected", LOCTEXT("Style", "Stylize selected actors"),
            LOCTEXT("StyleTip", "Apply per-slot materials and outlines from /Game/MinToon/V13."),
            FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(StylizeSelected)));
        Section.AddMenuEntry("MinToon.LightingPreset", LOCTEXT("Lights", "Apply lighting preset"),
            LOCTEXT("LightsTip", "Add or tune sun, sky, fog and post process for this level."),
            FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(ApplyLighting)));
    }
};

IMPLEMENT_MODULE(FMinToonEditorModule, MinToonEditor)
#undef LOCTEXT_NAMESPACE
