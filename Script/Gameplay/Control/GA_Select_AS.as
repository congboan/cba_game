// 左键选中（CommandPawn 的 ASC）：点选 / 框选，写 UCBASelectionComponent；不管命令下发。
//
// LocalOnly（输入按钮路径：InputTag.Select → DynamicSpecSourceTags → ProcessAbilityInput）。
// 选中名单是 CommandPawn 上的 UCBASelectionComponent（纯客户端本地状态，不复制）；
// 其他 GA / UI 直接从组件读（GetSelectedUnits / OnSelectionChanged），不需要经过本 GA。
//
// 流程：左键按下 → ActivateAbility 记 PressPos → 挂 GAS 的 UAbilityTask_WaitInputRelease
//   → OnSelectReleased（松手时触发）：
//       位移 < DragThreshold → 点选：PickCursorTarget → IsCommandableUnit → Set / Clear
//       否则                → 框选：屏幕矩形 → CBACommand::PickUnitsInScreenRect → SetSelectedUnits（空则 Clear）
//   → EndAbility。
// 命令下发在 GA_ContextCommand_AS（右键）：读同一组件选区 → IssueCommand（GAS TargetData RPC / 权威端分发）。
class UGA_Select_AS : UCBAGameplayAbility
{
	default InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	default NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;

	// 点选 / 框选分界（视口像素）：松手位移小于该值视为点击
	UPROPERTY(Category = "Selection")
	float DragThreshold = 6.0;

	// 按下时的光标位置（视口像素）
	FVector2D PressPos = FVector2D(0.0, 0.0);

	// GAS 原生松开等待任务（松手帧 OnRelease 回调）
	UPROPERTY()
	UAbilityTask_WaitInputRelease ReleaseTask;

	UFUNCTION(BlueprintOverride)
	void ActivateAbility()
	{
		ACBACommandPawn CommandPawn = Cast<ACBACommandPawn>(GetAvatarActorFromActorInfo());
		APlayerController PlayerController = GetActorInfo().PlayerController;
		if (CommandPawn == nullptr || PlayerController == nullptr || CommandPawn.GetSelectionComponent() == nullptr)
		{
			EndAbility();
			return;
		}

		float32 MouseX = 0.0;
		float32 MouseY = 0.0;
		if (!PlayerController.GetMousePosition(MouseX, MouseY))
		{
			Log("GA_Select_AS: 取不到光标位置（无视口），选中被忽略");
			EndAbility();
			return;
		}
		PressPos = FVector2D(MouseX, MouseY);

		ReleaseTask = AngelscriptAbilityTask::WaitInputRelease(this, false);
		if (ReleaseTask == nullptr)
		{
			Log("GA_Select_AS: 创建 WaitInputRelease 任务失败");
			EndAbility();
			return;
		}
		ReleaseTask.OnRelease.AddUFunction(this, FName("OnSelectReleased"));
		ReleaseTask.ReadyForActivation();
	}

	// 左键松开：按按下→松开的像素位移决定走点选还是框选
	UFUNCTION()
	void OnSelectReleased(float TimeHeld)
	{
		ACBACommandPawn CommandPawn = Cast<ACBACommandPawn>(GetAvatarActorFromActorInfo());
		APlayerController PlayerController = GetActorInfo().PlayerController;
		UCBASelectionComponent Selection = CommandPawn != nullptr ? CommandPawn.GetSelectionComponent() : nullptr;
		if (CommandPawn == nullptr || PlayerController == nullptr || Selection == nullptr)
		{
			EndAbility();
			return;
		}

		float32 MouseX = 0.0;
		float32 MouseY = 0.0;
		FVector2D ReleasePos = PressPos;
		if (PlayerController.GetMousePosition(MouseX, MouseY))
		{
			ReleasePos = FVector2D(MouseX, MouseY);
		}

		double DeltaX = ReleasePos.X - PressPos.X;
		double DeltaY = ReleasePos.Y - PressPos.Y;
		if (Math::Sqrt(DeltaX * DeltaX + DeltaY * DeltaY) < DragThreshold)
		{
			// 点选
			FVector Location = FVector::ZeroVector;
			AActor TargetActor = nullptr;
			if (!CBACommand::PickCursorTarget(PlayerController, CommandPawn, Location, TargetActor)
				|| !CBACommand::IsCommandableUnit(TargetActor))
			{
				if (Selection.GetSelectedUnits().Num() > 0)
				{
					Log("GA_Select_AS: 点到非可命令对象，清空选中");
				}
				Selection.ClearSelection();
				EndAbility();
				return;
			}

			TArray<AActor> Units;
			Units.Add(TargetActor);
			Selection.SetSelectedUnits(Units);
			Log("GA_Select_AS: 选中 " + TargetActor.GetName());
			EndAbility();
			return;
		}

		// 框选
		double MinX = PressPos.X < ReleasePos.X ? PressPos.X : ReleasePos.X;
		double MaxX = PressPos.X < ReleasePos.X ? ReleasePos.X : PressPos.X;
		double MinY = PressPos.Y < ReleasePos.Y ? PressPos.Y : ReleasePos.Y;
		double MaxY = PressPos.Y < ReleasePos.Y ? ReleasePos.Y : PressPos.Y;

		TArray<AActor> Units = CBACommand::PickUnitsInScreenRect(
			PlayerController, FVector2D(MinX, MinY), FVector2D(MaxX, MaxY));
		if (Units.Num() == 0)
		{
			Selection.ClearSelection();
			Log("GA_Select_AS: 框选未命中可命令单位，清空选中");
		}
		else
		{
			Selection.SetSelectedUnits(Units);
			Log("GA_Select_AS: 框选选中可命令单位");
		}
		EndAbility();
	}
};
