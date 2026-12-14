# ALSExtend 蓝图自定义预测移动

适用于 FriendsJourney 使用的 UE 5.8。一个能力标签对应一个能力类和一种预测结构体。移动请求 `FAlsBlueprintMoveInput` 只有 `AbilityTag` 和 `PredictionData` 两个字段。预测参数归 `FInstancedStruct` 所有，单次请求、Saved Move、校正重放和服务端模拟都使用这份数据的值副本。

**升级时同时更新客户端、服务器及有关 Mod。** 新旧网络格式不兼容。项目继续使用 `FastReplication=False` 和 `bDynamicReplication=True`，保持 `p.NetUsePackedMovementRPCs=1`。动态标签编号不能替双方安装能力代码或数据资产。

## 创建一个蓝图移动能力

1. 在内容浏览器新建蓝图结构体，例如 `ST_DashPrediction`。添加 `bUseVertical`（布尔值）、`Strength`（整数）和 `Direction`（向量）。这里的整数可以代表百分比。该结构体每条 Move 共占 267 位，含长度和类型校验字段。
2. 新建继承 **Als Blueprint Move Ability** 的蓝图。在 **Class Defaults → Prediction → Prediction Data** 选择结构体，填写默认值，编译。打开 **Message Log → ALS Blueprint Move Audit** 查看结果。首次创建能力、类型尚为空时会提示选择类型。修正后重新编译查看最新一条记录。
3. 在 `AAlsCharacter_Extend` 角色蓝图的 **Character Movement → Blueprint Move Abilities** 中注册能力。键用双方都能识别的 Gameplay Tag，值选能力蓝图类。运行时按标签精确匹配，其他客户端不能通过网络指定类或结构体路径。
4. 本地输入开始时连接 **Make ST Dash Prediction → Make Instanced Struct → Make Als Blueprint Move Input → Request Blueprint Move**。填入已注册的标签。省略 Prediction Data 会使用能力类默认值，传入其他类型会返回 false。可以覆盖 **Build Prediction Data** 在每次请求时计算一次参数。输出类型必须等于默认值类型。用 **Set Instanced Struct Value** 或 **Make Instanced Struct** 构建结果，再连接返回值。
5. 在能力的 **Can Simulate Move** 和 **Compute Move Velocity** 中拆开 Input，取出 Prediction Data，接到 **Get Instanced Struct Value**，将输出引脚接到 **Break ST Dash Prediction** 来指定目标类型。取值失败时返回 false。可按需覆盖下表中的其他函数。
6. 将输入的 **Completed** 和 **Canceled** 都接到 **Stop Blueprint Move**。按住时只需在参数变化时重新提交。一个角色同时维护一个持续请求，后一次成功请求会替换前一次。返回 true 表示已排队，服务端仍会独立判断。被拒绝的新请求不会自动释放旧请求。

| 能力函数 | 执行时机与职责 |
| --- | --- |
| Build Prediction Data | 可选。只在本地请求时运行一次，默认原样返回初始结构体。把初始方向等需要缓存的参数写入这里。服务器和重放直接读取快照。 |
| Can Simulate Move | 每次模拟先检查。默认 false。检查技能权限、冷却、距离、方向、输入范围等。例如把 Strength 限制为 0 到 100。不能信任客户端给出的速度或命中结果。 |
| Compute Move Velocity | 每个物理子步返回世界速度（cm/s）及是否继续。示例用安全归一化后的 Direction 乘以 Max Move Speed 和 Strength / 100。bUseVertical 为假时先清零 Z。 |
| Compute Move Rotation | 可选。返回 true 和世界旋转时接管 ALS 转向。Rotation Interp Speed 大于零时每子步执行 RInterp To，零表示立即转向。返回 false 时由常规逻辑控制。 |
| Get Move Animation Target | 可选。在本次输入已通过 Can Simulate Move 后返回一个用于表现的世界点。开启 Replicate Verified Target 才会把目标复制给模拟代理，须由能力先确认目标合法。 |

**更换数据类型**时，修改能力的 Prediction Data，调整构造节点、解包节点和验证逻辑，重新编译能力和调用者。无需改动通用移动输入或 Saved Move。只有可确定大小的结构体才被接受。

## 编译后审计与资源验证

编辑器模块监听自定义移动能力蓝图的编译事件，在生成的新类默认对象可用后执行 `AuditPredictionData()`。编译结果写入 **ALS Blueprint Move Audit**，可点击资产名定位。Output Log 搜索 `ALS_MOVE_AUDIT` 可查同一结果，命令行编译也会记录。无效类型会在消息日志中报错。启用编译期数据验证时，UE 的编译器也会报告验证错误。通过内容浏览器的 **Validate Assets** 或 Data Validation 命令行检查时，`IsDataValid` 会返回 Invalid。运行时仍独立拒绝不合规的类型、大小或数值。

| 检查项 | 规则 |
| --- | --- |
| 结构体 | 支持蓝图用户结构体及嵌套结构体，最多八层嵌套。也支持 Vector、Vector2D、Rotator、Linear Color、Int Point、Int Vector 和专用的 ALS Grapple Target 根类型。 |
| 普通字段 | 布尔值 1 位，其他数值或枚举按底层数值宽度写入。浮点数必须有限，枚举必须有效。UE5 的 Vector 为三个 double，共 192 位。 |
| 拒绝的字段 | 任意对象或类引用、字符串、Name、Text、Gameplay Tag 字段、数组、Map、Set、嵌套 Instanced Struct、Hit Result 及没有专用编码的其他原生结构体。路由标签单独由 Gameplay Tag 系统编码。 |
| sample | 用运行时相同的编码器写入默认值、读回、检查无剩余位并比较内容。失败时显示原因。结构或预算检查提前失败时，sample 为 0。 |
| bound | 普通结构体为固定值，包含 10 位长度和 32 位布局校验。超出预算的结构体会在第一个越界字段停止计算，显示截至该字段的位数。抓钩采用可变长编码和硬上限。 |
| budget | 每条 Move 的预测数据预算为 `clamp((p.NetPackedMovementMaxBits - 1792) / 3, 0, 768)` 位。4096 位整包上限下为 768 位，即 96 字节。预留部分给 CMC、ALS、标签、移动基座及标志位使用。 |

UE 自带的 `FInstancedStruct::NetSerialize` 会传输类型引用，用户结构体的默认网络路径还需要连接上下文。这里使用按能力约束的网络格式，运行时和离线审计共用同一实现。双方根据标签在本地选取类型，按反射字段顺序序列化，不传内存填充或指针。CRC32 包含类型路径、属性名称、类型、顺序、位宽及枚举定义，用来发现版本不一致。它不能替代服务器的玩法验证。使用不同路径的副本、改变字段或枚举后，双方都要更新。

**整包保护**　实际开销随移动基座、标签、位置、是否带 Pending 和 Old 等因素变化。插件在发送前再测量完整 `ServerMovePacked` 位数，超限会拒发该包，避免把超限包交给 RPC。原有空位流保护也保留。频繁触发时应减小字段或移动相关开销，拒发本身会造成移动纠正。NetToken 和对象引用的独立导出不包含在上述位数中。

## FriendsJourney 抓钩迁移

`/Game/Blueprints/BP_FriendsJourneyCharacter` 的调用节点已替换成 **Make Grapple Move Input**。原始射线的 Hit Result 和命中布尔值均连接到构造节点。输出直接传给 **Request Blueprint Move**，标签仍为 `Als.BlueprintMove.Grapple`。能力 `/ALS/ALSExtend/Blueprints/CustomMovementModes/BP_GrappleMovement` 继承 **Als Grapple Move Ability**。该原生实现只接受 **ALS Grapple Target**。自行设计其他结构体应继承通用基类并实现相应逻辑。

- 构造节点仅在本地消费有效阻挡命中。静态目标记录世界点，按 1 cm 对齐。移动目标记录弱组件引用和组件空间命中点，按 0.1 cm 对齐。二者都只存在于抓钩专用预测结构体中。不要每帧用初次命中的世界位置重新构造请求。
- 移动目标必须可在网络两端解析，组件需要注册，所属 Actor 和组件的变换要在两端同步。启用 Track Moving Hits 后，移动、旋转时按当前变换还原。引用丢失时不会把局部点当作世界点。该方案不追踪骨骼或还原目标的历史变换。
- 客户端和服务器每步均从角色位置沿候选点重新检测。默认通道为 Visibility，最大距离 3000 cm，容差 10 cm。移动目标还要求首个阻挡命中的组件相同。修正只作用于本步模拟副本。
- 速度和 Yaw 均使用验证后的点，保留 Pitch、Roll 和纯竖直时的原 Yaw。默认 Rotation Interp Speed 为 10，默认最大速度 1800 cm/s，停止距离 120 cm。可通过 **Resolve Grapple Target** 从预测结构体读取当前世界点。
- 松开、取消或中断时调用 Stop。到达、遮挡或验证失败会退出当前模拟。若持续请求未释放，后续移动步会重新尝试。需要到达即收钩时，由本地输入层在状态退出后释放请求。

## 重放、同步与动画

- `SetMoveFor` 保存输入，`PrepMoveFor` 恢复该步历史输入，`Clear` 释放复用槽位。每个活动步禁用移动合并，标签或数据变化视为重要移动。New、Pending、Old 各有一份独立快照。非活动时不写预测数据。标志位 0x10 携带蓝图请求，攀爬 0x20、出水跳 0x40、滑翔 0x80 保持原样。
- 在角色移动组件的物理子步统一处理限速、碰撞、滑动、转向和位置更新。移动锁、根运动和已有其他移动模式保留优先级。不要在能力中另开 Tick 修改角色位置或朝向。计时器、GAS 状态、随机数和蓝图成员变量不会随 Saved Move 自动回滚。
- 所属客户端和服务器可在游戏线程调用 **Get Active Prediction Data** 获取当前模拟数据副本。未激活或模拟代理返回空值。**Get Blueprint Move Animation State** 也只在游戏线程调用。
- 主动画实例及 Linked 实例分别在游戏线程采集值快照。可在线程安全更新和状态机中调用 **Is Blueprint Moving**、**Get Active Blueprint Move Tag**、**Is Blueprint Move Active**、**Get Blueprint Move Target** 和 **Get Blueprint Move State**。快照只含标签、活动状态、速度、旋转接管、是否有输入、目标方向、位置、距离及相对目标标记，不包含任意结构体或对象引用。
- 服务器纠正接管旋转的移动时包含旋转，普通 ACK 不额外携带旋转。模拟代理通过角色旋转同步及验证后的表现目标驱动动画。关闭 Replicate Verified Target 只关闭远端目标同步。

## 验证记录

UE 5.8 Win64 Development Editor，运行 `Automation RunTests ALSExtend.BlueprintMove`。以下数据是测试输入实测值，不代表所有场景的整包大小。

| 测试 | 实测或验证结果 |
| --- | --- |
| AssetAudit | 临时创建并编译蓝图结构体和能力蓝图。布尔值、整数、向量往返为 267 位。默认 ALS 标签下三条这样的 Move 共 1042 位。空类型、动态数组、811 位结构体和 Hit Result 均被拒绝。 |
| Packet | 抓钩空默认值 44 位，示例静态点 90 位。最大允许值 755 位，含 512 位组件引用预算。类型、校验值和长度检查有效。 |
| PackedGrapple | 使用非默认 ALS 标签和独立的两端 NetToken Store。三条静态 Move 为 1197 / 4096 位，三条移动目标 Move 为 1131 / 4096 位。额外模拟的超限整包和空包均被拒绝。 |
| Grapple、MovingAnchor | 目标可见性、距离、移动旋转、组件丢失及输出朝向。移动目标样例的结构体负载为 86 位，组件引用导出独立计算。 |
| Simulation | 服务端复查、保存及重放、插值与立即转向、释放、旋转纠正、主动画和 Linked 动画快照。 |

测试中重新编译角色、抓钩及主动画和 Linked 动画蓝图。未进行独立客户端与服务器联机 PIE 压测。建议在项目地图用移动平台复测高延迟、丢包、快速转向和中途销毁目标。

## 代码清单

下方按功能基线列出已有文件的差异，以及新增文件全文。项目角色蓝图属于二进制资源，迁移接线见上文。

