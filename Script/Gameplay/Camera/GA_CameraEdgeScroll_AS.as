// 屏幕边缘推屏（WC3 风格）：鼠标贴近视口边缘时移动 CommandPawn（不可见指挥壳，相机挂在它身上），
// 等价于平移视野；不影响局内单位。
//
// 常驻被动 GA：ActivationPolicy=OnSpawn（授予后由 UCBAGameplayAbility::OnGiveAbility 自动激活，
// 仅本地控制端），激活后不 End，由 UAbilityTask_CameraEdgeScroll_AS 的 TickTask 每帧轮询光标位置
// 并移动 CommandPawn。在 AS_Control 里授予，InputTag 留空（不走输入触发）。
class UGA_CameraEdgeScroll_AS : UCBAGameplayAbility
{
	default InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	default NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	default ActivationPolicy = EAssemblyAbilityActivationPolicy::OnSpawn;

	UPROPERTY()
	UAbilityTask_CameraEdgeScroll_AS EdgeScrollTask;

	UFUNCTION(BlueprintOverride)
	void ActivateAbility()
	{
		AActor Avatar = GetAvatarActorFromActorInfo();
		if (Avatar == nullptr)
		{
			EndAbility();
			return;
		}

		// 先创建不启动：给任务赋目标后再 ReadyForActivation（走 mixin 暴露的 GAS 标准启动）
		EdgeScrollTask = Cast<UAbilityTask_CameraEdgeScroll_AS>(
			UAngelscriptAbilityTask::CreateAbilityTask(
				UAbilityTask_CameraEdgeScroll_AS::StaticClass(), this));
		if (EdgeScrollTask == nullptr)
		{
			Log("GA_CameraEdgeScroll_AS: 创建 UAbilityTask_CameraEdgeScroll_AS 失败");
			EndAbility();
			return;
		}

		EdgeScrollTask.TargetPawn = Avatar;
		EdgeScrollTask.ReadyForActivation();
	}
};
