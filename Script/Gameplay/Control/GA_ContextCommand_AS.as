// 右键上下文命令（CommandPawn 的 ASC）：只采集光标上下文 + 读本机选区 → IssueCommand，不解析目标语义。
//
// LocalPredicted + 继承 UCBAGameplayAbility_Command：客户端与服务器各有一份实例（InstancedPerActor）。
//   触发走 InputTag.ContextAction（离散按钮：AbilityInputTagPressed → DynamicSpecSourceTags → 本 GA）→
//   ProcessAbilityInput 激活 → 远程客户端激活会经 ServerTryActivateAbility 上行到服务器。
// 三路分支：
//   - 服务器（权威、非本地可控，代表远程客户端）：BeginWaitCommandTargetData 绑 TargetData 回调后保持激活，
//     校验 + 分发 StateTree 事件 + EndAbility 在 C++ 回调里做；
//   - 远程客户端：光标拾取 + 读 UCBASelectionComponent（空则忽略）→ IssueCommand → CallServerSetReplicatedTargetData；
//   - 房主 / 单机：同上，IssueCommand 走权威端即时分发。
// 行为分支（移动 / 攻击 / 采集 / 忽略）由单位自己的 StateTree 决定。
class UGA_ContextCommand_AS : UCBAGameplayAbility_Command
{
	default InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	default NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	UFUNCTION(BlueprintOverride)
	void ActivateAbility()
	{
		// 服务器端（代表远程客户端）：挂 TargetData 回调等待
		if (BeginWaitCommandTargetData())
		{
			return;
		}

		ACBACommandPawn CommandPawn = Cast<ACBACommandPawn>(GetAvatarActorFromActorInfo());
		APlayerController PlayerController = GetActorInfo().PlayerController;
		UCBASelectionComponent Selection = CommandPawn != nullptr ? CommandPawn.GetSelectionComponent() : nullptr;
		if (CommandPawn == nullptr || PlayerController == nullptr || Selection == nullptr)
		{
			EndAbility();
			return;
		}

		FVector Location = FVector::ZeroVector;
		AActor TargetActor = nullptr;
		if (!CBACommand::PickCursorTarget(PlayerController, CommandPawn, Location, TargetActor))
		{
			Log("GA_ContextCommand_AS: 光标未落在可拾取位置，命令被忽略");
			EndAbility();
			return;
		}

		Selection.PruneInvalidUnits();
		TArray<AActor> Units = Selection.GetSelectedUnits();
		if (Units.Num() == 0)
		{
			Log("GA_ContextCommand_AS: 未选中任何单位，命令被忽略");
			EndAbility();
			return;
		}

		IssueCommand(Location, TargetActor, Units);
		EndAbility();
	}
};