```diff
diff --git a/Source/ALS/Private/AlsCharacter.cpp b/Source/ALS/Private/AlsCharacter.cpp
--- a/Source/ALS/Private/AlsCharacter.cpp
+++ b/Source/ALS/Private/AlsCharacter.cpp
@@ -77,6 +77,8 @@
 {
 	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
 
+	DOREPLIFETIME_CONDITION(ThisClass, bUseReplicatedRotation, COND_SimulatedOnly);
+
 	FDoRepLifetimeParams Parameters;
 	Parameters.bIsPushBased = true;
 
@@ -204,9 +206,11 @@
 
 	const auto PreviousLocation{GetActorLocation()};
 
-	// Ignore server-replicated rotation on simulated proxies because ALS itself has full control over character rotation.
-
-	GetReplicatedMovement_Mutable().Rotation = GetActorRotation();
+	// ALS normally controls facing locally, except for modes with their own server-simulated rotation.
+	if (!bUseReplicatedRotation)
+	{
+		GetReplicatedMovement_Mutable().Rotation = GetActorRotation();
+	}
 
 	Super::PostNetReceiveLocationAndRotation();
 
@@ -234,21 +238,22 @@
 
 	const auto PreviousLocation{GetActorLocation()};
 
-	// Ignore server-replicated rotation on simulated proxies because ALS itself has full control over character rotation.
-
-	if (ReplicatedBasedMovement.HasRelativeRotation())
-	{
-		FVector MovementBaseLocation;
-		FQuat MovementBaseRotation;
-
-		MovementBaseUtility::GetMovementBaseTransform(&ReplicatedBasedMovement.MovementBaseInterfaceData, ReplicatedBasedMovement.BoneName,
-		                                              MovementBaseLocation, MovementBaseRotation);
-
-		ReplicatedBasedMovement.Rotation = (MovementBaseRotation.Inverse() * GetActorQuat()).Rotator();
-	}
-	else
-	{
-		ReplicatedBasedMovement.Rotation = GetActorRotation();
+	if (!bUseReplicatedRotation)
+	{
+		if (ReplicatedBasedMovement.HasRelativeRotation())
+		{
+			FVector MovementBaseLocation;
+			FQuat MovementBaseRotation;
+
+			MovementBaseUtility::GetMovementBaseTransform(&ReplicatedBasedMovement.MovementBaseInterfaceData, ReplicatedBasedMovement.BoneName,
+			                                              MovementBaseLocation, MovementBaseRotation);
+
+			ReplicatedBasedMovement.Rotation = (MovementBaseRotation.Inverse() * GetActorQuat()).Rotator();
+		}
+		else
+		{
+			ReplicatedBasedMovement.Rotation = GetActorRotation();
+		}
 	}
 
 	Super::OnRep_ReplicatedBasedMovement();
diff --git a/Source/ALS/Public/AlsCharacter.h b/Source/ALS/Public/AlsCharacter.h
--- a/Source/ALS/Public/AlsCharacter.h
+++ b/Source/ALS/Public/AlsCharacter.h
@@ -143,6 +143,10 @@
 
 	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& ViewInfo) override;
 
+	/** Set by derived characters when server movement owns facing. Replicate with the actor transform, not a subobject. */
+	UPROPERTY(Transient, Replicated)
+	bool bUseReplicatedRotation = false;
+
 public:
 	virtual void PostNetReceiveLocationAndRotation() override;
 
diff --git a/Source/ALSEditor/ALSEditor.Build.cs b/Source/ALSEditor/ALSEditor.Build.cs
--- a/Source/ALSEditor/ALSEditor.Build.cs
+++ b/Source/ALSEditor/ALSEditor.Build.cs
@@ -28,7 +28,7 @@
 			]);
 
 			PrivateDependencyModuleNames.AddRange([
-				"BlueprintGraph", "PropertyEditor"
+				"BlueprintGraph", "PropertyEditor", "UnrealEd", "MessageLog", "GameplayTags"
 			]);
 		}
 	}
diff --git a/Source/ALSEditor/Private/AlsEditorModule.cpp b/Source/ALSEditor/Private/AlsEditorModule.cpp
--- a/Source/ALSEditor/Private/AlsEditorModule.cpp
+++ b/Source/ALSEditor/Private/AlsEditorModule.cpp
@@ -2,4 +2,97 @@
 
 #include "Modules/ModuleManager.h"
 
+#if WITH_EDITOR
+#include "AlsBlueprintMoveAbility.h"
+#include "Editor.h"
+#include "Engine/Blueprint.h"
+#include "Logging/MessageLog.h"
+#include "MessageLogModule.h"
+#include "Misc/CoreDelegates.h"
+#include "Misc/UObjectToken.h"
+
+DEFINE_LOG_CATEGORY_STATIC(LogAlsMoveAudit, Log, All);
+
+class FAlsEditorModule final : public IModuleInterface
+{
+	const FName Listing = TEXT("ALSBlueprintMoveAudit");
+	TSet<TWeakObjectPtr<UBlueprint>> Watched;
+
+public:
+	virtual void StartupModule() override
+	{
+		if (GEditor) Bind();
+		else FCoreDelegates::GetOnPostEngineInit().AddRaw(this, &FAlsEditorModule::Bind);
+	}
+
+	virtual void ShutdownModule() override
+	{
+		FCoreDelegates::GetOnPostEngineInit().RemoveAll(this);
+		if (GEditor) GEditor->OnBlueprintPreCompile().RemoveAll(this);
+		for (const auto& Weak : Watched)
+		{
+			if (auto* Blueprint = Weak.Get()) Blueprint->OnCompiled().RemoveAll(this);
+		}
+		if (auto* Log = FModuleManager::GetModulePtr<FMessageLogModule>("MessageLog"))
+		{
+			Log->UnregisterLogListing(Listing);
+		}
+	}
+
+private:
+	void Bind()
+	{
+		if (!GEditor) return;
+		if (!IsRunningCommandlet())
+		{
+			FModuleManager::LoadModuleChecked<FMessageLogModule>("MessageLog").RegisterLogListing(
+				Listing, NSLOCTEXT("ALS", "BlueprintMoveAudit", "ALS Blueprint Move Audit"));
+		}
+		GEditor->OnBlueprintPreCompile().AddRaw(this, &FAlsEditorModule::Watch);
+	}
+
+	void Watch(UBlueprint* Blueprint)
+	{
+		if (!Blueprint || !Blueprint->ParentClass || !Blueprint->ParentClass->IsChildOf<UAlsBlueprintMoveAbility>() ||
+		    Watched.Contains(Blueprint)) return;
+
+		// Compile replaces the CDO. Defer inspection until this specific Blueprint has finished reinstancing.
+		for (auto It = Watched.CreateIterator(); It; ++It)
+		{
+			if (!It->IsValid()) It.RemoveCurrent();
+		}
+		Watched.Add(Blueprint);
+		Blueprint->OnCompiled().AddRaw(this, &FAlsEditorModule::Audit);
+	}
+
+	void Audit(UBlueprint* Blueprint)
+	{
+		if (!Blueprint || !Blueprint->GeneratedClass) return;
+		const auto* Ability = Cast<UAlsBlueprintMoveAbility>(Blueprint->GeneratedClass->GetDefaultObject());
+		if (!Ability) return;
+		const auto Result = Ability->AuditPredictionData();
+		if (Blueprint->Status == BS_Error && Result.Passed()) return;
+		const FString Detail = FString::Printf(TEXT("%s: %s"), *GetPathNameSafe(Ability->PredictionData.GetScriptStruct()), *Result.Describe());
+		if (Result.Passed())
+		{
+			UE_LOG(LogAlsMoveAudit, Display, TEXT("ALS_MOVE_AUDIT %s %s"), *Blueprint->GetPathName(), *Detail);
+		}
+		else
+		{
+			UE_LOG(LogAlsMoveAudit, Warning, TEXT("ALS_MOVE_AUDIT %s %s"), *Blueprint->GetPathName(), *Detail);
+		}
+		if (!IsRunningCommandlet() && Blueprint->GetOutermost() != GetTransientPackage())
+		{
+			FMessageLog Log(Listing);
+			Log.SuppressLoggingToOutputLog(true);
+			Log.Message(Result.Passed() ? EMessageSeverity::Info : EMessageSeverity::Error)
+				->AddToken(FUObjectToken::Create(Blueprint))->AddToken(FTextToken::Create(FText::FromString(Detail)));
+			if (!Result.Passed()) Log.Notify();
+		}
+	}
+};
+
+IMPLEMENT_MODULE(FAlsEditorModule, ALSEditor)
+#else
 IMPLEMENT_MODULE(FDefaultModuleImpl, ALSEditor)
+#endif
diff --git a/Source/ALSExtend/ALSExtend.Build.cs b/Source/ALSExtend/ALSExtend.Build.cs
--- a/Source/ALSExtend/ALSExtend.Build.cs
+++ b/Source/ALSExtend/ALSExtend.Build.cs
@@ -28,6 +28,8 @@
             new string[]
             {
                 "CoreUObject",
+                "NetCore",
+                "IrisCore", // NetToken round trips in movement automation tests
                 "Chaos",
                 "ChaosCore",
                 "RHI",
diff --git a/Source/ALSExtend/Private/AlsAnimationInstance_Extend.cpp b/Source/ALSExtend/Private/AlsAnimationInstance_Extend.cpp
--- a/Source/ALSExtend/Private/AlsAnimationInstance_Extend.cpp
+++ b/Source/ALSExtend/Private/AlsAnimationInstance_Extend.cpp
@@ -133,8 +133,15 @@
 	return -1;
 }
 
+void UAlsAnimationInstance_Extend::NativeUninitializeAnimation()
+{
+	BlueprintMoveState = FAlsBlueprintMoveAnimationState();
+	Super::NativeUninitializeAnimation();
+}
+
 void UAlsAnimationInstance_Extend::NativeInitializeAnimation()
 {
+	BlueprintMoveState = FAlsBlueprintMoveAnimationState();
 	Super::NativeInitializeAnimation();
 
 	for (const auto Tag : TagNames)
@@ -147,6 +154,7 @@
 {
 	// 修复：眨眼会读写 SkeletalMeshComponent 的 MorphTarget 容器，留在游戏线程执行。
 	Super::NativeUpdateAnimation(DeltaTime);
+	BlueprintMoveState = FAlsBlueprintMoveAnimationState::Capture(GetOwningActor());
 
 	UpdateBlink(DeltaTime);
 }
diff --git a/Source/ALSExtend/Private/AlsCharacter_Extend.cpp b/Source/ALSExtend/Private/AlsCharacter_Extend.cpp
--- a/Source/ALSExtend/Private/AlsCharacter_Extend.cpp
+++ b/Source/ALSExtend/Private/AlsCharacter_Extend.cpp
@@ -245,11 +245,21 @@
 {
 	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);
 
+	const bool bReleaseRotation = PrevMovementMode == MOVE_Custom && PreviousCustomMode == CMOVE_Blueprint &&
+	                              MovementComponent_Extend && MovementComponent_Extend->bBlueprintMoveOverridesRotation;
+	if (bReleaseRotation)
+	{
+		RefreshTargetYawAngleUsingActorRotation();
+	}
 	if (GetCharacterMovement()->MovementMode == MOVE_Falling)
 	{
-		LocomotionState.LastJumpYawAngle = bAttackComboOwnsMovement
+		LocomotionState.LastJumpYawAngle = (bAttackComboOwnsMovement || bReleaseRotation)
 			? UE_REAL_TO_FLOAT(GetActorRotation().Yaw)
 			: UE_REAL_TO_FLOAT(UAlsVector::DirectionToAngleXY(LocomotionState.Velocity));
+	}
+	if (MovementComponent_Extend && MovementComponent_Extend->IsBlueprintMoving())
+	{
+		SetLocomotionMode(AlsLocomotionModeTags::BlueprintMove);
 	}
 	if (GetCharacterMovement()->MovementMode == MOVE_Custom && GetCharacterMovement()->CustomMovementMode == ECustomMovementMode::CMOVE_Slide)
 	{
@@ -476,8 +486,30 @@
 	if (MovementComponent_Extend) MovementComponent_Extend->SetMovementSettingsExtend(MovementSettings_Extend);
 }
 
+void AAlsCharacter_Extend::PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker)
+{
+	Super::PreReplication(ChangedPropertyTracker);
+	// The ability tag lives on a separate replicated component and may arrive after the actor transform.
+	bUseReplicatedRotation = MovementComponent_Extend && MovementComponent_Extend->IsBlueprintMoving() &&
+	                         MovementComponent_Extend->bBlueprintMoveOverridesRotation;
+}
+
 void AAlsCharacter_Extend::RefreshRotationMode()
 {
+	if (MovementComponent_Extend && MovementComponent_Extend->IsBlueprintMoving())
+	{
+		if (GetLocalRole() == ROLE_SimulatedProxy)
+		{
+			// Remember the last displayed step even when the next update clears the replicated flag.
+			MovementComponent_Extend->bBlueprintMoveOverridesRotation = bUseReplicatedRotation;
+		}
+		if (MovementComponent_Extend->bBlueprintMoveOverridesRotation)
+		{
+			RefreshTargetYawAngleUsingActorRotation();
+			return;
+		}
+	}
+
 	if (LocomotionMode == AlsLocomotionModeTags::FreeClimbing)
 	{
 		SetRotationMode(AlsRotationModeTags::ViewDirection);
diff --git a/Source/ALSExtend/Private/AlsCharacterMovementComponent_Extend.cpp b/Source/ALSExtend/Private/AlsCharacterMovementComponent_Extend.cpp
--- a/Source/ALSExtend/Private/AlsCharacterMovementComponent_Extend.cpp
+++ b/Source/ALSExtend/Private/AlsCharacterMovementComponent_Extend.cpp
@@ -549,6 +549,7 @@
 	bWantsToClimb = false;
 	bWantsToGlide = false;
 
+	SetNetworkMoveDataContainer(BlueprintMoveDataContainer);
 	SetIsReplicatedByDefault(true);
 }
 
@@ -1688,10 +1689,21 @@
 
 void UAlsCharacterMovementComponent_Extend::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
 {
+	if (PreviousMovementMode == MOVE_Custom && PreviousCustomMode == CMOVE_Blueprint &&
+	    !IsBlueprintMoving() && CharacterOwner && CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy)
+	{
+		ActiveBlueprintMoveTag = FGameplayTag();
+		VerifiedBlueprintTarget = FAlsBlueprintMoveTarget();
+		LocalBlueprintTarget = FAlsBlueprintMoveTarget();
+	}
 	const auto AlsCharExtend = Cast<AAlsCharacter_Extend>(CharacterOwner);
 	if (!AlsCharExtend || !HasValidData())
 	{
 		Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
+		if (!IsBlueprintMoving())
+		{
+			bBlueprintMoveOverridesRotation = false;
+		}
 		return;
 	}
 	if (PreviousMovementMode == MOVE_Custom && PreviousCustomMode == CMOVE_Slide) ExitSlide();
@@ -1777,7 +1789,12 @@
 		UpdatedComponent->MoveComponent(FVector::Zero(), StandRotation, true);
 	}
 	
+	// The character reads the previous step's rotation ownership when deciding how to resume falling.
 	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
+	if (!IsBlueprintMoving())
+	{
+		bBlueprintMoveOverridesRotation = false;
+	}
 }
 
 void UAlsCharacterMovementComponent_Extend::TickCharacterPose(float DeltaTime)
@@ -1806,6 +1823,10 @@
 	else if (CustomMovementMode == CMOVE_RootMotionBased)
 	{
 		PhysRootMotionBased(deltaTime);
+	}
+	else if (CustomMovementMode == CMOVE_Blueprint)
+	{
+		PhysBlueprintMove(deltaTime, Iterations);
 	}
 	else
 	{
@@ -2114,6 +2135,11 @@
 	}
 
 	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
+
+	if (HasValidData() && CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy)
+	{
+		UpdateBlueprintMove();
+	}
 }
 
 void UAlsCharacterMovementComponent_Extend::GetLifetimeReplicatedProps(
@@ -2125,6 +2151,8 @@
 	DOREPLIFETIME_CONDITION(UAlsCharacterMovementComponent_Extend, bWantsToClimb, COND_SkipOwner);
 	DOREPLIFETIME_CONDITION(UAlsCharacterMovementComponent_Extend, bWantsToGlide, COND_SkipOwner);
 	DOREPLIFETIME(UAlsCharacterMovementComponent_Extend, bIsClimbDashing);
+	DOREPLIFETIME_CONDITION(UAlsCharacterMovementComponent_Extend, ActiveBlueprintMoveTag, COND_SimulatedOnly);
+	DOREPLIFETIME_CONDITION(UAlsCharacterMovementComponent_Extend, VerifiedBlueprintTarget, COND_SimulatedOnly);
 }
 
 void UAlsCharacterMovementComponent_Extend::PhysicsVolumeChanged(APhysicsVolume* NewVolume)
@@ -2591,6 +2619,7 @@
 void FAlsSavedMove_Extend::Clear()
 {
 	FAlsSavedMove::Clear();
+	SavedBlueprintInput = FAlsBlueprintMoveInput();
 
 	//Clear variables back to their default values.
 	bSavedWantsToJumpOutOfWater = false;
@@ -2601,6 +2630,10 @@
 uint8 FAlsSavedMove_Extend::GetCompressedFlags() const
 {
 	uint8 Result = FAlsSavedMove::GetCompressedFlags();
+	if (SavedBlueprintInput.AbilityTag.IsValid())
+	{
+		Result |= FLAG_BlueprintMove;
+	}
 
 	if (bSavedWantsToJumpOutOfWater)
 	{
@@ -2623,6 +2656,12 @@
 bool FAlsSavedMove_Extend::CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* Character, float MaxDelta) const
 {
 	const auto* NewMoveExtend = static_cast<FAlsSavedMove_Extend*>(NewMove.Get());
+
+	// An arbitrary Blueprint can be nonlinear in both time and input. Preserve each active physics step.
+	if (SavedBlueprintInput.AbilityTag.IsValid() || NewMoveExtend->SavedBlueprintInput.AbilityTag.IsValid())
+	{
+		return false;
+	}
 	
 	if (bSavedWantsToJumpOutOfWater != NewMoveExtend->bSavedWantsToJumpOutOfWater)
 	{
@@ -2654,6 +2693,8 @@
 		bSavedWantsToJumpOutOfWater = CharMov->bWantsToJumpOutOfWater;
 		bSavedWantsToClimb = CharMov->bWantsToClimb;
 		bSavedWantsToGlide = CharMov->bWantsToGlide;
+		SavedBlueprintInput = CharMov->RequestedBlueprintInput;
+		CharMov->SimulationInput = SavedBlueprintInput;
 	}
 }
 
@@ -2669,6 +2710,7 @@
 			CharMov->bWantsToClimb = bSavedWantsToClimb;
 		}
 		CharMov->bWantsToGlide = bSavedWantsToGlide;
+		CharMov->SimulationInput = SavedBlueprintInput;
 	}
 }
 
diff --git a/Source/ALSExtend/Private/AlsLinkedAnimationInstance_Extend.cpp b/Source/ALSExtend/Private/AlsLinkedAnimationInstance_Extend.cpp
--- a/Source/ALSExtend/Private/AlsLinkedAnimationInstance_Extend.cpp
+++ b/Source/ALSExtend/Private/AlsLinkedAnimationInstance_Extend.cpp
@@ -10,8 +10,15 @@
 	bUseMainInstanceMontageEvaluationData = true;
 }
 
+void UAlsLinkedAnimationInstance_Extend::NativeUninitializeAnimation()
+{
+	BlueprintMoveState = FAlsBlueprintMoveAnimationState();
+	Super::NativeUninitializeAnimation();
+}
+
 void UAlsLinkedAnimationInstance_Extend::NativeInitializeAnimation()
 {
+	BlueprintMoveState = FAlsBlueprintMoveAnimationState();
 	ParentExtend = Cast<UAlsAnimationInstance_Extend>(GetSkelMeshComponent()->GetAnimInstance());
 	CharacterExtend = Cast<AAlsCharacter_Extend>(GetOwningActor());
 
@@ -35,6 +42,13 @@
 #endif
 
 	Super::NativeInitializeAnimation();
+}
+
+void UAlsLinkedAnimationInstance_Extend::NativeUpdateAnimation(float DeltaTime)
+{
+	Super::NativeUpdateAnimation(DeltaTime);
+	// Linked graphs may update before their parent. Capture independently while still on the game thread.
+	BlueprintMoveState = FAlsBlueprintMoveAnimationState::Capture(GetOwningActor());
 }
 
 void UAlsLinkedAnimationInstance_Extend::NativeBeginPlay()
diff --git a/Source/ALSExtend/Private/Utility/AlsGameplayTags_Extend.cpp b/Source/ALSExtend/Private/Utility/AlsGameplayTags_Extend.cpp
--- a/Source/ALSExtend/Private/Utility/AlsGameplayTags_Extend.cpp
+++ b/Source/ALSExtend/Private/Utility/AlsGameplayTags_Extend.cpp
@@ -9,6 +9,12 @@
 	UE_DEFINE_GAMEPLAY_TAG(RopeSwing, FName{TEXTVIEW("Als.LocomotionMode.RopeSwing")})
 	UE_DEFINE_GAMEPLAY_TAG(Gliding, FName{TEXTVIEW("Als.LocomotionMode.Gliding")})
 	UE_DEFINE_GAMEPLAY_TAG(RootMotionBased, FName{TEXTVIEW("Als.LocomotionMode.RootMotionBased")})
+	UE_DEFINE_GAMEPLAY_TAG(BlueprintMove, FName{TEXTVIEW("Als.LocomotionMode.BlueprintMove")})
+}
+
+namespace AlsBlueprintMoveTags
+{
+	UE_DEFINE_GAMEPLAY_TAG(Grapple, FName{TEXTVIEW("Als.BlueprintMove.Grapple")})
 }
 
 namespace AlsLocomotionActionTags
diff --git a/Source/ALSExtend/Public/AlsAnimationInstance_Extend.h b/Source/ALSExtend/Public/AlsAnimationInstance_Extend.h
--- a/Source/ALSExtend/Public/AlsAnimationInstance_Extend.h
+++ b/Source/ALSExtend/Public/AlsAnimationInstance_Extend.h
@@ -4,6 +4,7 @@
 
 #include "CoreMinimal.h"
 #include "AlsAnimationInstance.h"
+#include "AlsBlueprintMoveAnimationState.h"
 #include "Settings/AlsMorphSettings.h"
 #include "Utility/BlinkMorphState.h"
 #include "AlsAnimationInstance_Extend.generated.h"
@@ -36,7 +37,36 @@
 #pragma endregion
 
 #pragma region Functions
+private:
+	// Only written during the game-thread phase. Accessors do not resolve Parent or Character on workers.
+	FAlsBlueprintMoveAnimationState BlueprintMoveState;
+
 public:
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move", meta = (BlueprintThreadSafe))
+	FAlsBlueprintMoveAnimationState GetBlueprintMoveState() const { return BlueprintMoveState; }
+
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move", meta = (BlueprintThreadSafe))
+	bool IsBlueprintMoving() const { return BlueprintMoveState.bActive; }
+
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move", meta = (BlueprintThreadSafe))
+	FGameplayTag GetActiveBlueprintMoveTag() const { return BlueprintMoveState.AbilityTag; }
+
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move", meta = (BlueprintThreadSafe))
+	bool IsBlueprintMoveActive(FGameplayTag AbilityTag) const
+	{
+		return BlueprintMoveState.bActive && BlueprintMoveState.AbilityTag == AbilityTag;
+	}
+
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move", meta = (BlueprintThreadSafe))
+	bool GetBlueprintMoveTarget(FVector& OutLocation, FVector& OutDirection, float& OutDistance) const
+	{
+		OutLocation = BlueprintMoveState.TargetLocation;
+		OutDirection = BlueprintMoveState.TargetDirection;
+		OutDistance = BlueprintMoveState.TargetDistance;
+		return BlueprintMoveState.bHasTarget;
+	}
+
+	virtual void NativeUninitializeAnimation() override;
 	virtual void NativeInitializeAnimation() override;
 	virtual void NativeUpdateAnimation(float DeltaTime) override;	
 	
diff --git a/Source/ALSExtend/Public/AlsCharacter_Extend.h b/Source/ALSExtend/Public/AlsCharacter_Extend.h
--- a/Source/ALSExtend/Public/AlsCharacter_Extend.h
+++ b/Source/ALSExtend/Public/AlsCharacter_Extend.h
@@ -41,6 +41,10 @@
 {
 	GENERATED_BODY()
 
+#if WITH_DEV_AUTOMATION_TESTS
+	friend class FAlsBlueprintMoveSimulationTest;
+#endif
+
 #pragma region Properties
 protected:
 	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings|Als Character")
@@ -127,6 +131,7 @@
 	virtual bool IsRagdollingAllowedToStop() const override;
 	virtual bool IsRollingAllowedToStart(const UAnimMontage* Montage) const override;
 	virtual void PostInitializeComponents() override;
+	virtual void PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker) override;
 	virtual void RefreshRotationMode() override;
 	virtual void AddMovementInput(FVector WorldDirection, float ScaleValue = 1.0f, bool bForce = false) override;
 	virtual void OnJumped_Implementation() override;
diff --git a/Source/ALSExtend/Public/AlsCharacterMovementComponent_Extend.h b/Source/ALSExtend/Public/AlsCharacterMovementComponent_Extend.h
--- a/Source/ALSExtend/Public/AlsCharacterMovementComponent_Extend.h
+++ b/Source/ALSExtend/Public/AlsCharacterMovementComponent_Extend.h
@@ -4,6 +4,8 @@
 
 #include "CoreMinimal.h"
 #include "AlsCharacterMovementComponent.h"
+#include "AlsBlueprintMoveNetwork.h"
+#include "AlsBlueprintMoveAnimationState.h"
 #include "Settings/AlsMovementSettings_Extend.h"
 #include "Utility/WaterInfoForSwim.h"
 #include "WaterBodyComponent.h"
@@ -22,8 +24,73 @@
 
 	friend AAlsCharacter_Extend;
 	friend class FAlsSavedMove_Extend;
+#if WITH_DEV_AUTOMATION_TESTS
+	friend class FAlsBlueprintMoveSimulationTest;
+	friend class FAlsMoveSchemaTest;
+#endif
+
+public:
+	/** Only these exact tags can select an ability. No class references are accepted from the network. */
+	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ALS|Blueprint Move")
+	TMap<FGameplayTag, TSubclassOf<UAlsBlueprintMoveAbility>> BlueprintMoveAbilities;
+
+	/** Set or refresh held input on the owning player. Success means queued, not approved. */
+	UFUNCTION(BlueprintCallable, Category = "ALS|Blueprint Move")
+	bool RequestBlueprintMove(const FAlsBlueprintMoveInput& Input);
+
+	/** Release held input. Bind to both Completed and Canceled. */
+	UFUNCTION(BlueprintCallable, Category = "ALS|Blueprint Move")
+	void StopBlueprintMove();
+
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move")
+	bool IsBlueprintMoving() const { return MovementMode == MOVE_Custom && CustomMovementMode == CMOVE_Blueprint; }
+
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move")
+	bool IsReplayingBlueprintMove() const { return GetCurrentReplayedSavedMove() != nullptr; }
+
+	virtual bool ShouldCorrectRotation() const override;
+	virtual void PhysicsRotation(float DeltaTime) override;
+
+	/** Game thread only. Animation instances copy this value before parallel evaluation. */
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move")
+	FAlsBlueprintMoveAnimationState GetBlueprintMoveAnimationState() const;
+
+	/** Game thread only. Returns an empty struct for inactive moves and simulated proxies. */
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move")
+	FInstancedStruct GetActivePredictionData() const;
+
+	/** For presentation. Simulated proxies never receive the raw input or hit. */
+	UPROPERTY(Replicated, Transient, BlueprintReadOnly, Category = "ALS|Blueprint Move")
+	FGameplayTag ActiveBlueprintMoveTag;
 
 private:
+	FAlsBlueprintMoveDataContainer BlueprintMoveDataContainer;
+
+	virtual void CallServerMovePacked(const FSavedMove_Character* NewMove, const FSavedMove_Character* PendingMove,
+	                                  const FSavedMove_Character* OldMove) override;
+
+	UPROPERTY(Replicated, Transient)
+	FAlsBlueprintMoveTarget VerifiedBlueprintTarget;
+
+	FAlsBlueprintMoveTarget LocalBlueprintTarget;
+
+	// Live controls are never overwritten by corrections. SimulationInput belongs to exactly one move.
+	UPROPERTY(Transient)
+	FAlsBlueprintMoveInput RequestedBlueprintInput;
+	UPROPERTY(Transient)
+	FAlsBlueprintMoveInput SimulationInput;
+
+	UPROPERTY(Transient)
+	TMap<FGameplayTag, TObjectPtr<UAlsBlueprintMoveAbility>> BlueprintMoveInstances;
+
+	UAlsBlueprintMoveAbility* ResolveBlueprintMove(const FGameplayTag& Tag);
+	void UpdateBlueprintMove();
+	void PhysBlueprintMove(float DeltaTime, int32 Iterations);
+	void LeaveBlueprintMove();
+
+	// Local physics result, recomputed on replay. No extra field in the movement RPC.
+	bool bBlueprintMoveOverridesRotation = false;
+
 	virtual void TickCharacterPose(float DeltaTime) override;
 	bool bPendingMontageFacingUpdate = false;
 
@@ -364,6 +431,7 @@
 public:
 	enum CompressedFlags
 	{
+		FLAG_BlueprintMove = FSavedMove_Character::FLAG_Custom_0,
 		FLAG_Climb = 0x20,
 		FLAG_JumpOutWater = 0x40,
 		FLAG_Glide = 0x80,
@@ -372,6 +440,9 @@
 	uint8 bSavedWantsToClimb : 1;
 	uint8 bSavedWantsToJumpOutOfWater : 1;
 	uint8 bSavedWantsToGlide : 1;
+
+	FAlsBlueprintMoveInput SavedBlueprintInput;
+	virtual bool IsImportantMove(const FSavedMovePtr& LastAckedMove) const override;
 
 	///@brief Resets all saved variables.
 	virtual void Clear() override;
diff --git a/Source/ALSExtend/Public/AlsLinkedAnimationInstance_Extend.h b/Source/ALSExtend/Public/AlsLinkedAnimationInstance_Extend.h
--- a/Source/ALSExtend/Public/AlsLinkedAnimationInstance_Extend.h
+++ b/Source/ALSExtend/Public/AlsLinkedAnimationInstance_Extend.h
@@ -23,7 +23,38 @@
 	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient)
 	TObjectPtr<AAlsCharacter_Extend> CharacterExtend;
 
+private:
+	// Only written during the game-thread phase. Accessors do not resolve Parent or Character on workers.
+	FAlsBlueprintMoveAnimationState BlueprintMoveState;
+
 public:
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move", meta = (BlueprintThreadSafe))
+	FAlsBlueprintMoveAnimationState GetBlueprintMoveState() const { return BlueprintMoveState; }
+
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move", meta = (BlueprintThreadSafe))
+	bool IsBlueprintMoving() const { return BlueprintMoveState.bActive; }
+
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move", meta = (BlueprintThreadSafe))
+	FGameplayTag GetActiveBlueprintMoveTag() const { return BlueprintMoveState.AbilityTag; }
+
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move", meta = (BlueprintThreadSafe))
+	bool IsBlueprintMoveActive(FGameplayTag AbilityTag) const
+	{
+		return BlueprintMoveState.bActive && BlueprintMoveState.AbilityTag == AbilityTag;
+	}
+
+	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move", meta = (BlueprintThreadSafe))
+	bool GetBlueprintMoveTarget(FVector& OutLocation, FVector& OutDirection, float& OutDistance) const
+	{
+		OutLocation = BlueprintMoveState.TargetLocation;
+		OutDirection = BlueprintMoveState.TargetDirection;
+		OutDistance = BlueprintMoveState.TargetDistance;
+		return BlueprintMoveState.bHasTarget;
+	}
+
+	virtual void NativeUninitializeAnimation() override;
+	virtual void NativeUpdateAnimation(float DeltaTime) override;
+
 	UAlsLinkedAnimationInstance_Extend();
 
 	virtual void NativeInitializeAnimation() override;
diff --git a/Source/ALSExtend/Public/Utility/AlsGameplayTags_Extend.h b/Source/ALSExtend/Public/Utility/AlsGameplayTags_Extend.h
--- a/Source/ALSExtend/Public/Utility/AlsGameplayTags_Extend.h
+++ b/Source/ALSExtend/Public/Utility/AlsGameplayTags_Extend.h
@@ -11,6 +11,12 @@
 	ALSEXTEND_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(RopeSwing)
 	ALSEXTEND_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Gliding)
 	ALSEXTEND_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(RootMotionBased)
+	ALSEXTEND_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(BlueprintMove)
+}
+
+namespace AlsBlueprintMoveTags
+{
+	ALSEXTEND_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Grapple)
 }
 
 namespace AlsLocomotionActionTags
diff --git a/Source/ALSExtend/Public/Utility/CustomMovementMode.h b/Source/ALSExtend/Public/Utility/CustomMovementMode.h
--- a/Source/ALSExtend/Public/Utility/CustomMovementMode.h
+++ b/Source/ALSExtend/Public/Utility/CustomMovementMode.h
@@ -13,6 +13,7 @@
 	CMOVE_RopeSwing		UMETA(DisplayName = "RopeSwing"),
 	CMOVE_Gliding		UMETA(DisplayName = "Gliding"),
 	CMOVE_RootMotionBased UMETA(DisplayName = "Root Motion Based"),
+	CMOVE_Blueprint     UMETA(DisplayName = "Blueprint Move"),
 	CMOVE_MAX			UMETA(Hidden),
 };
```

