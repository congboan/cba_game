// 移动能力（原蓝图 GA_Move_Mover）。
// 触发走 InputTag.WithValue.Move；基类 C++ 在 ApplyRoutedInput 返回后统一 EndAbility。
class UGA_Move_Mover_AS : UCBAGameplayAbility_EventRoutedInput
{
	UFUNCTION(BlueprintOverride)
	void ApplyRoutedInput(const FInputActionValue&in InputValue)
	{
		FVector2D Axis = InputValue.GetAxis2D();

		// 输入轴语义是 X=右 / Y=前；CBAMoverInputComponent 的控制空间约定是 X=前 / Y=右。
		FVector ControlSpaceIntent(Axis.Y, Axis.X, 0.0);

		AActor Avatar = GetAvatarActorFromActorInfo();
		UCBAMoverInputComponent InputComponent = Cast<UCBAMoverInputComponent>(
			Avatar.GetComponentByClass(UCBAMoverInputComponent));

		if (InputComponent == nullptr)
		{
			Log("GA_Move_Mover_AS: Avatar 上未找到 UCBAMoverInputComponent，本帧移动输入被丢弃");
			return;
		}

		InputComponent.SetMoveIntent(ControlSpaceIntent);
	}
};
