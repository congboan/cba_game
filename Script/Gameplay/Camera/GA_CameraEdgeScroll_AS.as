// 屏幕边缘推屏（WC3 风格）：鼠标贴近视口边缘时移动 CommandPawn（不可见指挥壳，相机挂在它身上），
// 等价于平移视野；不影响局内单位（建筑工/塔等是独立 Actor）。
//
// 常驻被动 GA：ActivationPolicy=OnSpawn（授予后由 UCBAGameplayAbility::OnGiveAbility 自动激活，
// 仅本地控制端），激活后不 End；创建通用 UAbilityTask_Tick_AS 并把 OnTick 绑到本类的
// OnEdgeScrollTick，每帧业务逻辑全部在本类里。
// 在 AS_Control 里授予，InputTag 留空（不走输入触发）。
//
// 方向约定：相机 yaw=0、俯角固定（-55.5°）：屏幕上 = 世界 +X，下 = -X，右 = +Y，左 = -Y。
// 读数：APlayerController.GetMousePosition / GetViewportSize（视口像素坐标）。
//   不用 WidgetLayoutLibrary：带 WorldContext 隐参且依赖 GameViewport geometry，
//   编辑器内嵌 PIE 下取不到 viewport（实测 size 0）。
class UGA_CameraEdgeScroll_AS : UCBAGameplayAbility
{
	default InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	default NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	default ActivationPolicy = EAssemblyAbilityActivationPolicy::OnSpawn;

	// 边缘触发带宽度（视口像素）
	UPROPERTY(Category = "Camera|EdgeScroll")
	float EdgeMargin = 12.0;

	// 推屏速度（cm/s）
	UPROPERTY(Category = "Camera|EdgeScroll")
	float PanSpeed = 1500.0;

	// 通用 tick 转发任务（仅广播 OnTick，逻辑在本类）
	UPROPERTY()
	UAbilityTask_Tick_AS TickTask;

	UFUNCTION(BlueprintOverride)
	void ActivateAbility()
	{
		AActor Avatar = GetAvatarActorFromActorInfo();
		if (Avatar == nullptr)
		{
			EndAbility();
			return;
		}

		// 先创建不启动：绑定回调后再 ReadyForActivation
		TickTask = Cast<UAbilityTask_Tick_AS>(
			UAngelscriptAbilityTask::CreateAbilityTask(
				UAbilityTask_Tick_AS::StaticClass(), this));
		if (TickTask == nullptr)
		{
			Log("GA_CameraEdgeScroll_AS: 创建 UAbilityTask_Tick_AS 失败");
			EndAbility();
			return;
		}

		TickTask.OnTick.AddUFunction(this, FName("OnEdgeScrollTick"));
		TickTask.ReadyForActivation();
	}

	// 每帧推屏（由 UAbilityTask_Tick_AS.OnTick 广播驱动）
	UFUNCTION()
	void OnEdgeScrollTick(float DeltaTimeSecs)
	{
		AActor TargetPawn = GetAvatarActorFromActorInfo();
		if (TargetPawn == nullptr)
		{
			return;
		}

		APawn Pawn = Cast<APawn>(TargetPawn);
		if (Pawn == nullptr)
		{
			return;
		}
		APlayerController PlayerController = Cast<APlayerController>(Pawn.GetController());
		if (PlayerController == nullptr)
		{
			return;
		}

		// 光标与视口尺寸（视口局部像素坐标；float32/int32 匹配 C++ 引用的精确重载）
		float32 MouseX = 0.0;
		float32 MouseY = 0.0;
		if (!PlayerController.GetMousePosition(MouseX, MouseY))
		{
			return;
		}
		int32 ViewSizeX = 0;
		int32 ViewSizeY = 0;
		PlayerController.GetViewportSize(ViewSizeX, ViewSizeY);
		if (ViewSizeX <= 1 || ViewSizeY <= 1)
		{
			return;
		}

		// 光标离开视口（含失焦）时不推屏
		if (MouseX < 0.0 || MouseY < 0.0 || MouseX > ViewSizeX || MouseY > ViewSizeY)
		{
			return;
		}

		double DirX = 0.0;
		double DirY = 0.0;

		// 屏幕左右 → 世界 Y（右边缘 = +Y，左边缘 = -Y）
		if (MouseX <= EdgeMargin)
		{
			DirY = -1.0;
		}
		else if (MouseX >= ViewSizeX - EdgeMargin)
		{
			DirY = 1.0;
		}

		// 屏幕上下 → 世界 X（上边缘 = +X，下边缘 = -X）
		if (MouseY <= EdgeMargin)
		{
			DirX = 1.0;
		}
		else if (MouseY >= ViewSizeY - EdgeMargin)
		{
			DirX = -1.0;
		}

		if (DirX == 0.0 && DirY == 0.0)
		{
			return;
		}

		// 斜向不加速：统一归一化
		double Length = Math::Sqrt(DirX * DirX + DirY * DirY);
		DirX /= Length;
		DirY /= Length;

		FVector Delta(DirX * PanSpeed * DeltaTimeSecs, DirY * PanSpeed * DeltaTimeSecs, 0.0);
		FVector NewLocation = TargetPawn.GetActorLocation() + Delta;

		FHitResult Hit;
		TargetPawn.SetActorLocation(NewLocation, false, Hit, false);
	}
};
