unit QuoteUtils;

interface

uses
  SysUtils, Classes;

// 公共函数
function AddQuotesToText(const Text: string): string;
function RemoveQuotesFromText(const Text: string): string;
function HasQuotes(const Text: string): Boolean;

implementation

// 分割字符串（支持空格、逗号、换行符、制表符）
function SplitText(const Text: string): TStringList;
var
  I: Integer;
  CurrentToken: string;
  Ch: Char;
begin
  Result := TStringList.Create;
  CurrentToken := '';

  for I := 1 to Length(Text) do
  begin
    Ch := Text[I];

    case Ch of
      ' ', ',', #9, #10, #13: // 空格、逗号、制表符、换行符
      begin
        if CurrentToken <> '' then
        begin
          Result.Add(Trim(CurrentToken));
          CurrentToken := '';
        end;
      end;
    else
      CurrentToken := CurrentToken + Ch;
    end;
  end;

  // 添加最后一个token
  if CurrentToken <> '' then
    Result.Add(Trim(CurrentToken));
end;

// 添加引号
function AddQuotesToText(const Text: string): string;
var
  Tokens: TStringList;
  I: Integer;
begin
  Result := '';

  // 如果文本已经包含引号，先去掉
  if HasQuotes(Text) then
  begin
    Result := RemoveQuotesFromText(Text);
    Exit;
  end;

  Tokens := SplitText(Text);
  try
    for I := 0 to Tokens.Count - 1 do
    begin
      if I > 0 then
        Result := Result + ',';
      Result := Result + '''' + Tokens[I] + '''';
    end;
  finally
    Tokens.Free;
  end;
end;

// 去掉引号
function RemoveQuotesFromText(const Text: string): string;
var
  I: Integer;
  InQuote: Boolean;
  Ch: Char;
  CurrentToken: string;
  Tokens: TStringList;
begin
  Result := '';
  Tokens := TStringList.Create;
  try
    InQuote := False;
    CurrentToken := '';

    for I := 1 to Length(Text) do
    begin
      Ch := Text[I];

      case Ch of
        '''':
        begin
          if InQuote then
          begin
            // 结束引号
            if CurrentToken <> '' then
            begin
              Tokens.Add(CurrentToken);
              CurrentToken := '';
            end;
            InQuote := False;
          end
          else
          begin
            // 开始引号
            InQuote := True;
            CurrentToken := '';
          end;
        end;
        ',':
        begin
          if InQuote then
            CurrentToken := CurrentToken + Ch
          else
          begin
            // 分隔符
          end;
        end;
      else
        if InQuote then
          CurrentToken := CurrentToken + Ch
        else if Ch <> ' ' then
          CurrentToken := CurrentToken + Ch;
      end;
    end;

    // 添加最后一个token
    if CurrentToken <> '' then
      Tokens.Add(CurrentToken);

    // 组合结果
    for I := 0 to Tokens.Count - 1 do
    begin
      if I > 0 then
        Result := Result + ',';
      Result := Result + Tokens[I];
    end;
  finally
    Tokens.Free;
  end;
end;

// 检查是否包含引号
function HasQuotes(const Text: string): Boolean;
var
  I: Integer;
  InQuote: Boolean;
  Ch: Char;
begin
  Result := False;
  InQuote := False;

  for I := 1 to Length(Text) do
  begin
    Ch := Text[I];
    if Ch = '''' then
    begin
      if InQuote then
      begin
        Result := True;
        Exit;
      end
      else
        InQuote := True;
    end;
  end;
end;

end.
