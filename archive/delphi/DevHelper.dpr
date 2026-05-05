library DevHelper;

uses
  SysUtils,
  Classes,
  Windows,
  PluginMain in 'PluginMain.pas',
  QuoteUtils in 'QuoteUtils.pas',
  SQLLogger in 'SQLLogger.pas',
  HTMLGenerator in 'HTMLGenerator.pas';

{$R *.res}

exports
  IdentifyPlugIn,
  RegisterCallback,
  ConfigurePlugIn,
  CreateMenuItem,
  OnActivate,
  AddQuotes,
  RemoveQuotes,
  ToggleQuotes;

begin
  // DLL入口点
  DLL_PROCESS_ATTACH:
  begin
    // 初始化插件
  end;

  DLL_PROCESS_DETACH:
  begin
    // 清理资源
    FinalizePlugin;
  end;
end.