### Source/ALSExtend/Public/AlsBlueprintMoveAbility.h

```cpp
#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "Engine/NetSerialization.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "StructUtils/InstancedStruct.h"
#include "AlsBlueprintMoveAbility.generated.h"

class ACharacter;
class UPrimitiveComponent;
struct FAlsPredictionLayout;

/** The tag routes the command. All ability-specific input is owned by the instanced struct. */
USTRUCT(BlueprintType)
struct ALSEXTEND_API FAlsBlueprintMoveInput
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	FGameplayTag AbilityTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	FInstancedStruct PredictionData;
};

/** Built-in grapple schema. Make Grapple Move Input captures a hit once, in the appropriate space. */
USTRUCT(BlueprintType, meta = (DisplayName = "ALS Grapple Target"))
struct ALSEXTEND_API FAlsBlueprintMoveTarget
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Target")
	bool bValid = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Target")
	bool bRelative = false;

	UPROPERTY()
	TWeakObjectPtr<UPrimitiveComponent> Component;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Target")
	FVector_NetQuantize10 Point = FVector::ZeroVector;

	bool Resolve(FVector& OutLocation) const;
};

struct ALSEXTEND_API FAlsMoveDataAudit
{
	int32 SampleBits = 0;
	int32 MaxBits = 0;
	int32 BudgetBits = 0;
	FString Error;
	bool Passed() const { return Error.IsEmpty(); }
	FString Describe() const;
};

/** Ability instances may run more than once for a move. Read the saved input, not mutable ability state. */
UCLASS(Abstract, Blueprintable, BlueprintType)
class ALSEXTEND_API UAlsBlueprintMoveAbility : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override;

	/** Set the allowed struct type and its initial values in Class Defaults. Both peers must use the same schema. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Prediction")
	FInstancedStruct PredictionData;

	/** Only validated presentation targets are copied to other clients, never the arbitrary prediction struct. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Prediction")
	bool bReplicateVerifiedTarget = false;

private:
	mutable TSharedPtr<const FAlsPredictionLayout> CachedPredictionLayout;
	const FAlsPredictionLayout& GetPredictionLayout() const;

public:
	FAlsMoveDataAudit AuditPredictionData() const;
	bool AcceptsPredictionData(const FInstancedStruct& Data) const;
	bool SerializePredictionData(FArchive& Ar, UPackageMap* Map, FInstancedStruct& Data) const;
	virtual bool ValidatePrediction(ACharacter& Character, FInstancedStruct& Data, FAlsBlueprintMoveTarget& Presentation) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

	/** Optional. Produce a new typed snapshot once per local request. Never called by the receiver or replay. */
	UFUNCTION(BlueprintNativeEvent, Category = "ALS|Blueprint Move")
	FInstancedStruct BuildPredictionData(ACharacter* Character, const FInstancedStruct& InitialData) const;

	/** Called for each move on both peers. Reject invalid data and check gameplay permissions. */
	UFUNCTION(BlueprintNativeEvent, Category = "ALS|Blueprint Move")
	bool CanSimulateMove(ACharacter* Character, const FAlsBlueprintMoveInput& Input) const;

	/** Return world velocity in cm/s. Returning false yields to normal movement. */
	UFUNCTION(BlueprintNativeEvent, Category = "ALS|Blueprint Move")
	bool ComputeMoveVelocity(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	                         const FVector& CurrentVelocity, float DeltaTime, FVector& OutVelocity) const;

	UFUNCTION(BlueprintNativeEvent, Category = "ALS|Blueprint Move")
	bool ComputeMoveRotation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	                         const FRotator& CurrentRotation, const FVector& MoveVelocity,
	                         float DeltaTime, FRotator& OutRotation) const;

	/** Optional world target for animation. Called only after CanSimulateMove accepts this input. */
	UFUNCTION(BlueprintNativeEvent, Category = "ALS|Blueprint Move")
	bool GetMoveAnimationTarget(ACharacter* Character, const FAlsBlueprintMoveInput& Input, FVector& WorldTarget) const;

	/** Zero applies the rotation immediately. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Physics", meta = (ClampMin = "0"))
	float RotationInterpSpeed = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Physics", meta = (ClampMin = "0", Units = "cm/s"))
	float MaxMoveSpeed = 1800.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Physics")
	bool bSlideAlongSurface = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Physics")
	bool bStopOnRelease = false;
};

UCLASS(Blueprintable)
class ALSEXTEND_API UAlsGrappleMoveAbility : public UAlsBlueprintMoveAbility
{
	GENERATED_BODY()

public:
	UAlsGrappleMoveAbility();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple", meta = (ClampMin = "1", Units = "cm"))
	float StopDistance = 120.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple")
	TEnumAsByte<ECollisionChannel> VerificationChannel = ECC_Visibility;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple", meta = (ClampMin = "1", Units = "cm"))
	float MaxHitDistance = 3000.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple", meta = (ClampMin = "1", Units = "cm"))
	float HitTolerance = 10.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple")
	bool bTrackMovingHits = true;

	virtual bool ValidatePrediction(ACharacter& Character, FInstancedStruct& Data, FAlsBlueprintMoveTarget& Presentation) const override;
	virtual bool ComputeMoveRotation_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	                                               const FRotator& CurrentRotation, const FVector& MoveVelocity,
	                                               float DeltaTime, FRotator& OutRotation) const override;
	virtual bool CanSimulateMove_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input) const override;
	virtual bool ComputeMoveVelocity_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	                                               const FVector& CurrentVelocity, float DeltaTime, FVector& OutVelocity) const override;
};

/** Helpers for constructing a typed request from a trace or an arbitrary Blueprint struct. */
UCLASS()
class ALSEXTEND_API UAlsBlueprintMoveLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move")
	static FAlsBlueprintMoveInput MakeGrappleMoveInput(FGameplayTag AbilityTag, const FHitResult& HitResult, bool bHasHitResult = true);
	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move")
	static bool ResolveGrappleTarget(const FInstancedStruct& PredictionData, FVector& WorldPoint);
};
```

