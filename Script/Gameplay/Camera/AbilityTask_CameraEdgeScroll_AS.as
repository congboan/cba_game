// 屏幕边缘推屏的每帧驱动任务（AS 自定义 AbilityTask：TickTask 由 GAS 每帧驱动）。
//
// 归属：由 GA_CameraEdgeScroll_AS 创建（CreateAbilityTask → 赋 TargetPawn → ReadyForActivation）并常驻；
// GA 结束时任务随之销毁。
// 行为：轮询光标在视口内的位置，贴近任一边缘时沿对应方向平移 CommandPawn。
//   CommandPawn 是不可见的"指挥壳"，相机组件挂在它身上 → 移动它等价于平移视野，
//   不会移动任何局内单位（建筑工/塔等是独立 Actor）。
//   相机 yaw=0、俯角固定（-55.5°）：屏幕上方 = 世界 +X，右方 = 世界 +Y。
// 读数：APlayerController.GetMousePosition / GetViewportSize（反射 UFUNCTION，视口像素坐标）。
//   不用 WidgetLayoutLibrary：它带 WorldContext 隐参且依赖 GameViewport 的 geometry，
//   在编辑器内嵌 PIE 下取不到 viewport（实测 size 0）。
// 只在本机（LocalOnly GA）运行，不做任何复制。
class UAbilityTask_CameraEdgeScroll_AS : UAngelscriptAbilityTask
{
	// 要平移的 CommandPawn（GA 创建任务后赋值再激活）
	UPROPERTY(Category = "Camera|EdgeScroll")
	AActor TargetPawn;

	// 边缘触发带宽度（视口像素）
	UPROPERTY(Category = "Camera|EdgeScroll")
	float EdgeMargin = 12.0;

	// 推屏速度（cm/s）
	UPROPERTY(Category = "Camera|EdgeScroll")
	float PanSpeed = 1500.0;

	UFUNCTION(BlueprintOverride)
	void Activate()
	{
		// 打开 TickTask 驱动（默认关闭）；TickTask 才会被回调
		SetIsTickingTask(true);
	}

	UFUNCTION(BlueprintOverride)
	void TickTask(float DeltaTimeSecs)
	{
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
