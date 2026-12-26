// Copyright Epic Games, Inc. All Rights Reserved.

#include "cba_gameEditor.h"

#include "CBADevToolset.h"
#include "Modules/ModuleManager.h"
#include "ToolsetRegistry/UToolsetRegistry.h"

void FCBAGameEditorModule::StartupModule()
{
	// 向 MCP 注册本模块的工具集；不注册的话 ToolsetRegistry 不会发现它，
	// MCP 的 list_toolsets 里也不会出现（2026-10-29 实测踩到）
	UToolsetRegistry::RegisterToolsetClass(UCBADevToolset::StaticClass());
}

void FCBAGameEditorModule::ShutdownModule()
{
	UToolsetRegistry::UnregisterToolsetClass(UCBADevToolset::StaticClass());
}

IMPLEMENT_MODULE(FCBAGameEditorModule, cba_gameEditor);
