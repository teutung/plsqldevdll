unit PluginMain;

interface

uses
  Windows, SysUtils, Classes;

type
  // 回调函数类型定义
  TCallback = function(ID: Integer; Param1, Param2, Param3: Integer): Integer; stdcall;

  // 回调ID常量
const
  // 编辑器相关回调
  cbEditor_GetSelText     = 1;   // 获取选中文本
  cbEditor_SetSelText     = 2;   // 设置选中文本
  cbEditor_GetText        = 3;   // 获取编辑器全文
  cbEditor_SetText        = 4;   // 设置编辑器全文
  cbEditor_GetCursorPos   = 5;   // 获取光标位置
  cbEditor_SetCursorPos   = 6;   // 设置光标位置
  cbEditor_GetLineCount   = 7;   // 获取行数
  cbEditor_GetLine        = 8;   // 获取指定行文本

  // SQL执行相关回调
  cbSQL_Execute           = 20;  // SQL执行后触发
  cbSQL_GetLastSQL        = 21;  // 获取最后执行的SQL
  cbSQL_GetConnectStatus  = 22;  // 获取连接状态

  // 插件菜单相关
  cbMenu_AddItem          = 30;  // 添加菜单项
  cbMenu_AddSeparator     = 31;  // 添加分隔符

  // 系统相关
  cbSys_GetPlugInDir      = 40;  // 获取插件目录
  cbSys_GetVersion        = 41;  // 获取PL/SQL Developer版本

var
  PluginID: Integer;
  CallBack: TCallback;

// 导出函数声明
function IdentifyPlugIn(ID: Integer; ExeVersion: LongInt): PChar; stdcall;
procedure RegisterCallback(ID: Integer; ACallback: TCallback); stdcall;
function ConfigurePlugIn: Integer; stdcall;
function CreateMenuItem(Index: Integer): PChar; stdcall;
procedure OnActivate(Index: Integer); stdcall;

// 功能函数声明
procedure AddQuotes; stdcall;
procedure RemoveQuotes; stdcall;
procedure ToggleQuotes; stdcall;

// 辅助函数
procedure InitializePlugin;
procedure FinalizePlugin;
function GetSelectedText: string;
procedure SetSelectedText(const Text: string);
function GetPluginDirectory: string;

implementation

uses
  QuoteUtils, SQLLogger;

// 插件标识
function IdentifyPlugIn(ID: Integer; ExeVersion: LongInt): PChar; stdcall;
begin
  PluginID := ID;
  Result := 'DevHelper - PL/SQL Developer助手插件';
end;

// 注册回调函数
procedure RegisterCallback(ID: Integer; ACallback: TCallback); stdcall;
begin
  CallBack := ACallback;
  InitializePlugin;
end;

// 配置对话框
function ConfigurePlugIn: Integer; stdcall;
begin
  // TODO: 可以添加配置对话框
  MessageBox(0, 'DevHelper插件 v1.0' + #13#10 +
    '功能：字符串引号处理、SQL历史记录' + #13#10 +
    '作者：DevHelper', '关于', MB_OK or MB_ICONINFORMATION);
  Result := 1;
end;

// 创建菜单项
function CreateMenuItem(Index: Integer): PChar; stdcall;
begin
  case Index of
    0: Result := '添加引号(&A)';
    1: Result := '去掉引号(&R)';
    2: Result := '切换引号(&T)';
    3: Result := nil; // 分隔符
  else
    Result := nil;
  end;
end;

// 菜单项激活处理
procedure OnActivate(Index: Integer); stdcall;
begin
  case Index of
    0: AddQuotes;
    1: RemoveQuotes;
    2: ToggleQuotes;
  end;
end;

// 添加引号
procedure AddQuotes; stdcall;
var
  SelectedText, ResultText: string;
begin
  SelectedText := GetSelectedText;
  if SelectedText <> '' then
  begin
    ResultText := QuoteUtils.AddQuotesToText(SelectedText);
    SetSelectedText(ResultText);
  end;
end;

// 去掉引号
procedure RemoveQuotes; stdcall;
var
  SelectedText, ResultText: string;
begin
  SelectedText := GetSelectedText;
  if SelectedText <> '' then
  begin
    ResultText := QuoteUtils.RemoveQuotesFromText(SelectedText);
    SetSelectedText(ResultText);
  end;
end;

// 切换引号
procedure ToggleQuotes; stdcall;
var
  SelectedText, ResultText: string;
begin
  SelectedText := GetSelectedText;
  if SelectedText <> '' then
  begin
    if QuoteUtils.HasQuotes(SelectedText) then
      ResultText := QuoteUtils.RemoveQuotesFromText(SelectedText)
    else
      ResultText := QuoteUtils.AddQuotesToText(SelectedText);
    SetSelectedText(ResultText);
  end;
end;

// 初始化插件
procedure InitializePlugin;
begin
  // 初始化SQL记录器
  SQLLogger.Initialize(GetPluginDirectory);
end;

// 清理插件
procedure FinalizePlugin;
begin
  SQLLogger.Finalize;
end;

// 获取选中文本
function GetSelectedText: string;
var
  Buffer: array[0..4095] of Char;
  Len: Integer;
begin
  Result := '';
  if Assigned(CallBack) then
  begin
    FillChar(Buffer, SizeOf(Buffer), 0);
    Len := CallBack(cbEditor_GetSelText, Integer(@Buffer), SizeOf(Buffer) - 1, 0);
    if Len > 0 then
      Result := string(Buffer);
  end;
end;

// 设置选中文本
procedure SetSelectedText(const Text: string);
begin
  if Assigned(CallBack) then
    CallBack(cbEditor_SetSelText, Integer(PChar(Text)), Length(Text), 0);
end;

// 获取插件目录
function GetPluginDirectory: string;
var
  Buffer: array[0..MAX_PATH - 1] of Char;
  Len: Integer;
begin
  Result := '';
  if Assigned(CallBack) then
  begin
    FillChar(Buffer, SizeOf(Buffer), 0);
    Len := CallBack(cbSys_GetPlugInDir, Integer(@Buffer), SizeOf(Buffer) - 1, 0);
    if Len > 0 then
      Result := string(Buffer);
  end;
end;

end.