### Source/ALSExtend/Public/AlsBlueprintMoveAnimationState.h

```cpp
#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "AlsBlueprintMoveAnimationState.generated.h"

/** Value snapshot built on the game thread. Contains no actors, component references or hit results. */
USTRUCT(BlueprintType)
struct ALSEXTEND_API FAlsBlueprintMoveAnimationState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	bool bActive = false;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	FGameplayTag AbilityTag;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	bool bOverridesRotation = false;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	FVector Velocity = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	bool bHasTarget = false;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	bool bRelativeTarget = false;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	FVector TargetLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	FVector TargetDirection = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	float TargetDistance = 0.0f;

	/** Only the predicting owner and server have simulation inputs. */
	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	bool bHasSimulationInput = false;

	static FAlsBlueprintMoveAnimationState Capture(const AActor* Owner);
};
```

### Source/ALSExtend/Private/AlsBlueprintMoveAbility.cpp

```cpp
#include "AlsBlueprintMoveAbility.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

UWorld* UAlsBlueprintMoveAbility::GetWorld() const
{
	return !IsTemplate() && GetOuter() ? GetOuter()->GetWorld() : nullptr;
}

FInstancedStruct UAlsBlueprintMoveAbility::BuildPredictionData_Implementation(ACharacter* Character,
	const FInstancedStruct& InitialData) const
{
	return InitialData;
}

bool UAlsBlueprintMoveAbility::ValidatePrediction(ACharacter& Character, FInstancedStruct& Data,
	FAlsBlueprintMoveTarget& Presentation) const
{
	return AcceptsPredictionData(Data);
}

bool UAlsBlueprintMoveAbility::CanSimulateMove_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input) const
{
	return false;
}

bool UAlsBlueprintMoveAbility::ComputeMoveVelocity_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	const FVector& CurrentVelocity, float DeltaTime, FVector& OutVelocity) const
{
	OutVelocity = FVector::ZeroVector;
	return false;
}

bool UAlsBlueprintMoveAbility::ComputeMoveRotation_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	const FRotator& CurrentRotation, const FVector& MoveVelocity, float DeltaTime, FRotator& OutRotation) const
{
	OutRotation = CurrentRotation;
	return false;
}

bool UAlsBlueprintMoveAbility::GetMoveAnimationTarget_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	FVector& WorldTarget) const
{
	WorldTarget = FVector::ZeroVector;
	return false;
}

FAlsBlueprintMoveInput UAlsBlueprintMoveLibrary::MakeGrappleMoveInput(FGameplayTag AbilityTag, const FHitResult& HitResult,
	bool bHasHitResult)
{
	FAlsBlueprintMoveInput Input;
	auto* Component = HitResult.GetComponent();
	if (!bHasHitResult || !HitResult.IsValidBlockingHit() || HitResult.ImpactPoint.ContainsNaN())
	{
		return Input;
	}
	FVector Point = HitResult.ImpactPoint;
	auto& Target = Input.PredictionData.InitializeAs<FAlsBlueprintMoveTarget>();
	if (IsValid(Component) && Component->Mobility != EComponentMobility::Static)
	{
		const auto* Owner = Component->GetOwner();
		if (!Component->IsRegistered() || !IsValid(Owner) ||
		    (Owner->GetNetMode() != NM_Standalone && (!Component->IsSupportedForNetworking() ||
		     (!Owner->GetIsReplicated() && !Owner->IsNameStableForNetworking())))) return {};
		Target.bRelative = true;
		Target.Component = Component;
		Point = Component->GetComponentTransform().InverseTransformPosition(Point);
	}
	if (Point.ContainsNaN() || Point.GetAbsMax() > WORLD_MAX) return {};
	Target.Point = Point.GridSnap(Target.bRelative ? 0.1 : 1.0);
	Target.bValid = true;
	Input.AbilityTag = AbilityTag;
	return Input;
}

bool UAlsBlueprintMoveLibrary::ResolveGrappleTarget(const FInstancedStruct& PredictionData, FVector& WorldPoint)
{
	WorldPoint = FVector::ZeroVector;
	const auto* Target = PredictionData.GetPtr<FAlsBlueprintMoveTarget>();
	return Target && Target->Resolve(WorldPoint);
}

UAlsGrappleMoveAbility::UAlsGrappleMoveAbility()
{
	PredictionData.InitializeAs<FAlsBlueprintMoveTarget>();
	bReplicateVerifiedTarget = true;
	RotationInterpSpeed = 10.0f;
	bSlideAlongSurface = false;
	bStopOnRelease = true;
}

bool UAlsGrappleMoveAbility::ValidatePrediction(ACharacter& Character, FInstancedStruct& Data,
	FAlsBlueprintMoveTarget& Presentation) const
{
	if (!Super::ValidatePrediction(Character, Data, Presentation) || !Character.GetWorld()) return false;

	auto* Anchor = Data.GetMutablePtr<FAlsBlueprintMoveTarget>();
	FVector Point;
	if (!Anchor || !Anchor->Resolve(Point)) return false;
	const auto* Component = Anchor->Component.Get();
	if (Anchor->bRelative)
	{
		if (!bTrackMovingHits || !IsValid(Component) || !IsValid(Component->GetOwner()) ||
		    Component->GetWorld() != Character.GetWorld() || Component->GetOwner() == &Character ||
		    Component->Mobility == EComponentMobility::Static) return false;
	}
	const FVector Start = Character.GetActorLocation();
	const FVector Delta = Point - Start;
	const double Distance = Delta.Size();
	if (!FMath::IsFinite(Distance) || Distance < UE_KINDA_SMALL_NUMBER || Distance > MaxHitDistance) return false;

	FHitResult Hit;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(AlsBlueprintMoveVerification), false, &Character);
	if (!Character.GetWorld()->LineTraceSingleByChannel(Hit, Start, Point + Delta * (HitTolerance / Distance), VerificationChannel, Query) ||
	    !Hit.IsValidBlockingHit() || Hit.Distance > MaxHitDistance || !IsValid(Hit.GetComponent()) ||
	    (Anchor->bRelative ? Hit.GetComponent() != Component : Hit.GetComponent()->Mobility != EComponentMobility::Static) ||
	    FVector::DistSquared(Hit.ImpactPoint, Point) > FMath::Square(HitTolerance)) return false;

	// Change the simulation copy only. The request and saved moves retain their original point.
	Anchor->Point = Anchor->bRelative ? Component->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint) : FVector(Hit.ImpactPoint);
	Presentation = *Anchor;
	Presentation.Point = FVector(Presentation.Point).GridSnap(0.1);
	return true;
}

bool UAlsGrappleMoveAbility::CanSimulateMove_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input) const
{
	FVector Point;
	return IsValid(Character) && UAlsBlueprintMoveLibrary::ResolveGrappleTarget(Input.PredictionData, Point) &&
	       FVector::DistSquared(Character->GetActorLocation(), Point) > FMath::Square(StopDistance);
}

bool UAlsGrappleMoveAbility::ComputeMoveRotation_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	const FRotator& CurrentRotation, const FVector& MoveVelocity, float DeltaTime, FRotator& OutRotation) const
{
	OutRotation = CurrentRotation;
	FVector Point;
	if (!IsValid(Character) || !UAlsBlueprintMoveLibrary::ResolveGrappleTarget(Input.PredictionData, Point)) return false;
	const FVector ToAnchor = Point - Character->GetActorLocation();
	if (ToAnchor.SizeSquared2D() > UE_KINDA_SMALL_NUMBER)
	{
		OutRotation.Yaw = FMath::RadiansToDegrees(FMath::Atan2(ToAnchor.Y, ToAnchor.X));
	}
	return true;
}

bool UAlsGrappleMoveAbility::ComputeMoveVelocity_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	const FVector& CurrentVelocity, float DeltaTime, FVector& OutVelocity) const
{
	OutVelocity = FVector::ZeroVector;
	FVector Point;
	if (!IsValid(Character) || !UAlsBlueprintMoveLibrary::ResolveGrappleTarget(Input.PredictionData, Point)) return false;
	const FVector Delta = Point - Character->GetActorLocation();
	const double Travel = Delta.Size() - StopDistance;
	if (Travel <= UE_KINDA_SMALL_NUMBER || DeltaTime <= 0.0f) return false;
	OutVelocity = Delta.GetSafeNormal() * FMath::Min<double>(MaxMoveSpeed, Travel / DeltaTime);
	return true;
}
```

