// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

/**
 * cba_gameEditor 模块入口。
 *
 * MCP Toolset 不是靠 UCLASS 自动发现的，必须在 StartupModule 里显式注册
 * （对照 Plugins/SettingsFramework/Source/SettingsFrameworkEditor/Private/SettingsFrameworkEditorModule.cpp:18）。
 */
class FCBAGameEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
