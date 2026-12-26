// 视角能力（原蓝图 GA_Look）。
// 触发走 InputTag.WithValue.Look；基类 C++ 在 ApplyRoutedInput 返回后统一 EndAbility，
// 所以这里只负责把这一帧的原始输入喂给 PlayerController。
class UGA_Look_AS : UCBAGameplayAbility_EventRoutedInput
{
	UFUNCTION(BlueprintOverride)
	void ApplyRoutedInput(const FInputActionValue&in InputValue)
	{
		FVector2D Axis = InputValue.GetAxis2D();

		FGameplayAbilityActorInfo AbilityActorInfo = GetActorInfo();
		APlayerController PlayerController = AbilityActorInfo.PlayerController;
		if (PlayerController == nullptr)
		{
			return;
		}

		// IA_Look 产出 X=Yaw / Y=Pitch（MouseY 已在 IMC 里取反，鼠标下移抬头）。
		PlayerController.AddYawInput(float32(Axis.X));
		PlayerController.AddPitchInput(float32(Axis.Y));
	}
};