### Source/ALSExtend/Private/AlsBlueprintMoveSerialization.cpp

```cpp
#include "AlsBlueprintMoveAbility.h"

#include "Components/PrimitiveComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Crc.h"
#include "StructUtils/UserDefinedStruct.h"
#include "UObject/CoreNet.h"
#include "UObject/UnrealType.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

namespace AlsPrediction
{
	// Plugin policy, not the engine's per-struct limit. One packed RPC may contain three moves.
	constexpr int32 MaxBits = 768;
	constexpr int32 MovementReserveBits = 1792;
	constexpr int32 LengthBits = 10;
	constexpr int32 HashBits = 32;
	constexpr int32 ReferenceBits = 512;
	constexpr int32 PointBits = 7 + 3 * 64; // FVector_NetQuantize10, including its full precision fallback.

	int32 Budget()
	{
		static const auto* Limit = IConsoleManager::Get().FindConsoleVariable(TEXT("p.NetPackedMovementMaxBits"));
		const int32 PacketBits = Limit ? Limit->GetInt() : 4096;
		return FMath::Clamp((FMath::Max(0, PacketBits) - MovementReserveBits) / 3, 0, MaxBits);
	}

	struct FField
	{
		const FProperty* Property;
		int32 Offset;
		int32 Bits;

		bool Valid(const uint8* Base) const
		{
			const auto* Address = Base + Offset;
			const auto* Numeric = CastField<FNumericProperty>(Property);
			const auto* EnumProperty = CastField<FEnumProperty>(Property);
			if (EnumProperty) Numeric = EnumProperty->GetUnderlyingProperty();
			if (!Numeric) return true; // bool
			if (Numeric->IsFloatingPoint()) return FMath::IsFinite(Numeric->GetFloatingPointPropertyValue(Address));
			const auto* Enum = EnumProperty ? EnumProperty->GetEnum() : Numeric->GetIntPropertyEnum();
			return !Enum || Enum->IsValidEnumValue(Numeric->GetSignedIntPropertyValue(Address));
		}

		void Transfer(FArchive& Ar, uint8* Base) const
		{
			auto* Address = Base + Offset;
			if (const auto* Bool = CastField<FBoolProperty>(Property))
			{
				uint8 Value = Ar.IsSaving() && Bool->GetPropertyValue(Address);
				Ar.SerializeBits(&Value, 1);
				if (Ar.IsLoading()) Bool->SetPropertyValue(Address, Value != 0);
			}
			else
			{
				// Only scalar numeric storage. Never copy a struct's padding, pointers or containers.
				Ar.SerializeBits(Address, Bits);
			}
		}
	};

	template<typename T>
	int64 Position(const T& Ar)
	{
		if constexpr (std::is_same_v<T, FNetBitReader>) return Ar.GetPosBits();
		else return Ar.GetNumBits();
	}

	template<typename T>
	bool TransferTarget(T& Ar, UPackageMap* Map, FAlsBlueprintMoveTarget& Target)
	{
		uint8 Flags = (Target.bValid ? 1 : 0) | (Target.bRelative ? 2 : 0);
		Ar.SerializeBits(&Flags, 2);
		if (Ar.IsError() || Flags == 2) return false;
		Target.bValid = (Flags & 1) != 0;
		Target.bRelative = (Flags & 2) != 0;
		if (!Target.bValid) return true;
		if (Target.bRelative)
		{
			if (!Map) return false;
			UObject* Object = Target.Component.Get();
			const int64 Start = Position(Ar);
			const bool bMapped = Map->SerializeObject(Ar, UPrimitiveComponent::StaticClass(), Object);
			if (Ar.IsError() || Position(Ar) - Start > ReferenceBits) return false;
			// An unresolved reference must stay relative. It consumes its slot and fails gameplay validation.
			if (Ar.IsLoading()) Target.Component = bMapped ? Cast<UPrimitiveComponent>(Object) : nullptr;
		}
		bool bSuccess = false;
		return Target.Point.NetSerialize(Ar, Map, bSuccess) && bSuccess && !Ar.IsError() &&
		       !Target.Point.ContainsNaN() && Target.Point.GetAbsMax() <= WORLD_MAX;
	}
}

// Only the locally registered ability class chooses the type. The sender never transmits a UScriptStruct reference.
struct FAlsPredictionLayout
{
	const UScriptStruct* Type;
	uint32 Hash = FCrc::StrCrc32(TEXT("ALS.Prediction.v1"));
	int32 Bits = AlsPrediction::LengthBits + AlsPrediction::HashBits;
	TArray<AlsPrediction::FField> Fields;
#if WITH_EDITORONLY_DATA
	TMap<TWeakObjectPtr<const UScriptStruct>, int32> Revisions;
#endif

	bool NeedsRefresh() const
	{
#if WITH_EDITORONLY_DATA
		for (const auto& Pair : Revisions)
		{
			const auto* Struct = Pair.Key.Get();
			if (!Struct || Struct->FieldPathSerialNumber != Pair.Value) return true;
		}
#endif
		return false;
	}

	FString Error;

	explicit FAlsPredictionLayout(const UAlsBlueprintMoveAbility& Ability)
		: Type(Ability.PredictionData.GetScriptStruct())
	{
		if (!Type)
		{
			Error = TEXT("Select a Prediction Data struct in Class Defaults.");
		}
		else if (Type == FAlsBlueprintMoveTarget::StaticStruct())
		{
			Hash = FCrc::StrCrc32(TEXT("ALS.GrappleTarget.v1"), Hash);
			Bits += 2 + AlsPrediction::ReferenceBits + AlsPrediction::PointBits;
		}
		else if (Ability.IsA<UAlsGrappleMoveAbility>())
		{
			Error = TEXT("Native grapple requires ALS Grapple Target. Derive other schemas from AlsBlueprintMoveAbility.");
		}
		else
		{
			Append(Type, 0, Type->GetName(), 0);
		}
	}

	void Append(const UScriptStruct* Struct, int32 Base, const FString& Path, int32 Depth)
	{
		const auto* UserStruct = Cast<UUserDefinedStruct>(Struct);
#if WITH_EDITORONLY_DATA
		if (UserStruct) Revisions.Add(Struct, Struct->FieldPathSerialNumber);
#endif
		if (Depth > 8 || (WITH_EDITOR && UserStruct && UserStruct->Status != UDSS_UpToDate))
		{
			Error = Path + TEXT(": nesting exceeds eight levels or the struct needs recompilation.");
			return;
		}
		if (!UserStruct && Struct != TBaseStructure<FVector>::Get() && Struct != TBaseStructure<FVector2D>::Get() &&
		    Struct != TBaseStructure<FRotator>::Get() && Struct != TBaseStructure<FLinearColor>::Get() &&
		    Struct != TBaseStructure<FIntPoint>::Get() && Struct != TBaseStructure<FIntVector>::Get())
		{
			Error = Path + TEXT(": unsupported struct. Use a Blueprint struct or a supported math type.");
			return;
		}

		Hash = FCrc::StrCrc32(*Struct->GetPathName(), Hash);
		const int32 InitialCount = Fields.Num();
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			const FProperty* P = *It;
			const FString FieldPath = Path + TEXT(".") + P->GetName();
			if (P->ArrayDim != 1 || P->HasAnyPropertyFlags(CPF_Transient | CPF_EditorOnly | CPF_RepSkip))
			{
				Error = FieldPath + TEXT(": fixed arrays or non-networked fields are not allowed.");
				return;
			}
			Hash = FCrc::StrCrc32(*P->GetName(), Hash);
			Hash = FCrc::StrCrc32(*P->GetClass()->GetName(), Hash);
			const int32 Offset = Base + P->GetOffset_ForInternal();
			if (const auto* Nested = CastField<FStructProperty>(P))
			{
				Append(Nested->Struct, Offset, FieldPath, Depth + 1);
				if (!Error.IsEmpty()) return;
				continue;
			}
			const auto* Numeric = CastField<FNumericProperty>(P);
			const auto* EnumProperty = CastField<FEnumProperty>(P);
			const bool bBool = P->IsA<FBoolProperty>();
			if (!Numeric && !EnumProperty && !bBool)
			{
				Error = FString::Printf(TEXT("%s (%s): use bool, number, enum or a bounded struct."), *FieldPath, *P->GetCPPType());
				return;
			}
			const UEnum* Enum = EnumProperty ? EnumProperty->GetEnum() : Numeric ? Numeric->GetIntPropertyEnum() : nullptr;
			if (Enum)
			{
				Hash = FCrc::StrCrc32(*Enum->GetPathName(), Hash);
				for (int32 Index = 0; Index < Enum->NumEnums(); ++Index)
				{
					Hash = FCrc::StrCrc32(*Enum->GetNameByIndex(Index).ToString(), Hash);
					Hash = FCrc::StrCrc32(*LexToString(Enum->GetValueByIndex(Index)), Hash);
				}
			}
			const int32 Width = bBool ? 1 : P->GetElementSize() * 8;
			Hash = FCrc::StrCrc32(*LexToString(Width), Hash);
			Fields.Add({P, Offset, Width});
			Bits += Width;
			if (Bits > AlsPrediction::MaxBits)
			{
				Error = FieldPath + TEXT(": prediction data exceeds the per-move budget.");
				return;
			}
		}
		if (Fields.Num() == InitialCount) Error = Path + TEXT(": empty struct.");
	}

	bool Accepts(const FInstancedStruct& Data) const
	{
		if (!Error.IsEmpty() || Bits > AlsPrediction::Budget() || !Data.IsValid() || Type != Data.GetScriptStruct()) return false;
		if (const auto* Target = Data.GetPtr<FAlsBlueprintMoveTarget>())
		{
			return (!Target->bRelative || Target->bValid) && !Target->Point.ContainsNaN() && Target->Point.GetAbsMax() <= WORLD_MAX;
		}
		for (const auto& Field : Fields)
		{
			if (!Field.Valid(Data.GetMemory())) return false;
		}
		return true;
	}

	template<typename T>
	bool Transfer(T& Ar, UPackageMap* Map, FInstancedStruct& Data) const
	{
		uint32 Signature = Hash;
		Ar.SerializeBits(&Signature, AlsPrediction::HashBits);
		if (Ar.IsError() || Signature != Hash) return false;
		if (Ar.IsLoading()) Data.InitializeAs(Type);
		if (auto* Target = Data.GetMutablePtr<FAlsBlueprintMoveTarget>())
		{
			return AlsPrediction::TransferTarget(Ar, Map, *Target);
		}
		for (const auto& Field : Fields)
		{
			Field.Transfer(Ar, Data.GetMutableMemory());
			if (Ar.IsError()) return false;
		}
		return true;
	}
};

const FAlsPredictionLayout& UAlsBlueprintMoveAbility::GetPredictionLayout() const
{
	// Editor struct recompilation may replace FProperty instances without changing the UScriptStruct pointer.
	const auto* Type = PredictionData.GetScriptStruct();
	if (!CachedPredictionLayout || CachedPredictionLayout->Type != Type || CachedPredictionLayout->NeedsRefresh())
	{
		CachedPredictionLayout = MakeShared<FAlsPredictionLayout>(*this);
	}
	return *CachedPredictionLayout;
}

bool UAlsBlueprintMoveAbility::AcceptsPredictionData(const FInstancedStruct& Data) const
{
	return GetPredictionLayout().Accepts(Data);
}

bool UAlsBlueprintMoveAbility::SerializePredictionData(FArchive& Ar, UPackageMap* Map, FInstancedStruct& Data) const
{
	using namespace AlsPrediction;
	if (Ar.IsLoading()) Data.Reset();
	const auto& Layout = GetPredictionLayout();
	if (Ar.IsError() || !Layout.Error.IsEmpty() || Layout.Bits > Budget()) return false;
	uint16 Count = 0;
	if (Ar.IsSaving())
	{
		if (!Layout.Accepts(Data)) return false;
		FNetBitWriter Writer(Map, Layout.Bits);
		if (!Layout.Transfer(Writer, Map, Data) || Writer.GetNumBits() + LengthBits > Layout.Bits) return false;
		Count = static_cast<uint16>(Writer.GetNumBits());
		Ar.SerializeBits(&Count, LengthBits);
		Ar.SerializeBits(Writer.GetData(), Count);
		return !Ar.IsError();
	}
	Ar.SerializeBits(&Count, LengthBits);
	if (Ar.IsError() || Count < HashBits || Count + LengthBits > Layout.Bits ||
	    (!Layout.Fields.IsEmpty() && Count + LengthBits != Layout.Bits)) return false;
	uint8 Buffer[MaxBits / 8] = {};
	Ar.SerializeBits(Buffer, Count);
	if (Ar.IsError()) return false;
	FNetBitReader Reader(Map, Buffer, Count);
	FInstancedStruct Decoded;
	if (!Layout.Transfer(Reader, Map, Decoded) || Reader.GetBitsLeft() != 0 || !Layout.Accepts(Decoded)) return false;
	Data = MoveTemp(Decoded);
	return true;
}

FString FAlsMoveDataAudit::Describe() const
{
	return FString::Printf(TEXT("%s | sample=%d bits, bound=%d bits, budget=%d bits/move"),
		Passed() ? TEXT("PASS") : *Error, SampleBits, MaxBits, BudgetBits);
}

FAlsMoveDataAudit UAlsBlueprintMoveAbility::AuditPredictionData() const
{
	FAlsMoveDataAudit Result;
	// Recheck the schema, including changes to referenced enum assets.
	CachedPredictionLayout.Reset();
	const auto& Layout = GetPredictionLayout();
	Result.BudgetBits = AlsPrediction::Budget();
	Result.MaxBits = Layout.Bits;
	Result.Error = Layout.Error;
	if (!Result.Passed()) return Result;
	if (Result.MaxBits > Result.BudgetBits)
	{
		Result.Error = TEXT("Prediction data exceeds the current packed movement budget.");
		return Result;
	}

	// Use precisely the same framing and codec as ServerMovePacked. Never require a running net driver.
	auto Sample = PredictionData;
	FNetBitWriter Writer(Result.BudgetBits);
	if (!SerializePredictionData(Writer, nullptr, Sample))
	{
		Result.Error = TEXT("Invalid default values or an object reference requiring a live package map.");
		return Result;
	}
	Result.SampleBits = static_cast<int32>(Writer.GetNumBits());
	FNetBitReader Reader(nullptr, Writer.GetData(), Writer.GetNumBits());
	FInstancedStruct Decoded;
	if (!SerializePredictionData(Reader, nullptr, Decoded) || Reader.GetBitsLeft() || !(Decoded == Sample))
	{
		Result.Error = TEXT("Prediction Data defaults did not round-trip exactly.");
	}
	return Result;
}

#if WITH_EDITOR
EDataValidationResult UAlsBlueprintMoveAbility::IsDataValid(FDataValidationContext& Context) const
{
	const auto Parent = Super::IsDataValid(Context);
	const auto Audit = AuditPredictionData();
	if (!Audit.Passed())
	{
		Context.AddError(FText::FromString(Audit.Describe()));
		return EDataValidationResult::Invalid;
	}
	return Parent == EDataValidationResult::Invalid ? Parent : EDataValidationResult::Valid;
}
#endif
```

