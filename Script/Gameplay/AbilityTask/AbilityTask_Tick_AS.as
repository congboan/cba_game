// 通用每帧任务：只负责每帧把 DeltaTime 广播给回调，不含任何业务逻辑。
//
// 用法（在 GA 的 ActivateAbility 里）：
//   TickTask = Cast<UAbilityTask_Tick_AS>(
//       UAngelscriptAbilityTask::CreateAbilityTask(UAbilityTask_Tick_AS::StaticClass(), this));
//   TickTask.OnTick.AddUFunction(this, FName("OnXxxTick"));   // OnXxxTick 必须是 UFUNCTION()
//   TickTask.ReadyForActivation();
// 任务随 GA 结束销毁；业务逻辑（读输入、移动、改状态等）写在 GA 的回调函数里。
//
// 原理：UAngelscriptAbilityTask 的 TickTask 由 GAS 每帧驱动（需 SetIsTickingTask(true) 打开）；
//   回调走 AS 顶层 event（多播委托，生成 AddUFunction/Broadcast），接收函数须为 UFUNCTION()。

// tick 回调签名（顶层 event = 多播委托）
event void FOnAbilityTaskTick(float DeltaTime);

class UAbilityTask_Tick_AS : UAngelscriptAbilityTask
{
	// 每帧广播的 tick 回调（多播，可绑多个接收者）
	FOnAbilityTaskTick OnTick;

	UFUNCTION(BlueprintOverride)
	void Activate()
	{
		// 打开 TickTask 驱动（默认关闭）；TickTask 才会被回调
		SetIsTickingTask(true);
	}

	UFUNCTION(BlueprintOverride)
	void TickTask(float DeltaTimeSecs)
	{
		OnTick.Broadcast(DeltaTimeSecs);
	}
};
