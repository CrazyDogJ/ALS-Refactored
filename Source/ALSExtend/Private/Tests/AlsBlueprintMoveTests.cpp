#include "AlsCharacterMovementComponent_Extend.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AlsCharacter_Extend.h"
#include "AlsAnimationInstance_Extend.h"
#include "AlsLinkedAnimationInstance_Extend.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameplayTagsManager.h"
#include "GameplayTagTokenStore.h"
#include "Iris/Serialization/IrisObjectReferencePackageMap.h"
#include "Net/Core/NetToken/NetTokenExportContext.h"
#include "Misc/AutomationTest.h"
#include "Serialization/BitReader.h"
#include "Serialization/BitWriter.h"
#include "UObject/CoreNet.h"
#include "Utility/AlsGameplayTags_Extend.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAlsBlueprintMovePacketTest, "ALSExtend.BlueprintMove.Packet",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAlsBlueprintMovePacketTest::RunTest(const FString& Parameters)
{
	FHitResult Hit;
	Hit.bBlockingHit = true;
	Hit.ImpactPoint = FVector(345.3, -67.8, 129.1);
	auto Command = UAlsBlueprintMoveLibrary::MakeGrappleMoveInput(AlsBlueprintMoveTags::Grapple, Hit);
	TestTrue(TEXT("Impact point quantized before prediction"),
	         Command.PredictionData.Get<FAlsBlueprintMoveTarget>().Point.Equals(FVector(345, -68, 129)));
	const auto* Grapple = GetDefault<UAlsGrappleMoveAbility>();
	const auto Audit = Grapple->AuditPredictionData();
	AddInfo(Audit.Describe());
	TestTrue(TEXT("Grapple schema fits"), Audit.Passed() && Audit.SampleBits == 44 && Audit.MaxBits <= Audit.BudgetBits);
	FInstancedStruct Wrong;
	Wrong.InitializeAs<FVector>();
	TestFalse(TEXT("Reject unexpected schema"), Grapple->AcceptsPredictionData(Wrong));
	FNetBitWriter Writer(1024);
	if (!TestTrue(TEXT("Encode grapple"), Grapple->SerializePredictionData(Writer, nullptr, Command.PredictionData))) return false;
	AddInfo(FString::Printf(TEXT("Static prediction payload: %lld bits"), Writer.GetNumBits()));
	Writer.GetData()[2] ^= 1;
	FNetBitReader BadHash(nullptr, Writer.GetData(), Writer.GetNumBits());
	TestFalse(TEXT("Reject mismatched schema hash"), Grapple->SerializePredictionData(BadHash, nullptr, Wrong));
	TestFalse(TEXT("Failed read clears old data"), Wrong.IsValid());
	uint8 Oversize[] = {255, 3};
	FNetBitReader BadLength(nullptr, Oversize, 10);
	TestFalse(TEXT("Reject invalid length before copying"), Grapple->SerializePredictionData(BadLength, nullptr, Wrong));

	FAlsSavedMove_Extend Saved;
	Saved.Clear();
	Saved.bSavedWantsToClimb = true;
	Saved.bSavedWantsToJumpOutOfWater = true;
	Saved.bSavedWantsToGlide = true;
	TestEqual(TEXT("Existing flags unchanged"), static_cast<int32>(Saved.GetCompressedFlags() & 0xf0), 0xe0);
	Saved.SavedBlueprintInput = Command;
	TestEqual(TEXT("Payload marker coexists with old flags"), static_cast<int32>(Saved.GetCompressedFlags() & 0xf0), 0xf0);
	FSavedMovePtr Other = MakeShared<FAlsSavedMove_Extend>();
	Other->Clear();
	TestFalse(TEXT("Cannot merge across activation"), Saved.CanCombineWith(Other, nullptr, 0.1f));
	TestTrue(TEXT("Activation is important"), Saved.IsImportantMove(Other));

	Saved.Clear();
	TestFalse(TEXT("Clearing a saved move frees its payload"), Saved.SavedBlueprintInput.PredictionData.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAlsPackedGrappleTest, "ALSExtend.BlueprintMove.PackedGrapple",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAlsPackedGrappleTest::RunTest(const FString& Parameters)
{
	auto* Movement = NewObject<UAlsCharacterMovementComponent_Extend>();
	Movement->BlueprintMoveAbilities.Add(AlsBlueprintMoveTags::Grapple, UAlsGrappleMoveAbility::StaticClass());
	// Exercise a different registered tag in the same packet, including the non-default tag path.
	Movement->BlueprintMoveAbilities.Add(AlsLocomotionModeTags::BlueprintMove, UAlsGrappleMoveAbility::StaticClass());

	FAlsBlueprintMoveDataContainer Sent;
	Sent.bWritingPackedRPC = true;
	Sent.bHasPendingMove = Sent.bHasOldMove = true;
	FCharacterNetworkMoveData* const Slots[] = {Sent.GetNewMoveData(), Sent.GetPendingMoveData(), Sent.GetOldMoveData()};
	for (int32 Index = 0; Index < 3; ++Index)
	{
		auto& Move = static_cast<FAlsBlueprintNetworkMoveData&>(*Slots[Index]);
		Move.CompressedMoveFlags = FAlsSavedMove_Extend::FLAG_BlueprintMove;
		Move.TimeStamp = 10.0f - Index * 0.02f;
		Move.Location = FVector(182000 + Index, -170000, 10000);
		Move.Acceleration = FVector(1200, -700, 250);
		Move.ControlRotation = FRotator(15, 70, 5);
		Move.MovementMode = MOVE_Custom;
		Move.RotationMode = AlsRotationModeTags::VelocityDirection;
		Move.Stance = AlsStanceTags::Crouching;
		Move.MaxAllowedGait = AlsGaitTags::Sprinting;
		auto& Input = Move.Input;
		Input.AbilityTag = Index == 1 ? AlsLocomotionModeTags::BlueprintMove.GetTag() : AlsBlueprintMoveTags::Grapple.GetTag();
		auto& Target = Input.PredictionData.InitializeAs<FAlsBlueprintMoveTarget>();
		Target.bValid = true;
		Target.Point = FVector(183000 + Index, -169000, 10500);
	}

	// Match CMC's token export scope. Dynamic tags need a real per-peer token store even in an offline test.
	using namespace UE::Net;
	FNetTokenStore ClientTokens, ServerTokens;
	FNetTokenStore::FInitParams ClientParams{FNetToken::ENetTokenAuthority::None, 2};
	FNetTokenStore::FInitParams ServerParams{FNetToken::ENetTokenAuthority::Authority, 2};
	ClientTokens.Init(ClientParams);
	ServerTokens.Init(ServerParams);
	ClientTokens.CreateAndRegisterDataStore<FGameplayTagTokenStore>();
	ServerTokens.CreateAndRegisterDataStore<FGameplayTagTokenStore>();
	ServerTokens.InitRemoteNetTokenStoreState(1);
	auto* RemoteState = ServerTokens.GetRemoteNetTokenStoreState(1);
	FNetTokenExportContext::FNetTokenExports Exports;
	FNetBitWriter Writer(8192);
	{
		FNetTokenExportScope Scope(Writer, &ClientTokens, Exports, "PackedGrapple");
		if (!TestTrue(TEXT("Serialize all three moves"), Sent.Serialize(*Movement, Writer, nullptr)))
		{
			return false;
		}
	}
	// The connection carries exports separately from the 4096-bit movement payload.
	const auto& Tags = UGameplayTagsManager::Get();
	if (!Tags.ShouldUseFastReplication() && Tags.ShouldUseDynamicReplication())
	{
		TestFalse(TEXT("Dynamic tags produced exports"), Exports.IsEmpty());
	}
	for (const FNetToken Token : Exports)
	{
		FNetBitWriter TokenWriter(4096);
		ClientTokens.WriteNetToken(TokenWriter, Token);
		ClientTokens.WriteTokenData(TokenWriter, Token);
		FNetBitReader TokenReader(nullptr, TokenWriter.GetData(), TokenWriter.GetNumBits());
		const FNetToken ReceivedToken = ServerTokens.ReadNetToken(TokenReader);
		ServerTokens.ReadTokenData(TokenReader, ReceivedToken, *RemoteState);
		if (!TestTrue(TEXT("Import gameplay tag"), !TokenReader.IsError() && TokenReader.GetBitsLeft() == 0))
		{
			return false;
		}
	}
	FIrisPackageMapExports MapExports;
	FNetTokenResolveContext ResolveContext{&ServerTokens, RemoteState};
	auto* Map = NewObject<UIrisObjectReferencePackageMap>();
	FIrisObjectReferencePackageMapReadScope ReadScope(Map, &MapExports, &ResolveContext);
	AddInfo(FString::Printf(TEXT("Three packed moves with non-default ALS tags: %lld / 4096 bits"), Writer.GetNumBits()));
	TestTrue(TEXT("Fits default p.NetPackedMovementMaxBits"), Writer.GetNumBits() <= 4096);
	FNetBitReader Reader(nullptr, Writer.GetData(), Writer.GetNumBits());
	FAlsBlueprintMoveDataContainer Received;
	if (!TestTrue(TEXT("Deserialize all three moves"), Received.Serialize(*Movement, Reader, Map)))
	{
		return false;
	}
	TestTrue(TEXT("Read exact packet"), Reader.GetBitsLeft() == 0 && Received.bHasPendingMove && Received.bHasOldMove);
	FCharacterNetworkMoveData* const Result[] = {Received.GetNewMoveData(), Received.GetPendingMoveData(), Received.GetOldMoveData()};
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const auto& DecodedMove = static_cast<const FAlsBlueprintNetworkMoveData&>(*Result[Index]);
		TestTrue(TEXT("Non-default ALS tags resolved"), DecodedMove.RotationMode == AlsRotationModeTags::VelocityDirection &&
		         DecodedMove.Stance == AlsStanceTags::Crouching && DecodedMove.MaxAllowedGait == AlsGaitTags::Sprinting);
		const auto& Original = static_cast<const FAlsBlueprintNetworkMoveData&>(*Slots[Index]).Input;
		const auto& Decoded = static_cast<const FAlsBlueprintNetworkMoveData&>(*Result[Index]).Input;
		TestTrue(TEXT("Independent typed payloads"), Decoded.AbilityTag == Original.AbilityTag &&
		         Decoded.PredictionData == Original.PredictionData);
	}

	// Repeat the packed round trip with three different reference exports.
	FIrisPackageMapExports MovingExports;
	auto* MovingMap = NewObject<UIrisObjectReferencePackageMap>();
	FNetBitWriter MovingWriter(8192);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		auto& Input = static_cast<FAlsBlueprintNetworkMoveData&>(*Slots[Index]).Input;
		auto& Target = Input.PredictionData.GetMutable<FAlsBlueprintMoveTarget>();
		Target.Component = NewObject<UBoxComponent>();
		Target.bRelative = true;
		Target.Point = FVector(100 + Index, -27.5, 180);
	}
	{
		FIrisObjectReferencePackageMapWriteScope MapScope(MovingMap, &MovingExports);
		FNetTokenExportScope TokenScope(MovingWriter, &ClientTokens, Exports, "MovingGrapple");
		if (!TestTrue(TEXT("Pack three relative anchors"), Sent.Serialize(*Movement, MovingWriter, MovingMap))) return false;
	}
	AddInfo(FString::Printf(TEXT("Three moving anchors with typed payloads: %lld / 4096 bits"), MovingWriter.GetNumBits()));
	TestTrue(TEXT("Three moving anchors fit default packet budget"), MovingWriter.GetNumBits() <= 4096);
	TestEqual(TEXT("Three independent references"), MovingExports.References.Num(), 3);
	FIrisObjectReferencePackageMapReadScope MovingScope(MovingMap, &MovingExports, &ResolveContext);
	FNetBitReader MovingReader(nullptr, MovingWriter.GetData(), MovingWriter.GetNumBits());
	if (!TestTrue(TEXT("Unpack three relative anchors"), Received.Serialize(*Movement, MovingReader, MovingMap))) return false;
	TestTrue(TEXT("No trailing payload"), MovingReader.GetBitsLeft() == 0);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const auto& Original = static_cast<const FAlsBlueprintNetworkMoveData&>(*Slots[Index]).Input;
		const auto& Decoded = static_cast<const FAlsBlueprintNetworkMoveData&>(*Result[Index]).Input;
		TestTrue(TEXT("Moving references stay with their saved move"), Decoded.AbilityTag == Original.AbilityTag &&
		         Decoded.PredictionData == Original.PredictionData);
	}

	// Inject extra base overhead to exercise the final packed RPC guard independently of the schema budget.
	FNetBitWriter Oversized(8192);
	uint8 Extra[512] = {};
	Oversized.SerializeBits(Extra, 4096);
	{
		auto* ExtraMap = NewObject<UIrisObjectReferencePackageMap>();
		FIrisPackageMapExports ExtraExports;
		FIrisObjectReferencePackageMapWriteScope MapScope(ExtraMap, &ExtraExports);
		FNetTokenExportScope TokenScope(Oversized, &ClientTokens, Exports, "OversizeGrapple");
		AddExpectedMessage(TEXT("bit packed movement before RPC"), ELogVerbosity::Warning);
		TestFalse(TEXT("Reject oversized whole packet"), Sent.Serialize(*Movement, Oversized, ExtraMap));
	}

	// Reproduce the empty reader left by the dropped 4329-bit RPC, without provoking the engine ensure.
	FNetBitReader Empty;
	TestFalse(TEXT("Reject empty packed move"), Received.Serialize(*Movement, Empty, nullptr));
	TestFalse(TEXT("Rejection did not overflow the bit reader"), Empty.IsError());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAlsBlueprintGrappleTest, "ALSExtend.BlueprintMove.Grapple",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAlsBlueprintGrappleTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}

	ACharacter* Character = World->SpawnActor<ACharacter>();
	AActor* Wall = World->SpawnActor<AActor>();
	if (!Character || !Wall)
	{
		World->DestroyWorld(false);
		return false;
	}

	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetMobility(EComponentMobility::Static);
	Box->SetBoxExtent(FVector(10, 100, 100));
	Box->SetWorldLocation(FVector(510, 0, 0));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Box->RegisterComponent();

	auto* Grapple = NewObject<UAlsGrappleMoveAbility>(Character);
	FAlsBlueprintMoveInput Input;
	auto& Target = Input.PredictionData.InitializeAs<FAlsBlueprintMoveTarget>();
	Target.bValid = true;
	FAlsBlueprintMoveTarget Presentation;
	Target.Point = FVector(5000, 0, 0);
	TestFalse(TEXT("Reject out of range"), Grapple->ValidatePrediction(*Character, Input.PredictionData, Presentation));
	Target.Point = FVector(800, 0, 0);
	TestFalse(TEXT("Reject target behind wall"), Grapple->ValidatePrediction(*Character, Input.PredictionData, Presentation));
	Target.Point = FVector(501, 0, 0);
	TestTrue(TEXT("Accept visible surface"), Grapple->ValidatePrediction(*Character, Input.PredictionData, Presentation));
	TestTrue(TEXT("Replace claimed point with local result"), Target.Point.Equals(FVector(500, 0, 0), 0.1));
	TestTrue(TEXT("Static hit is eligible"), Grapple->CanSimulateMove(Character, Input));
	FVector Velocity = FVector::ZeroVector;
	TestTrue(TEXT("Grapple step"), Grapple->ComputeMoveVelocity(Character, Input, FVector::ZeroVector, 0.5f, Velocity));
	TestTrue(TEXT("No overshoot"), Velocity.Equals(FVector(760, 0, 0), 0.1));

	const FRotator Initial(9.0, 175.0, -4.0);
	FRotator Facing;
	Target.Point = FVector(0, -500, 200);
	TestTrue(TEXT("Grapple faces the anchor independently of velocity"),
	         Grapple->ComputeMoveRotation(Character, Input, Initial, FVector::ForwardVector, 0.02f, Facing) &&
	         Facing.Equals(FRotator(9.0, -90.0, -4.0), 0.01));
	Target.Point = FVector(0, 0, 500);
	TestTrue(TEXT("Vertical grapple holds previous yaw"),
	         Grapple->ComputeMoveRotation(Character, Input, Initial, Velocity, 0.02f, Facing) && Facing.Equals(Initial));
	TestFalse(TEXT("Unmodified ability does not claim rotation"),
	          Grapple->UAlsBlueprintMoveAbility::ComputeMoveRotation_Implementation(Character, Input, Initial, Velocity, 0.02f, Facing));
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAlsMovingAnchorTest, "ALSExtend.BlueprintMove.MovingAnchor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAlsMovingAnchorTest::RunTest(const FString& Parameters)
{
	using namespace UE::Net;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Anchor world"), World)) return false;
	auto* Character = World->SpawnActor<ACharacter>();
	auto* Wall = World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetMobility(EComponentMobility::Movable);
	Box->SetBoxExtent(FVector(10, 100, 100));
	Box->SetWorldLocation(FVector(510, 0, 0));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Box->RegisterComponent();
	auto* Grapple = NewObject<UAlsGrappleMoveAbility>(Character);
	FHitResult Hit;
	Hit.bBlockingHit = true;
	Hit.Component = Box;
	Hit.ImpactPoint = FVector(500, 25, 0);
	auto Held = UAlsBlueprintMoveLibrary::MakeGrappleMoveInput(AlsBlueprintMoveTags::Grapple, Hit);
	const auto& Local = Held.PredictionData.Get<FAlsBlueprintMoveTarget>();
	TestTrue(TEXT("Capture local point before target moves"), Local.bRelative && Local.Point.Equals(FVector(-10, 25, 0)));

	FNetBitWriter Writer(4096);
	FIrisPackageMapExports Exports;
	auto* Map = NewObject<UIrisObjectReferencePackageMap>();
	{
		FIrisObjectReferencePackageMapWriteScope Scope(Map, &Exports);
		TestTrue(TEXT("Write typed component reference"), Grapple->SerializePredictionData(Writer, Map, Held.PredictionData));
	}
	FNetTokenResolveContext Context;
	FIrisObjectReferencePackageMapReadScope ReadScope(Map, &Exports, &Context);
	FNetBitReader Reader(nullptr, Writer.GetData(), Writer.GetNumBits());
	FAlsBlueprintMoveInput Remote;
	TestTrue(TEXT("Read compact moving anchor"), Grapple->SerializePredictionData(Reader, Map, Remote.PredictionData) &&
	         Reader.GetBitsLeft() == 0 && Remote.PredictionData == Held.PredictionData);
	AddInfo(FString::Printf(TEXT("Relative anchor payload: %lld bits (reference export separate)"), Writer.GetNumBits()));
	FAlsBlueprintMoveTarget Target;
	FVector Resolved;
	Box->SetWorldLocationAndRotation(FVector(0, 510, 0), FRotator(0, 90, 0));
	TestTrue(TEXT("Verify translated and rotated anchor"), Grapple->ValidatePrediction(*Character, Remote.PredictionData, Target) &&
	         Grapple->CanSimulateMove(Character, Remote) && Target.Resolve(Resolved) && Resolved.Equals(FVector(-25, 500, 0), 0.1));
	FVector Velocity;
	FRotator Rotation;
	TestTrue(TEXT("Velocity and yaw use the same current point"),
	         Grapple->ComputeMoveVelocity(Character, Remote, FVector::ZeroVector, 0.016f, Velocity) &&
	         Grapple->ComputeMoveRotation(Character, Remote, FRotator::ZeroRotator, Velocity, 0.016f, Rotation) &&
	         Velocity.GetSafeNormal().Equals(FVector(-25, 500, 0).GetSafeNormal(), 0.001) &&
	         FMath::IsNearlyEqual(Rotation.Yaw, Velocity.Rotation().Yaw, 0.01));
	TestTrue(TEXT("Held request was not overwritten"), Local.Point.Equals(FVector(-10, 25, 0)));
	auto* Blocker = NewObject<UBoxComponent>(Wall);
	Blocker->SetBoxExtent(FVector(100, 1, 100));
	Blocker->SetWorldLocation(FVector(0, 498, 0));
	Blocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Blocker->SetCollisionResponseToAllChannels(ECR_Block);
	Blocker->RegisterComponent();
	TestFalse(TEXT("Nearby occluder cannot replace the original component"), Grapple->ValidatePrediction(*Character, Remote.PredictionData, Target));
	Blocker->UnregisterComponent();
	Box->SetWorldLocation(FVector(0, 5100, 0));
	TestFalse(TEXT("Moving out of range is rejected"), Grapple->ValidatePrediction(*Character, Remote.PredictionData, Target));
	Box->UnregisterComponent();
	TestFalse(TEXT("Lost component cannot supply animation location"), Target.Resolve(Resolved));
	TestFalse(TEXT("Unregistered component ends movement"), Grapple->ValidatePrediction(*Character, Remote.PredictionData, Target));
	if (TestEqual(TEXT("One component exported"), Exports.References.Num(), 1))
	{
		Exports.References[0] = nullptr;
		FNetBitReader Unresolved(nullptr, Writer.GetData(), Writer.GetNumBits());
		TestTrue(TEXT("Unresolved references consume the entire slot but cannot authorize movement"),
		         Grapple->SerializePredictionData(Unresolved, Map, Remote.PredictionData) && Unresolved.GetBitsLeft() == 0 &&
		         Remote.PredictionData.Get<FAlsBlueprintMoveTarget>().bRelative && !Grapple->ValidatePrediction(*Character, Remote.PredictionData, Target));
	}
	FNetBitWriter Plain(512);
	auto Empty = Grapple->PredictionData;
	Grapple->SerializePredictionData(Plain, nullptr, Empty);
	FNetBitReader PlainReader(nullptr, Plain.GetData(), Plain.GetNumBits());
	TestTrue(TEXT("Slot reuse clears previous anchor"), Grapple->SerializePredictionData(PlainReader, nullptr, Remote.PredictionData) &&
	         Remote.PredictionData == Empty);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAlsBlueprintMoveSimulationTest, "ALSExtend.BlueprintMove.Simulation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAlsBlueprintMoveSimulationTest::RunTest(const FString& Parameters)
{
	// Drive a remote command on an authority character without loading any project asset or starting PIE.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}
	ACharacter* Character = World->SpawnActor<ACharacter>();
	AActor* Wall = World->SpawnActor<AActor>();
	if (!Character || !Wall)
	{
		World->DestroyWorld(false);
		return false;
	}

	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetMobility(EComponentMobility::Static);
	Box->SetBoxExtent(FVector(10, 100, 100));
	Box->SetWorldLocation(FVector(510, 0, 0));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Box->RegisterComponent();

	auto* Movement = NewObject<UAlsCharacterMovementComponent_Extend>(Character);
	Movement->RegisterComponent();
	Movement->SetUpdatedComponent(Character->GetCapsuleComponent());
	Movement->SetMovementMode(MOVE_Falling);
	FAlsSavedMove_Extend Saved;
	Saved.Clear();
	Saved.CharacterOwner = Character;
	Saved.SavedBlueprintInput.AbilityTag = AlsBlueprintMoveTags::Grapple;
	auto& Point = Saved.SavedBlueprintInput.PredictionData.InitializeAs<FAlsBlueprintMoveTarget>();
	Point.bValid = true;
	Point.Point = FVector(501, 0, 0);

	auto* Data = static_cast<FAlsBlueprintNetworkMoveData*>(Movement->GetNetworkMoveDataContainer().GetNewMoveData());
	Data->ClientFillNetworkMoveData(Saved, FCharacterNetworkMoveData::ENetworkMoveType::NewMove);
	Movement->SetCurrentNetworkMoveData(Data);
	Movement->UpdateBlueprintMove();
	TestFalse(TEXT("Unregistered class rejected"), Movement->IsBlueprintMoving());
	Movement->BlueprintMoveAbilities.Add(AlsBlueprintMoveTags::Grapple, UAlsGrappleMoveAbility::StaticClass());
	Movement->UpdateBlueprintMove();
	TestTrue(TEXT("Enter blueprint mode"), Movement->IsBlueprintMoving());
	TestTrue(TEXT("Server retrace does not modify the saved input"), Saved.SavedBlueprintInput.PredictionData.Get<FAlsBlueprintMoveTarget>().Point.X == 501 &&
	         Data->Input.PredictionData.Get<FAlsBlueprintMoveTarget>().Point.X == 501 && FMath::IsNearlyEqual(Movement->SimulationInput.PredictionData.Get<FAlsBlueprintMoveTarget>().Point.X, 500.0, 0.1));
	if (Movement->IsBlueprintMoving())
	{
		Character->SetActorRotation(FRotator(0, 135, 0));
		Movement->StartNewPhysics(1.0f / 60.0f, 0);
		TestTrue(TEXT("RInterp turns toward the verified anchor without snapping"), Movement->bBlueprintMoveOverridesRotation &&
		         FMath::IsNearlyEqual(Character->GetActorRotation().Yaw, 112.5, 0.01));
		const auto Snapshot = Movement->GetBlueprintMoveAnimationState();
		TestTrue(TEXT("Verified world target is available to animation"), Snapshot.bHasTarget && !Snapshot.bRelativeTarget &&
		         Snapshot.TargetLocation.Equals(FVector(500, 0, 0), 0.1) && FMath::IsNearlyEqual(Snapshot.TargetDistance, 470.0f, 0.1f));
		FCharacterMoveResponseDataContainer Response;
		FClientAdjustment Correction;
		Correction.NewRot = Character->GetActorRotation();
		Response.ServerFillResponseData(*Movement, Correction);
		TestTrue(TEXT("Rotation included when correcting a custom move"), Response.bHasRotation);
		Correction.bAckGoodMove = true;
		Response.ServerFillResponseData(*Movement, Correction);
		TestFalse(TEXT("Ordinary acknowledgments do not carry rotation"), Response.bHasRotation);
		TestTrue(TEXT("Physics moved the capsule"), Character->GetActorLocation().Equals(FVector(30, 0, 0), 0.1));
		Movement->BlueprintMoveInstances.FindChecked(AlsBlueprintMoveTags::Grapple)->RotationInterpSpeed = 0.0f;
		Movement->StartNewPhysics(1.0f / 60.0f, 0);
		TestTrue(TEXT("Zero speed preserves instant rotation"), FMath::IsNearlyZero(Character->GetActorRotation().Yaw, 0.01));
	}
	Data->Input = FAlsBlueprintMoveInput();
	Data->CompressedMoveFlags = 0;
	Movement->UpdateBlueprintMove();
	TestFalse(TEXT("Released target is cleared"), Movement->VerifiedBlueprintTarget.bValid);
	TestFalse(TEXT("Release hands back to ALS rotation"), Movement->ShouldCorrectRotation());
	TestTrue(TEXT("Release hands back to falling"), Movement->MovementMode == MOVE_Falling &&
	         Movement->Velocity.IsNearlyZero() && !Movement->ActiveBlueprintMoveTag.IsValid());
	Movement->SetCurrentNetworkMoveData(nullptr);

	// The ALS character normally receives a movement data asset in its Blueprint. Use transient settings
	// without BeginPlay so this test remains independent of game content.
	auto* Owner = World->SpawnActorDeferred<AAlsCharacter_Extend>(AAlsCharacter_Extend::StaticClass(),
		FTransform(FVector(0, 0, 1000)), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (TestNotNull(TEXT("Extended owner"), Owner))
	{
		auto* OwnerMovement = Cast<UAlsCharacterMovementComponent_Extend>(Owner->GetCharacterMovement());
		if (TestNotNull(TEXT("Extended component"), OwnerMovement))
		{
			OwnerMovement->SetMovementSettings(NewObject<UAlsMovementSettings>(Owner));
			OwnerMovement->RequestedBlueprintInput = Saved.SavedBlueprintInput;
			FAlsNetworkPredictionData_Extend Prediction(*OwnerMovement);
			const auto Move = Prediction.AllocateNewMove();
			Move->Clear();
			Move->SetMoveFor(Owner, 1.0f / 60.0f, FVector::ZeroVector, Prediction);
			TestTrue(TEXT("First prediction has the hit"), OwnerMovement->SimulationInput.PredictionData.Get<FAlsBlueprintMoveTarget>().Point.X == 501);
			OwnerMovement->StopBlueprintMove();
			OwnerMovement->SimulationInput = FAlsBlueprintMoveInput();
			OwnerMovement->SetCurrentReplayedSavedMove(Move.Get());
			Move->PrepMoveFor(Owner);
			TestTrue(TEXT("Replay restores only historical input"), OwnerMovement->IsReplayingBlueprintMove() &&
			         OwnerMovement->SimulationInput.PredictionData.Get<FAlsBlueprintMoveTarget>().Point.X == 501 &&
			         !OwnerMovement->RequestedBlueprintInput.AbilityTag.IsValid());
			OwnerMovement->SetCurrentReplayedSavedMove(nullptr);
			const auto Release = Prediction.AllocateNewMove();
			Release->Clear();
			Release->SetMoveFor(Owner, 1.0f / 60.0f, FVector::ZeroVector, Prediction);
			TestTrue(TEXT("Next prediction keeps the live release"), (Release->GetCompressedFlags() &
			         FAlsSavedMove_Extend::FLAG_BlueprintMove) == 0 && !OwnerMovement->SimulationInput.PredictionData.IsValid());

			// Each graph snapshots independently. No worker getter needs a live owner or a parent instance.
			auto* Main = NewObject<UAlsAnimationInstance_Extend>(Owner->GetMesh());
			auto* Linked = NewObject<UAlsLinkedAnimationInstance_Extend>(Owner->GetMesh());
			OwnerMovement->MovementMode = MOVE_Custom;
			OwnerMovement->CustomMovementMode = CMOVE_Blueprint;
			OwnerMovement->ActiveBlueprintMoveTag = AlsBlueprintMoveTags::Grapple;
			OwnerMovement->SimulationInput = Saved.SavedBlueprintInput;
			OwnerMovement->VerifiedBlueprintTarget.bValid = true;
			OwnerMovement->VerifiedBlueprintTarget.Point = FVector(0, 300, 1000);
			Linked->NativeUpdateAnimation(0.016f);
			Main->NativeUpdateAnimation(0.016f);
			OwnerMovement->MovementMode = MOVE_Falling;
			OwnerMovement->CustomMovementMode = 0;
			OwnerMovement->ActiveBlueprintMoveTag = FGameplayTag();
			OwnerMovement->VerifiedBlueprintTarget = FAlsBlueprintMoveTarget();
			FVector Location, Direction;
			float Distance;
			TestTrue(TEXT("Main and linked read frozen values"), Main->IsBlueprintMoving() &&
			         Linked->IsBlueprintMoveActive(AlsBlueprintMoveTags::Grapple) && Main->GetActiveBlueprintMoveTag() == AlsBlueprintMoveTags::Grapple &&
			         Main->GetBlueprintMoveState().bHasSimulationInput && Linked->GetBlueprintMoveState().bHasSimulationInput &&
			         Linked->GetBlueprintMoveTarget(Location, Direction, Distance) && Location.Equals(FVector(0, 300, 1000)));
			Main->NativeUpdateAnimation(0.016f);
			Linked->NativeUpdateAnimation(0.016f);
			TestTrue(TEXT("Inactive animation snapshot has no old state"), !Main->IsBlueprintMoving() &&
			         !Linked->GetActiveBlueprintMoveTag().IsValid() && !Linked->GetBlueprintMoveTarget(Location, Direction, Distance) &&
			         Distance == 0.0f);

			// Deliver a simulated proxy transform before the movement component's replicated tag arrives.
			Owner->SetRole(ROLE_SimulatedProxy);
			OwnerMovement->MovementMode = MOVE_Custom;
			OwnerMovement->CustomMovementMode = CMOVE_Blueprint;
			OwnerMovement->ActiveBlueprintMoveTag = AlsBlueprintMoveTags::Grapple;
			OwnerMovement->VerifiedBlueprintTarget.bValid = true;
			OwnerMovement->VerifiedBlueprintTarget.Point = FVector(500, 40, 80);
			Main->NativeUpdateAnimation(0.016f);
			TestTrue(TEXT("Proxy animation uses target but cannot see stale local inputs"), Main->GetBlueprintMoveState().bHasTarget &&
			         !Main->GetBlueprintMoveState().bHasSimulationInput);
			OwnerMovement->MovementMode = MOVE_Falling;
			OwnerMovement->CustomMovementMode = 0;
			OwnerMovement->ActiveBlueprintMoveTag = FGameplayTag();
			OwnerMovement->VerifiedBlueprintTarget = FAlsBlueprintMoveTarget();
			OwnerMovement->NetworkSmoothingMode = ENetworkSmoothingMode::Disabled;
			FRepMovement RemotePose;
			RemotePose.Location = Owner->GetActorLocation();
			RemotePose.Rotation = FRotator(0, 65, 0);
			Owner->SetReplicatedMovement(RemotePose);
			Owner->bUseReplicatedRotation = true;
			Owner->PostNetReceiveLocationAndRotation();
			TestTrue(TEXT("Proxy receives the server's ability facing"), Owner->GetActorRotation().Equals(RemotePose.Rotation, 0.01));
			RemotePose.Rotation.Yaw = -105;
			Owner->SetReplicatedMovement(RemotePose);
			Owner->bUseReplicatedRotation = false;
			Owner->PostNetReceiveLocationAndRotation();
			TestTrue(TEXT("Standard ALS proxy keeps local facing"), FMath::IsNearlyEqual(Owner->GetActorRotation().Yaw, 65.0, 0.01));
			Owner->SetRole(ROLE_Authority);

			// Isolate the handoff from gameplay effects: falling is already the current locomotion state.
			OwnerMovement->MovementMode = MOVE_Falling;
			Owner->LocomotionMode = AlsLocomotionModeTags::InAir;
			Owner->LocomotionState.Velocity = FVector(0, -200, 0);
			OwnerMovement->bBlueprintMoveOverridesRotation = true;
			Owner->OnMovementModeChanged(MOVE_Custom, CMOVE_Blueprint);
			TestTrue(TEXT("Owned rotation hands off the actual yaw"), FMath::IsNearlyEqual(Owner->GetLocomotionState().LastJumpYawAngle, 65.0f, 0.01f));
			OwnerMovement->bBlueprintMoveOverridesRotation = false;
			Owner->OnMovementModeChanged(MOVE_Custom, CMOVE_Blueprint);
			TestTrue(TEXT("Velocity-only moves keep the ALS handoff"), FMath::IsNearlyEqual(Owner->GetLocomotionState().LastJumpYawAngle, -90.0f, 0.01f));
		}
	}
	World->DestroyWorld(false);
	return true;
}

#endif
