// 俯视相机缩放（WC3 六档）：滚轮在 6 档相机距离之间切换。
// 可调参数只有两个：MaxDistance（档位 0 最远，默认 1650 cm）/ MinDistance（档位 5 最近，默认 1100 cm），
// 中间 4 档在两者之间线性均分（实际档位距离 = 1650/1540/1430/1320/1210/1100；WC3 原表
// 1650/1600/1500/1400/1275/1100 为非等距手工值，最大偏差 80 cm）。
// 在蓝图子类 GA_CameraZoom 的类默认值里调；
// AOA（俯角）War3 会随档位变化（304..339），当前 CR_SurvivalFollow 的 SetRotation 还是常量
// 俯角 -55.5°，只做了距离缩放；角度耦合后续需要给 SetRotation.Rotation 接一条 Rotator3d 相机变量。
//
// 变量：CV_BoomOffset（Vector3d，绑在 CR_SurvivalFollow 的 OffsetCameraNode.TranslationOffset 上）。
// 5.9 当前相机管线对本节点的平移偏移会**叠加两次**（实测 2×，连引擎自带 CR_Default/BoomArm 也一样），
// 所以变量里存"半值"（-Distance/2）作补偿，最终相机到 pawn 的轴向距离 = War3 Distance。
class UGA_CameraZoom_AS : UCBAGameplayAbility_EventRoutedInput
{
	// 档位 0 = 最远（1650），5 = 最近（1100）
	UPROPERTY(Category = "Camera")
	int CurrentStep = 0;

	// 最远档（档位 0）相机距离（cm）
	UPROPERTY(Category = "Camera|Zoom")
	float MaxDistance = 1650.0;

	// 最近档（档位 5）相机距离（cm）
	UPROPERTY(Category = "Camera|Zoom")
	float MinDistance = 1100.0;

	UFUNCTION(BlueprintOverride)
	void ApplyRoutedInput(const FInputActionValue&in InputValue)
	{
		float Axis = InputValue.GetAxis1D();
		if (Axis == 0.0)
		{
			return;
		}

		AActor Avatar = GetAvatarActorFromActorInfo();
		if (Avatar == nullptr)
		{
			return;
		}

		UGameplayCameraComponentBase Camera = Cast<UGameplayCameraComponentBase>(
			Avatar.GetComponentByClass(UGameplayCameraComponentBase));
		if (Camera == nullptr)
		{
			Log("GA_CameraZoom_AS: no camera component");
			return;
		}

		UVector3dCameraVariable Variable = Cast<UVector3dCameraVariable>(
			LoadObject(nullptr, "/GF_StrongholdSurvival/Camera/VC_SurvivalCamera.VC_SurvivalCamera:Vector3dCameraVariable_0"));
		if (Variable == nullptr)
		{
			Log("GA_CameraZoom_AS: 缺少相机变量 CV_BoomOffset");
			return;
		}

		FBlueprintCameraEvaluationDataRef Data = Camera.GetInitialResult();
		FVector Current = CameraVariableTable::GetVector3CameraVariable(Data, Variable);

		// 变量存半值：真实距离 = -X * 2；用当前变量值反推档位，避免 GA 实例状态与变量不同步
		float CurrentDistance = -float(Current.X) * 2.0;
		int Step = 0;
		float BestDiff = 1.0e9;
		for (int i = 0; i < 6; i++)
		{
			float Diff = Math::Abs(CurrentDistance - GetStepDistance(i));
			if (Diff < BestDiff)
			{
				BestDiff = Diff;
				Step = i;
			}
		}

		// 滚轮向上（Axis > 0）= 拉近 = 档位 +1
		if (Axis > 0.0)
		{
			Step++;
		}
		else
		{
			Step--;
		}
		if (Step < 0)
		{
			Step = 0;
		}
		if (Step > 5)
		{
			Step = 5;
		}
		CurrentStep = Step;

		float HalfDistance = GetStepDistance(Step) * 0.5;
		CameraVariableTable::SetVector3CameraVariable(Data, Variable, FVector(-HalfDistance, 0.0, 0.0));
	}

	// 档位 0 = 最远（MaxDistance），5 = 最近（MinDistance），中间线性均分
	float GetStepDistance(int Step)
	{
		float Alpha = float(Step) / 5.0;
		return MaxDistance + (MinDistance - MaxDistance) * Alpha;
	}
};
