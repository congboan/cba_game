// 跳跃能力（原蓝图 GA_Jump）。
// 取 Avatar 上的 CharacterMoverComponent：可跳则 Jump，随后结束能力。
class UGA_Jump_AS : UCBAGameplayAbility
{
	UFUNCTION(BlueprintOverride)
	void ActivateAbility()
	{
		AActor Avatar = GetAvatarActorFromActorInfo();
		UCharacterMoverComponent Mover = Cast<UCharacterMoverComponent>(
			Avatar.GetComponentByClass(UCharacterMoverComponent));

		if (Mover == nullptr)
		{
			EndAbility();
			return;
		}

		if (Mover.CanActorJump())
		{
			Mover.Jump();
		}

		EndAbility();
	}
};
