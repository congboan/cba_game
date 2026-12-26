// 点地移动（右键）：把光标投影到地面，写入 UCBAMoverInputComponent 的移动目标。
// 触发走 InputTag.MoveTo（离散按钮：AbilityInputTagPressed → DynamicSpecSourceTags → 本 GA）。
// 客户端本地执行（LocalOnly）：只写本地输入生产者的目标点；方向由 ProduceInput 每模拟步
// 解算进 Mover InputCmd，再随移动输入复制给服务器（服务器不认这个点）。
class UGA_MoveTo_AS : UCBAGameplayAbility
{
	default NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;

	// 到达判定半径（cm）：进入此范围即停步
	UPROPERTY(Category = "MoveTo")
	float AcceptanceRadius = 30.0;

	UFUNCTION(BlueprintOverride)
	void ActivateAbility()
	{
		FGameplayAbilityActorInfo AbilityInfo = GetActorInfo();
		APlayerController PlayerController = AbilityInfo.PlayerController;
		AActor Avatar = GetAvatarActorFromActorInfo();

		if (PlayerController == nullptr || Avatar == nullptr)
		{
			EndAbility();
			return;
		}

		UCBAMoverInputComponent MoverInput = Cast<UCBAMoverInputComponent>(
			Avatar.GetComponentByClass(UCBAMoverInputComponent));
		if (MoverInput == nullptr)
		{
			Log("GA_MoveTo_AS: Avatar 上未找到 UCBAMoverInputComponent，点地输入被忽略");
			EndAbility();
			return;
		}

		FVector MouseLocation;
		FVector MouseDirection;
		if (!PlayerController.DeprojectMousePositionToWorld(MouseLocation, MouseDirection))
		{
			EndAbility();
			return;
		}

		// 白盒期地面 = Avatar 根所在的水平面（Mover 沿地面走）：射线-平面直接求交，不做物理查询
		FVector AvatarLocation = Avatar.GetActorLocation();
		if (Math::Abs(MouseDirection.Z) < 0.0001)
		{
			EndAbility();
			return;
		}

		double RayT = (AvatarLocation.Z - MouseLocation.Z) / MouseDirection.Z;
		if (RayT <= 0.0)
		{
			EndAbility();
			return;
		}

		FVector Target = MouseLocation + MouseDirection * RayT;

		// 落点过远时夹到 40m 内，避免点到天空/远处把角色拉太远
		const double MaxDistance = 4000.0;
		FVector ToTarget = Target - AvatarLocation;
		ToTarget.Z = 0.0;
		if (ToTarget.Size() > MaxDistance)
		{
			Target = AvatarLocation + ToTarget.GetSafeNormal() * MaxDistance;
		}

		MoverInput.SetMoveTarget(Target, AcceptanceRadius);
		EndAbility();
	}
};