### Source/ALSExtend/Public/AlsBlueprintMoveNetwork.h

```cpp
#pragma once

#include "AlsBlueprintMoveAbility.h"
#include "AlsCharacterMovementComponent.h"

// Preserve the ALS gait, stance and rotation payload, including its MoveAutonomous downcast.
class FAlsBlueprintNetworkMoveData final : public FAlsCharacterNetworkMoveData
{
public:
	FAlsBlueprintMoveInput Input;

	virtual void ClientFillNetworkMoveData(const FSavedMove_Character& Move, ENetworkMoveType MoveType) override;
	virtual bool Serialize(UCharacterMovementComponent& Movement, FArchive& Ar, UPackageMap* Map, ENetworkMoveType MoveType) override;
};

class FAlsBlueprintMoveDataContainer final : public FCharacterNetworkMoveDataContainer
{
public:
	FAlsBlueprintMoveDataContainer();

	virtual bool Serialize(UCharacterMovementComponent& Movement, FArchive& Ar, UPackageMap* Map) override;

	// True only while UE's CallServerMovePacked supplies its FNetBitWriter.
	bool bWritingPackedRPC = false;

private:
	TStaticArray<FAlsBlueprintNetworkMoveData, 3> Slots;
};
```

### Source/ALSExtend/Private/AlsBlueprintMoveNetwork.cpp

