#include "AlsEditorModule.h"

#include "Modules/ModuleManager.h"

#if WITH_EDITOR
#include "AlsBlueprintMoveAbility.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Logging/MessageLog.h"
#include "MessageLogModule.h"
#include "Misc/CoreDelegates.h"
#include "Misc/UObjectToken.h"

DEFINE_LOG_CATEGORY_STATIC(LogAlsMoveAudit, Log, All);

class FAlsEditorModule final : public IModuleInterface
{
	const FName Listing = TEXT("ALSBlueprintMoveAudit");
	TSet<TWeakObjectPtr<UBlueprint>> Watched;

public:
	virtual void StartupModule() override
	{
		if (GEditor) Bind();
		else FCoreDelegates::GetOnPostEngineInit().AddRaw(this, &FAlsEditorModule::Bind);
	}

	virtual void ShutdownModule() override
	{
		FCoreDelegates::GetOnPostEngineInit().RemoveAll(this);
		if (GEditor) GEditor->OnBlueprintPreCompile().RemoveAll(this);
		for (const auto& Weak : Watched)
		{
			if (auto* Blueprint = Weak.Get()) Blueprint->OnCompiled().RemoveAll(this);
		}
		if (auto* Log = FModuleManager::GetModulePtr<FMessageLogModule>("MessageLog"))
		{
			Log->UnregisterLogListing(Listing);
		}
	}

private:
	void Bind()
	{
		if (!GEditor) return;
		if (!IsRunningCommandlet())
		{
			FModuleManager::LoadModuleChecked<FMessageLogModule>("MessageLog").RegisterLogListing(
				Listing, NSLOCTEXT("ALS", "BlueprintMoveAudit", "ALS Blueprint Move Audit"));
		}
		GEditor->OnBlueprintPreCompile().AddRaw(this, &FAlsEditorModule::Watch);
	}

	void Watch(UBlueprint* Blueprint)
	{
		if (!Blueprint || !Blueprint->ParentClass || !Blueprint->ParentClass->IsChildOf<UAlsBlueprintMoveAbility>() ||
		    Watched.Contains(Blueprint)) return;

		// Compile replaces the CDO. Defer inspection until this specific Blueprint has finished reinstancing.
		for (auto It = Watched.CreateIterator(); It; ++It)
		{
			if (!It->IsValid()) It.RemoveCurrent();
		}
		Watched.Add(Blueprint);
		Blueprint->OnCompiled().AddRaw(this, &FAlsEditorModule::Audit);
	}

	void Audit(UBlueprint* Blueprint)
	{
		if (!Blueprint || !Blueprint->GeneratedClass) return;
		const auto* Ability = Cast<UAlsBlueprintMoveAbility>(Blueprint->GeneratedClass->GetDefaultObject());
		if (!Ability) return;
		const auto Result = Ability->AuditPredictionData();
		if (Blueprint->Status == BS_Error && Result.Passed()) return;
		const FString Detail = FString::Printf(TEXT("%s: %s"), *GetPathNameSafe(Ability->PredictionData.GetScriptStruct()), *Result.Describe());
		if (Result.Passed())
		{
			UE_LOG(LogAlsMoveAudit, Display, TEXT("ALS_MOVE_AUDIT %s %s"), *Blueprint->GetPathName(), *Detail);
		}
		else
		{
			UE_LOG(LogAlsMoveAudit, Warning, TEXT("ALS_MOVE_AUDIT %s %s"), *Blueprint->GetPathName(), *Detail);
		}
		if (!IsRunningCommandlet() && Blueprint->GetOutermost() != GetTransientPackage())
		{
			FMessageLog Log(Listing);
			Log.SuppressLoggingToOutputLog(true);
			Log.Message(Result.Passed() ? EMessageSeverity::Info : EMessageSeverity::Error)
				->AddToken(FUObjectToken::Create(Blueprint))->AddToken(FTextToken::Create(FText::FromString(Detail)));
			if (!Result.Passed()) Log.Notify();
		}
	}
};

IMPLEMENT_MODULE(FAlsEditorModule, ALSEditor)
#else
IMPLEMENT_MODULE(FDefaultModuleImpl, ALSEditor)
#endif
