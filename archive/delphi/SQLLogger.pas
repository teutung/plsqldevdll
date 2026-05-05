unit SQLLogger;

interface

uses
  Windows, SysUtils, Classes, HTMLGenerator;

type
  TSQLRecord = record
    Timestamp: TDateTime;
    SQLText: string;
    Duration: Integer; // 毫秒
    Status: string;
  end;

var
  SQLHistoryFile: string;
  IsInitialized: Boolean;

// 初始化和清理
procedure Initialize(const PluginDir: string);
procedure Finalize;

// 记录SQL
procedure LogSQL(const SQLText: string; Duration: Integer = 0; Status: string = '成功');

// 回调处理
procedure OnSQLExecute(const SQLText: string; Success: Boolean);

implementation

// 初始化
procedure Initialize(const PluginDir: string);
begin
  if PluginDir <> '' then
    SQLHistoryFile := IncludeTrailingPathDelimiter(PluginDir) + 'SQL Historys.html'
  else
    SQLHistoryFile := ExtractFilePath(ParamStr(0)) + 'SQL Historys.html';

  IsInitialized := True;

  // 如果文件不存在，创建HTML头部
  if not FileExists(SQLHistoryFile) then
    HTMLGenerator.CreateHTMLFile(SQLHistoryFile);
end;

// 清理
procedure Finalize;
begin
  IsInitialized := False;
end;

// 记录SQL到文件
procedure LogSQL(const SQLText: string; Duration: Integer; Status: string);
var
  Record_: TSQLRecord;
begin
  if not IsInitialized then
    Exit;

  Record_.Timestamp := Now;
  Record_.SQLText := SQLText;
  Record_.Duration := Duration;
  Record_.Status := Status;

  HTMLGenerator.AppendSQLRecord(SQLHistoryFile, Record_);
end;

// SQL执行回调处理
procedure OnSQLExecute(const SQLText: string; Success: Boolean);
var
  Status: string;
begin
  if Success then
    Status := '成功'
  else
    Status := '失败';

  LogSQL(SQLText, 0, Status);
end;

end.