```cpp
#include "AlsBlueprintMoveNetwork.h"

#include "AlsCharacterMovementComponent_Extend.h"
#include "Utility/AlsGameplayTags_Extend.h"
#include "HAL/IConsoleManager.h"
#include "UObject/CoreNet.h"

FAlsBlueprintMoveDataContainer::FAlsBlueprintMoveDataContainer()
{
	NewMoveData = &Slots[0];
	PendingMoveData = &Slots[1];
	OldMoveData = &Slots[2];
}

void UAlsCharacterMovementComponent_Extend::CallServerMovePacked(const FSavedMove_Character* NewMove,
	const FSavedMove_Character* PendingMove, const FSavedMove_Character* OldMove)
{
	TGuardValue<bool> Scope(BlueprintMoveDataContainer.bWritingPackedRPC, true);
	Super::CallServerMovePacked(NewMove, PendingMove, OldMove);
}

bool FAlsBlueprintMoveDataContainer::Serialize(UCharacterMovementComponent& Movement, FArchive& Ar, UPackageMap* Map)
{
	if (!FCharacterNetworkMoveDataContainer::Serialize(Movement, Ar, Map)) return false;
	if (bWritingPackedRPC && Ar.IsSaving())
	{
		// Measure after base movement, ALS, dynamic tags and every optional slot have been written.
		// Don't downcast arbitrary archives used by tooling outside CallServerMovePacked.
		static const auto* Limit = IConsoleManager::Get().FindConsoleVariable(TEXT("p.NetPackedMovementMaxBits"));
		const int64 Bits = static_cast<FNetBitWriter&>(Ar).GetNumBits();
		if (Bits > (Limit ? Limit->GetInt() : 4096))
		{
			UE_LOG(LogTemp, Warning, TEXT("ALS: rejected %lld-bit packed movement before RPC. Check movement/tag overhead and Prediction Data."), Bits);
			return false;
		}
	}
	return true;
}

void FAlsBlueprintNetworkMoveData::ClientFillNetworkMoveData(const FSavedMove_Character& Move, ENetworkMoveType MoveType)
{
	FAlsCharacterNetworkMoveData::ClientFillNetworkMoveData(Move, MoveType);
	Input = static_cast<const FAlsSavedMove_Extend&>(Move).SavedBlueprintInput;
}

bool FAlsBlueprintNetworkMoveData::Serialize(UCharacterMovementComponent& Movement, FArchive& Ar,
	UPackageMap* Map, ENetworkMoveType MoveType)
{
	if (Ar.IsLoading()) Input = {};
	// An RPC rejected by the packed-bit limit can reach CMC with an empty bit reader.
	// Reject it before the base serializer tries to read even the timestamp.
	if (Ar.IsError() || (Ar.IsLoading() && Ar.AtEnd()))
	{
		return false;
	}
	if (!FAlsCharacterNetworkMoveData::Serialize(Movement, Ar, Map, MoveType))
	{
		return false;
	}
	if ((CompressedMoveFlags & FAlsSavedMove_Extend::FLAG_BlueprintMove) == 0)
	{
		Input = FAlsBlueprintMoveInput();
		return true;
	}
	// Use this slot's saved tag, not the current active ability. Pending/Old may refer to different abilities.
	const auto* Extended = Cast<UAlsCharacterMovementComponent_Extend>(&Movement);
	if (!Extended) return false;
	uint8 CustomTag = Ar.IsSaving() && Input.AbilityTag != AlsBlueprintMoveTags::Grapple;
	Ar.SerializeBits(&CustomTag, 1);
	if (Ar.IsError()) return false;
	if (CustomTag)
	{
		bool bSuccess = false;
		if (!Input.AbilityTag.NetSerialize(Ar, Map, bSuccess) || !bSuccess || Ar.IsError()) return false;
	}
	else if (Ar.IsLoading())
	{
		Input.AbilityTag = AlsBlueprintMoveTags::Grapple;
	}

	const auto Class = Extended->BlueprintMoveAbilities.FindRef(Input.AbilityTag);
	if (!Class || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated) ||
	    !Class.GetDefaultObject()->SerializePredictionData(Ar, Map, Input.PredictionData))
	{
		if (Ar.IsLoading()) Input = {};
		return false;
	}
	return true;
}

bool FAlsSavedMove_Extend::IsImportantMove(const FSavedMovePtr& LastAckedMove) const
{
	if (!LastAckedMove.IsValid())
	{
		return true;
	}
	const auto& Previous = static_cast<const FAlsSavedMove_Extend&>(*LastAckedMove);
	const auto& OldInput = Previous.SavedBlueprintInput;
	return SavedBlueprintInput.AbilityTag != OldInput.AbilityTag ||
	       !(SavedBlueprintInput.PredictionData == OldInput.PredictionData) ||
	       FAlsSavedMove::IsImportantMove(LastAckedMove);
}
```

### Source/ALSExtend/Private/AlsCharacterMovementComponent_Blueprint.cpp

```cpp
#include "AlsCharacterMovementComponent_Extend.h"

#include "GameFramework/Character.h"
#include "Components/PrimitiveComponent.h"

bool FAlsBlueprintMoveTarget::Resolve(FVector& OutLocation) const
{
	if (!bValid) return false;
	const auto* Target = Component.Get();
	if (bRelative && (!Target || !Target->IsRegistered())) return false;
	const FVector WorldPoint = bRelative ? Target->GetComponentTransform().TransformPosition(Point) : FVector(Point);
	if (WorldPoint.ContainsNaN()) return false;
	OutLocation = WorldPoint;
	return true;
}

FAlsBlueprintMoveAnimationState FAlsBlueprintMoveAnimationState::Capture(const AActor* Owner)
{
	check(IsInGameThread());
	const auto* Character = Cast<ACharacter>(Owner);
	const auto* Movement = IsValid(Character) ? Cast<UAlsCharacterMovementComponent_Extend>(Character->GetCharacterMovement()) : nullptr;
	return IsValid(Movement) ? Movement->GetBlueprintMoveAnimationState() : FAlsBlueprintMoveAnimationState();
}

FAlsBlueprintMoveAnimationState UAlsCharacterMovementComponent_Extend::GetBlueprintMoveAnimationState() const
{
	check(IsInGameThread());
	FAlsBlueprintMoveAnimationState State;
	if (!HasValidData() || !IsBlueprintMoving() || !ActiveBlueprintMoveTag.IsValid()) return State;

	State.bActive = true;
	State.AbilityTag = ActiveBlueprintMoveTag;
	State.Velocity = Velocity;
	State.bOverridesRotation = bBlueprintMoveOverridesRotation;
	State.bHasSimulationInput = CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy &&
	                            SimulationInput.AbilityTag == ActiveBlueprintMoveTag;
	const auto& Target = State.bHasSimulationInput && LocalBlueprintTarget.bValid ? LocalBlueprintTarget : VerifiedBlueprintTarget;
	State.bHasTarget = Target.Resolve(State.TargetLocation);
	State.bRelativeTarget = State.bHasTarget && Target.bRelative;
	if (State.bHasTarget)
	{
		const FVector ToTarget = State.TargetLocation - CharacterOwner->GetActorLocation();
		State.TargetDirection = ToTarget.GetSafeNormal();
		State.TargetDistance = UE_REAL_TO_FLOAT(ToTarget.Size());
	}
	return State;
}

FInstancedStruct UAlsCharacterMovementComponent_Extend::GetActivePredictionData() const
{
	check(IsInGameThread());
	if (!HasValidData() || !IsBlueprintMoving() || CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy ||
	    !ActiveBlueprintMoveTag.IsValid() || SimulationInput.AbilityTag != ActiveBlueprintMoveTag) return {};
	return SimulationInput.PredictionData;
}

bool UAlsCharacterMovementComponent_Extend::RequestBlueprintMove(const FAlsBlueprintMoveInput& Input)
{
	if (!HasValidData() || !CharacterOwner->IsLocallyControlled() || IsReplayingBlueprintMove() ||
	    (CharacterOwner->GetLocalRole() == ROLE_AutonomousProxy && !ShouldUsePackedMovementRPCs()) ||
	    !BlueprintMoveAbilities.FindRef(Input.AbilityTag))
	{
		return false;
	}

	const auto* Ability = ResolveBlueprintMove(Input.AbilityTag);
	if (!IsValid(Ability)) return false;
	const auto& Initial = Input.PredictionData.IsValid() ? Input.PredictionData : Ability->PredictionData;
	if (!Ability->AcceptsPredictionData(Initial)) return false;
	auto Data = Ability->BuildPredictionData(CharacterOwner, Initial);
	if (!HasValidData() || !IsValid(Ability) || !Ability->AcceptsPredictionData(Data)) return false;
	RequestedBlueprintInput.AbilityTag = Input.AbilityTag;
	RequestedBlueprintInput.PredictionData = MoveTemp(Data);
	return true;
}

void UAlsCharacterMovementComponent_Extend::StopBlueprintMove()
{
	if (!IsReplayingBlueprintMove())
	{
		RequestedBlueprintInput = FAlsBlueprintMoveInput();
	}
}

UAlsBlueprintMoveAbility* UAlsCharacterMovementComponent_Extend::ResolveBlueprintMove(const FGameplayTag& Tag)
{
	const TSubclassOf<UAlsBlueprintMoveAbility> AbilityClass = BlueprintMoveAbilities.FindRef(Tag);
	if (!AbilityClass || AbilityClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated))
	{
		return nullptr;
	}

	auto& Instance = BlueprintMoveInstances.FindOrAdd(Tag);
	if (!IsValid(Instance) || Instance->GetClass() != AbilityClass.Get())
	{
		Instance = NewObject<UAlsBlueprintMoveAbility>(this, AbilityClass.Get());
	}
	return Instance.Get();
}

void UAlsCharacterMovementComponent_Extend::UpdateBlueprintMove()
{
	// SetMoveFor captured the initial autonomous input; PrepMoveFor restored it during replay.
	// A listen host, standalone player or locally controlled bot runs without a saved move.
	if (CharacterOwner->HasAuthority())
	{
		if (const auto* Data = static_cast<const FAlsBlueprintNetworkMoveData*>(GetCurrentNetworkMoveData()))
		{
			SimulationInput = Data->Input;
		}
		else if (CharacterOwner->IsLocallyControlled())
		{
			SimulationInput = RequestedBlueprintInput;
		}
		else
		{
			// A forced server tick without a client command is not permission to start a new ability.
			SimulationInput = FAlsBlueprintMoveInput();
		}
	}

	if (!SimulationInput.AbilityTag.IsValid() && !IsBlueprintMoving())
	{
		return;
	}

	// Built-in ALS modes, movement locks and root motion always take priority.
	if (bMovementModeLocked || (!IsBlueprintMoving() && MovementMode != MOVE_Falling &&
	    MovementMode != MOVE_Walking && MovementMode != MOVE_NavWalking))
	{
		return;
	}

	UAlsBlueprintMoveAbility* Ability = SimulationInput.AbilityTag.IsValid() ? ResolveBlueprintMove(SimulationInput.AbilityTag) : nullptr;
	FAlsBlueprintMoveTarget Presentation;
	if (!Ability || bInputBlocked || HasAnimRootMotion() || CurrentRootMotion.HasVelocity() ||
	    !Ability->ValidatePrediction(*CharacterOwner, SimulationInput.PredictionData, Presentation) ||
	    !Ability->CanSimulateMove(CharacterOwner, SimulationInput))
	{
		LeaveBlueprintMove();
		return;
	}
	if (!HasValidData()) return;
	if (!Presentation.bValid)
	{
		FVector WorldTarget = FVector::ZeroVector;
		if (Ability->GetMoveAnimationTarget(CharacterOwner, SimulationInput, WorldTarget) &&
		    !WorldTarget.ContainsNaN() && WorldTarget.GetAbsMax() <= WORLD_MAX)
		{
			Presentation.bValid = true;
			Presentation.Point = WorldTarget.GridSnap(0.1);
		}
		if (!HasValidData()) return;
	}
	if (ActiveBlueprintMoveTag != SimulationInput.AbilityTag)
	{
		bBlueprintMoveOverridesRotation = false;
	}
	ActiveBlueprintMoveTag = SimulationInput.AbilityTag;
	LocalBlueprintTarget = Presentation;
	VerifiedBlueprintTarget = Ability->bReplicateVerifiedTarget ? Presentation : FAlsBlueprintMoveTarget();
	if (!IsBlueprintMoving())
	{
		SetMovementMode(MOVE_Custom, CMOVE_Blueprint);
	}
}

void UAlsCharacterMovementComponent_Extend::LeaveBlueprintMove()
{
	if (!HasValidData() || !IsBlueprintMoving() || bMovementModeLocked)
	{
		return;
	}
	const auto* Ability = BlueprintMoveInstances.FindRef(ActiveBlueprintMoveTag).Get();
	if (Ability && Ability->bStopOnRelease)
	{
		Velocity = FVector::ZeroVector;
	}

	// Let falling detect landing and process any remaining time through CMC.
	SetMovementMode(MOVE_Falling);
}

bool UAlsCharacterMovementComponent_Extend::ShouldCorrectRotation() const
{
	// Restart relative/interpolated rotation from the server pose when CMC corrects a predicted move.
	return (IsBlueprintMoving() && bBlueprintMoveOverridesRotation) || Super::ShouldCorrectRotation();
}

void UAlsCharacterMovementComponent_Extend::PhysicsRotation(float DeltaTime)
{
	// CMC normally rotates again after StartNewPhysics. Never overwrite this step's ability result.
	if (!IsBlueprintMoving() || !bBlueprintMoveOverridesRotation)
	{
		Super::PhysicsRotation(DeltaTime);
	}
}

void UAlsCharacterMovementComponent_Extend::PhysBlueprintMove(float DeltaTime, int32 Iterations)
{
	if (!HasValidData() || DeltaTime < MIN_TICK_TIME || CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy ||
	    bMovementModeLocked)
	{
		return;
	}

	const auto* Ability = BlueprintMoveInstances.FindRef(ActiveBlueprintMoveTag).Get();
	if (!IsValid(Ability) || ActiveBlueprintMoveTag != SimulationInput.AbilityTag)
	{
		LeaveBlueprintMove();
		if (!IsBlueprintMoving())
		{
			StartNewPhysics(DeltaTime, Iterations);
		}
		return;
	}

	float Remaining = DeltaTime;
	while (Remaining >= MIN_TICK_TIME && Iterations < MaxSimulationIterations && HasValidData() && IsBlueprintMoving())
	{
		const float Step = GetSimulationTimeStep(Remaining, ++Iterations);
		FVector DesiredVelocity = FVector::ZeroVector;
		const bool bMove = !HasAnimRootMotion() && !CurrentRootMotion.HasVelocity() &&
		                   Ability->ComputeMoveVelocity(CharacterOwner, SimulationInput, Velocity, Step, DesiredVelocity);
		if (!HasValidData())
		{
			return;
		}
		if (!bMove || !IsBlueprintMoving() || DesiredVelocity.ContainsNaN() || !FMath::IsFinite(Ability->MaxMoveSpeed))
		{
			LeaveBlueprintMove();
			if (!IsBlueprintMoving())
			{
				StartNewPhysics(Remaining, Iterations);
			}
			return;
		}

		Remaining -= Step;
		bJustTeleported = false;
		Velocity = DesiredVelocity.GetClampedToMaxSize(FMath::Max(0.0f, Ability->MaxMoveSpeed));
		const FQuat CurrentQuat = UpdatedComponent->GetComponentQuat();
		const FRotator CurrentRotation = CurrentQuat.Rotator();
		FRotator DesiredRotation = CurrentRotation;
		const bool bOverride = Ability->ComputeMoveRotation(CharacterOwner, SimulationInput, CurrentRotation,
		                                                   Velocity, Step, DesiredRotation);
		if (!HasValidData() || !IsBlueprintMoving())
		{
			return;
		}

		bBlueprintMoveOverridesRotation = bOverride && !DesiredRotation.ContainsNaN();
		FQuat StepRotation = CurrentQuat;
		if (bBlueprintMoveOverridesRotation)
		{
			const float Speed = Ability->RotationInterpSpeed;
			const FRotator Target = DesiredRotation.GetNormalized();
			StepRotation = (Speed > 0.0f && FMath::IsFinite(Speed)
				? FMath::RInterpTo(CurrentRotation, Target, Step, Speed) : Target).Quaternion();
		}
		const FVector Delta = Velocity * Step;
		const FVector Start = UpdatedComponent->GetComponentLocation();
		FHitResult Hit;
		SafeMoveUpdatedComponent(Delta, StepRotation, true, Hit);
		if (Hit.IsValidBlockingHit() && HasValidData() && IsBlueprintMoving())
		{
			HandleImpact(Hit, Step, Delta);
			if (HasValidData() && IsBlueprintMoving() && Ability->bSlideAlongSurface)
			{
				SlideAlongSurface(Delta, 1.0f - Hit.Time, Hit.Normal, Hit, true);
			}
		}

		if (!HasValidData())
		{
			return;
		}
		if (!IsBlueprintMoving())
		{
			StartNewPhysics(Remaining, Iterations);
			return;
		}
		if (!bJustTeleported)
		{
			Velocity = (UpdatedComponent->GetComponentLocation() - Start) / Step;
		}
	}
}
```

### Source/ALSExtend/Private/Tests/AlsBlueprintMoveTests.cpp

```cpp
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
```

### Source/ALSEditor/Private/Tests/AlsBlueprintMoveAuditTests.cpp

```cpp
#include "AlsBlueprintMoveAbility.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AlsCharacterMovementComponent_Extend.h"
#include "Engine/Blueprint.h"
#include "Utility/AlsGameplayTags_Extend.h"
#include "EdGraphSchema_K2.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/StructureEditorUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/DataValidation.h"
#include "StructUtils/UserDefinedStruct.h"
#include "UObject/CoreNet.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAlsMoveSchemaTest, "ALSExtend.BlueprintMove.AssetAudit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAlsMoveSchemaTest::RunTest(const FString& Parameters)
{
	const auto NewStruct = []()
	{
		return FStructureEditorUtils::CreateUserDefinedStruct(GetTransientPackage(),
			MakeUniqueObjectName(GetTransientPackage(), UUserDefinedStruct::StaticClass(), TEXT("ALS_MoveFields")), RF_Transient);
	};
	const auto Add = [](UUserDefinedStruct* Type, FName Kind, UObject* Struct = nullptr, EPinContainerType Container = EPinContainerType::None)
	{
		return FStructureEditorUtils::AddVariable(Type, FEdGraphPinType(Kind, NAME_None, Struct, Container, false, FEdGraphTerminalType()));
	};

	auto* Schema = NewStruct(); // Starts with a bool.
	if (!TestNotNull(TEXT("Create Blueprint struct"), Schema) ||
	    !TestTrue(TEXT("Add integer"), Add(Schema, UEdGraphSchema_K2::PC_Int)) ||
	    !TestTrue(TEXT("Add vector"), Add(Schema, UEdGraphSchema_K2::PC_Struct, TBaseStructure<FVector>::Get()))) return false;

	AddExpectedMessage(TEXT("Select a Prediction Data struct in Class Defaults."), ELogVerbosity::Warning);
	auto* BP = FKismetEditorUtilities::CreateBlueprint(UAlsBlueprintMoveAbility::StaticClass(), GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BP_ALS_SchemaTest")), BPTYPE_Normal);
	if (!TestNotNull(TEXT("Create ability Blueprint"), BP) || !BP->GeneratedClass) return false;
	auto* Ability = CastChecked<UAlsBlueprintMoveAbility>(BP->GeneratedClass->GetDefaultObject());
	TestFalse(TEXT("Unconfigured type fails"), Ability->AuditPredictionData().Passed());
	Ability->PredictionData.InitializeAs(Schema);
	FKismetEditorUtilities::CompileBlueprint(BP);
	Ability = CastChecked<UAlsBlueprintMoveAbility>(BP->GeneratedClass->GetDefaultObject());
	const auto Result = Ability->AuditPredictionData();
	AddInfo(Result.Describe());
	if (!TestTrue(TEXT("Blueprint struct survives compilation"), Result.Passed() && Result.MaxBits == 267 && Result.SampleBits == 267)) return false;
	FDataValidationContext ValidContext;
	TestTrue(TEXT("Asset validation accepts bounded type"), BP->IsDataValid(ValidContext) == EDataValidationResult::Valid);
	FInstancedStruct Sample = Ability->PredictionData;
	auto* Memory = Sample.GetMutableMemory();
	for (TFieldIterator<FProperty> It(Schema); It; ++It)
	{
		if (auto* Flag = CastField<FBoolProperty>(*It)) Flag->SetPropertyValue_InContainer(Memory, true);
		if (auto* Number = CastField<FIntProperty>(*It)) Number->SetPropertyValue_InContainer(Memory, -73);
		if (auto* Vector = CastField<FStructProperty>(*It)) *Vector->ContainerPtrToValuePtr<FVector>(Memory) = FVector(321.25, -104.5, 9.0);
	}
	FNetBitWriter Writer(1024);
	if (!TestTrue(TEXT("Serialize non-default Blueprint data"), Ability->SerializePredictionData(Writer, nullptr, Sample))) return false;
	FNetBitReader Reader(nullptr, Writer.GetData(), Writer.GetNumBits());
	FInstancedStruct Received;
	TestTrue(TEXT("Runtime matches audit and round-trips every field"), Writer.GetNumBits() == Result.SampleBits &&
	         Ability->SerializePredictionData(Reader, nullptr, Received) && Reader.GetBitsLeft() == 0 && Received == Sample &&
	         !(Received == Ability->PredictionData));

	// Route an actual user-defined payload through all three CMC slots using this test Blueprint's CDO.
	auto* Movement = NewObject<UAlsCharacterMovementComponent_Extend>();
	Movement->BlueprintMoveAbilities.Add(AlsBlueprintMoveTags::Grapple, BP->GeneratedClass.Get());
	auto& Container = Movement->GetNetworkMoveDataContainer();
	Container.bHasPendingMove = Container.bHasOldMove = true;
	for (auto* Slot : {Container.GetNewMoveData(), Container.GetPendingMoveData(), Container.GetOldMoveData()})
	{
		auto* Move = static_cast<FAlsBlueprintNetworkMoveData*>(Slot);
		Move->CompressedMoveFlags = FAlsSavedMove_Extend::FLAG_BlueprintMove;
		Move->Input.AbilityTag = AlsBlueprintMoveTags::Grapple;
		Move->Input.PredictionData = Sample;
	}
	FNetBitWriter Packet(4096);
	if (!TestTrue(TEXT("Write UDS packet"), Container.Serialize(*Movement, Packet, nullptr))) return false;
	FNetBitReader PacketReader(nullptr, Packet.GetData(), Packet.GetNumBits());
	TestTrue(TEXT("Read UDS packet"), Container.Serialize(*Movement, PacketReader, nullptr) && PacketReader.GetBitsLeft() == 0 &&
	         static_cast<FAlsBlueprintNetworkMoveData*>(Container.GetOldMoveData())->Input.PredictionData == Sample);
	AddInfo(FString::Printf(TEXT("Three Blueprint struct moves with default ALS tags: %lld bits"), Packet.GetNumBits()));

	auto* Dynamic = NewStruct();
	if (!TestTrue(TEXT("Add array"), Add(Dynamic, UEdGraphSchema_K2::PC_Int, nullptr, EPinContainerType::Array))) return false;
	Ability->PredictionData.InitializeAs(Dynamic);
	AddExpectedMessage(TEXT("use bool, number, enum or a bounded struct."), ELogVerbosity::Warning,
	                   EAutomationExpectedMessageFlags::Contains, 0);
	FKismetEditorUtilities::CompileBlueprint(BP);
	Ability = CastChecked<UAlsBlueprintMoveAbility>(BP->GeneratedClass->GetDefaultObject());
	FDataValidationContext InvalidContext;
	TestTrue(TEXT("Reject an empty dynamic array even if its default is small"), !Ability->AuditPredictionData().Passed() &&
	         BP->IsDataValid(InvalidContext) == EDataValidationResult::Invalid);

	auto* Huge = NewStruct();
	for (int32 Index = 0; Index < 4; ++Index)
	{
		if (!Add(Huge, UEdGraphSchema_K2::PC_Struct, TBaseStructure<FVector>::Get())) return false;
	}
	Ability->PredictionData.InitializeAs(Huge);
	const auto Oversize = Ability->AuditPredictionData();
	AddInfo(Oversize.Describe());
	TestTrue(TEXT("Oversized Blueprint struct fails runtime and audit"), !Oversize.Passed() &&
	         Oversize.MaxBits > Oversize.BudgetBits && !Ability->AcceptsPredictionData(Ability->PredictionData));
	Ability->PredictionData.InitializeAs(FHitResult::StaticStruct());
	TestFalse(TEXT("Hit results are not a bounded schema"), Ability->AuditPredictionData().Passed());
	return true;
}
#endif
```
