/*
 * DevHelper.c - PL/SQL Developer Helper Plugin
 * Features:
 * 1. Add single quotes on selected text
 * 2. Auto-log executed SQL to HTML file (via AfterExecuteWindow)
 */

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <shellapi.h>

/* ==================== Constants ==================== */

#define PLUGIN_DESC "DevHelper"
#define PLUGIN_VERSION "1.0"
#define MAX_BUFFER_SIZE 4096
#define MAX_PATH_LEN 1024

/* Window types for BeforeExecuteWindow/AfterExecuteWindow */
#define WINDOW_SQL    1
#define WINDOW_TEST   2

/* AfterExecuteWindow result codes */
#define RESULT_ERROR      0
#define RESULT_CONTINUE   1
#define RESULT_SUCCESS    2

/* ==================== Global Variables ==================== */

static HINSTANCE g_hInstance = NULL;
static int g_PlugInID = 0;
static char g_HistoryFile[MAX_PATH_LEN] = {0};
static char* g_BeforeSQLText = NULL;
static DWORD g_StartTime = 0;

/* PL/SQL Developer callback function pointers */
static void   (*funcptr_IDE_GetConnectionInfo)(char **Username, char **Password, char **Database) = NULL;
static int    (*funcptr_IDE_GetWindowType)() = NULL;
static char*  (*funcptr_IDE_GetText)() = NULL;
static char*  (*funcptr_IDE_GetSelectedText)() = NULL;
static int    (*funcptr_IDE_GetCursorX)() = NULL;
static int    (*funcptr_IDE_GetCursorY)() = NULL;
static int    (*funcptr_IDE_ResultGridRowCount)() = NULL;
static int    (*funcptr_SQL_Execute)(char *SQL) = NULL;
static void   (*funcptr_SQL_SetVariable)(char *Name, char *Value) = NULL;
static char*  (*funcptr_SQL_GetVariable)(char *Name) = NULL;
static void   (*funcptr_SQL_ClearVariables)() = NULL;

/* Cursor position captured before execution */
static int g_CursorX = 0;
static int g_CursorY = 0;

/* ==================== Callback Registration ==================== */

__declspec(dllexport) void __stdcall RegisterCallback(int Index, void *Addr)
{
    switch (Index)
    {
        case 12: /* IDE_GetConnectionInfo */
            funcptr_IDE_GetConnectionInfo = (void(*)(char**,char**,char**))Addr;
            break;
        case 14: /* IDE_GetWindowType */
            funcptr_IDE_GetWindowType = (int(*)())Addr;
            break;
        case 30: /* IDE_GetText */
            funcptr_IDE_GetText = (char*(*)())Addr;
            break;
        case 31: /* IDE_GetSelectedText */
            funcptr_IDE_GetSelectedText = (char*(*)())Addr;
            break;
        case 141: /* IDE_GetCursorX */
            funcptr_IDE_GetCursorX = (int(*)())Addr;
            break;
        case 142: /* IDE_GetCursorY */
            funcptr_IDE_GetCursorY = (int(*)())Addr;
            break;
        case 40: /* SQL_Execute */
            funcptr_SQL_Execute = (int(*)(char*))Addr;
            break;
        case 54: /* SQL_SetVariable */
            funcptr_SQL_SetVariable = (void(*)(char*,char*))Addr;
            break;
        case 55: /* SQL_GetVariable */
            funcptr_SQL_GetVariable = (char*(*)(char*))Addr;
            break;
        case 56: /* SQL_ClearVariables */
            funcptr_SQL_ClearVariables = (void(*)())Addr;
            break;
        case 190: /* IDE_ResultGridRowCount */
            funcptr_IDE_ResultGridRowCount = (int(*)())Addr;
            break;
    }
}

/* ==================== Helper Functions ==================== */

static void GetTimestamp(char* buffer, int size)
{
    time_t now;
    struct tm* tm_info;
    time(&now);
    tm_info = localtime(&now);
    strftime(buffer, size, "%Y-%m-%d %H:%M:%S", tm_info);
}

static void GetFileTimestamp(char* buffer, int size)
{
    time_t now;
    struct tm* tm_info;
    time(&now);
    tm_info = localtime(&now);
    strftime(buffer, size, "%Y%m%d%H%M%S", tm_info);
}

/* Trim leading and trailing whitespace in-place */
static void TrimSQLText(char* text)
{
    char* start = text;
    char* end;

    while (*start == ' ' || *start == '\t' || *start == '\n' || *start == '\r') start++;
    if (start != text) memmove(text, start, strlen(start) + 1);

    end = text + strlen(text) - 1;
    while (end >= text && (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r' || *end == ';')) end--;
    *(end + 1) = '\0';
}

static void GetDataSource(char* buffer, int bufferSize)
{
    char *username = NULL, *password = NULL, *database = NULL;

    if (funcptr_IDE_GetConnectionInfo) {
        funcptr_IDE_GetConnectionInfo(&username, &password, &database);
    }

    if (username && database) {
        snprintf(buffer, bufferSize, "%s@%s", username, database);
    } else {
        strcpy(buffer, "N/A");
    }
}

static void EscapeHTML(const char* input, char* output, int outputSize)
{
    int i, j;
    int len = strlen(input);
    j = 0;

    for (i = 0; i < len && j < outputSize - 6; i++) {
        switch (input[i]) {
            case '&': strcpy(output+j, "&amp;"); j+=5; break;
            case '<': strcpy(output+j, "&lt;"); j+=4; break;
            case '>': strcpy(output+j, "&gt;"); j+=4; break;
            case '"': strcpy(output+j, "&quot;"); j+=6; break;
            case '\'': strcpy(output+j, "&#39;"); j+=5; break;
            case '\n': strcpy(output+j, "<br>"); j+=4; break;
            case '\r': break; /* skip, paired with \n which becomes <br> */
            default: output[j++] = input[i]; break;
        }
    }
    output[j] = '\0';
}

static const char* GetSQLType(const char* sql)
{
    if (!sql || strlen(sql) < 4) return "OTHER";

    while (*sql == ' ' || *sql == '\t' || *sql == '\n' || *sql == '\r') sql++;

    if (strnicmp(sql, "SELECT", 6) == 0) return "DQL";
    if (strnicmp(sql, "INSERT", 6) == 0) return "DML";
    if (strnicmp(sql, "UPDATE", 6) == 0) return "DML";
    if (strnicmp(sql, "DELETE", 6) == 0) return "DML";
    if (strnicmp(sql, "MERGE", 5) == 0) return "DML";
    if (strnicmp(sql, "CREATE", 6) == 0) return "DDL";
    if (strnicmp(sql, "ALTER", 5) == 0) return "DDL";
    if (strnicmp(sql, "DROP", 4) == 0) return "DDL";
    if (strnicmp(sql, "TRUNCATE", 8) == 0) return "DDL";
    if (strnicmp(sql, "GRANT", 5) == 0) return "DCL";
    if (strnicmp(sql, "REVOKE", 6) == 0) return "DCL";
    if (strnicmp(sql, "COMMIT", 6) == 0) return "TCL";
    if (strnicmp(sql, "ROLLBACK", 8) == 0) return "TCL";
    if (strnicmp(sql, "EXEC", 4) == 0) return "PL/SQL";
    if (strnicmp(sql, "BEGIN", 5) == 0) return "PL/SQL";
    if (strnicmp(sql, "DECLARE", 7) == 0) return "PL/SQL";

    return "OTHER";
}

/* Extract SQL statement at cursor position from full editor text */
static void ExtractSQLAtCursor(const char* fullText, int cursorY, int cursorX,
                                char* output, int outputSize)
{
    int len = strlen(fullText);
    int pos = 0, currentLine = 1;
    BOOL inSingleQuote = FALSE;

    /* Walk to the cursor line (cursorY is 1-based) */
    while (pos < len && currentLine < cursorY) {
        if (fullText[pos] == '\n') currentLine++;
        pos++;
    }
    /* pos is now at start of cursor line; add cursorX-1 for column */
    {
        int col = 1;
        while (pos < len && col < cursorX && fullText[pos] != '\n') {
            pos++;
            col++;
        }
    }

    /* Walk backwards from cursor to find statement start (after ';' or start of text) */
    {
        int scan = pos;
        if (scan >= len) scan = len - 1;
        inSingleQuote = FALSE;

        while (scan >= 0) {
            char c = fullText[scan];
            if (c == '\'') inSingleQuote = !inSingleQuote;
            if (c == ';' && !inSingleQuote) {
                scan++;
                break;
            }
            scan--;
        }
        if (scan < 0) scan = 0;
        pos = scan;
    }

    /* Walk forward from cursor to find statement end (next ';' or end of text) */
    {
        int scan = pos;
        inSingleQuote = FALSE;
        while (scan < len) {
            char c = fullText[scan];
            if (c == '\'') inSingleQuote = !inSingleQuote;
            if (c == ';' && !inSingleQuote) {
                scan++;
                break;
            }
            scan++;
        }
        if (scan > len) scan = len;

        /* Copy the extracted statement */
        {
            int size = scan - pos;
            if (size >= outputSize) size = outputSize - 1;
            strncpy(output, fullText + pos, size);
            output[size] = '\0';

            /* Trim leading/trailing whitespace */
            {
                char* start = output;
                char* end = output + strlen(output) - 1;
                while (*start == ' ' || *start == '\t' || *start == '\n' || *start == '\r') start++;
                while (end > start && (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r' || *end == ';')) end--;
                if (start != output || end != output + strlen(output) - 1) {
                    memmove(output, start, end - start + 1);
                    output[end - start + 1] = '\0';
                }
            }
        }
    }
}

/* ==================== Feature 1: Quote Processing ==================== */

static void AddQuotesPerLine(const char* input, char* output, int outputSize)
{
    int i, j;
    int len = strlen(input);
    BOOL isFirst = TRUE;
    BOOL inToken = FALSE;
    char token[MAX_BUFFER_SIZE];
    int tokenIdx = 0;

    j = 0;
    output[0] = '\0';

    /* If input already has quotes, strip them first then re-add */
    {
        BOOL hasQ = FALSE;
        for (i = 0; i < len; i++) {
            if (input[i] == '\'') { hasQ = TRUE; break; }
        }
        if (hasQ) {
            char stripped[MAX_BUFFER_SIZE];
            int si = 0;
            for (i = 0; i < len && si < MAX_BUFFER_SIZE - 1; i++) {
                char ch = input[i];
                if (ch != '\'' && ch != ',') {
                    stripped[si++] = ch;
                }
            }
            stripped[si] = '\0';
            AddQuotesPerLine(stripped, output, outputSize);
            return;
        }
    }

    for (i = 0; i <= len && j < outputSize - 5; i++) {
        char ch = (i < len) ? input[i] : '\n';

        if (ch == '\n' || ch == '\r' || ch == '\0') {
            if (inToken && tokenIdx > 0) {
                token[tokenIdx] = '\0';
                if (!isFirst) { if (j < outputSize - 1) output[j++] = ','; }
                if (j < outputSize - 1) output[j++] = '\'';
                strncpy(output + j, token, outputSize - j - 2);
                j += strlen(token);
                if (j < outputSize - 1) output[j++] = '\'';
                isFirst = FALSE;
                tokenIdx = 0;
                inToken = FALSE;
            }
        } else if (ch == ' ' || ch == '\t' || ch == ',') {
            if (inToken) {
                token[tokenIdx] = '\0';
                if (!isFirst) { if (j < outputSize - 1) output[j++] = ','; }
                if (j < outputSize - 1) output[j++] = '\'';
                strncpy(output + j, token, outputSize - j - 2);
                j += strlen(token);
                if (j < outputSize - 1) output[j++] = '\'';
                isFirst = FALSE;
                tokenIdx = 0;
                inToken = FALSE;
            }
        } else {
            if (tokenIdx < MAX_BUFFER_SIZE - 1) {
                token[tokenIdx++] = ch;
                inToken = TRUE;
            }
        }
    }

    output[j] = '\0';
}

static void ReplaceSelectedText(const char* text)
{
    if (OpenClipboard(NULL)) {
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, strlen(text) + 1);
        if (hMem) {
            char* pMem = (char*)GlobalLock(hMem);
            strcpy(pMem, text);
            GlobalUnlock(hMem);
            EmptyClipboard();
            SetClipboardData(CF_TEXT, hMem);
        }
        CloseClipboard();
        keybd_event(VK_CONTROL, 0, 0, 0);
        keybd_event('V', 0, 0, 0);
        keybd_event('V', 0, KEYEVENTF_KEYUP, 0);
        keybd_event(VK_CONTROL, 0, KEYEVENTF_KEYUP, 0);
    }
}

/* ==================== Feature 2: SQL History Logging ==================== */

static void AppendSQLRecord(const char* filename, const char* sqlText, const char* dataSource,
                             int duration, int rows)
{
    FILE* fp;
    char timestamp[64];
    const char* sqlType;
    char durationStr[32];
    char rowsStr[32];
    int sqlLen, escapedSize, newRowSize;
    char* escapedSQL;
    char* newRow;

    /* Ensure file exists */
    fp = fopen(filename, "a");
    if (!fp) return;
    fclose(fp);

    GetTimestamp(timestamp, sizeof(timestamp));

    if (duration >= 0)
        sprintf(durationStr, "%d", duration);
    else
        strcpy(durationStr, "-");

    if (rows >= 0)
        sprintf(rowsStr, "%d", rows);
    else
        strcpy(rowsStr, "-");

    sqlLen = strlen(sqlText);
    escapedSize = sqlLen * 6 + 1;
    escapedSQL = (char*)malloc(escapedSize);
    if (!escapedSQL) return;

    EscapeHTML(sqlText, escapedSQL, escapedSize);
    sqlType = GetSQLType(sqlText);

    /* Build the new row */
    newRowSize = strlen(escapedSQL) + 512;
    newRow = (char*)malloc(newRowSize);
    if (!newRow) { free(escapedSQL); return; }

    sprintf(newRow,
        "<tr>"
        "<td class=\"nowrap\">%s</td>"
        "<td class=\"max-col\">%s</td>"
        "<td class=\"nowrap\">%s</td>"
        "<td class=\"sql-text\">%s</td>"
        "<td class=\"nowrap\">%s</td>"
        "<td class=\"nowrap\">%s</td>"
        "</tr>\n",
        timestamp, dataSource, sqlType, escapedSQL, durationStr, rowsStr);

    free(escapedSQL);

    /* Append row to txt file */
    fp = fopen(filename, "ab");
    if (fp) {
        fprintf(fp, "%s", newRow);
        fclose(fp);
    }

    free(newRow);
}

static void LogSQL(const char* sqlText, int duration, int rows)
{
    char dataSource[256];
    GetDataSource(dataSource, sizeof(dataSource));

    if (g_HistoryFile[0] != '\0') {
        AppendSQLRecord(g_HistoryFile, sqlText, dataSource, duration, rows);
    }
}

static void OpenHistoryInBrowser(const char* txtFile)
{
    char htmlFile[MAX_PATH_LEN];
    char fileStamp[32];
    char* lastDot;
    FILE *fpIn, *fpOut;
    long fileSize;
    char* fileContent;

    /* Read all rows from txt file */
    fpIn = fopen(txtFile, "rb");
    if (!fpIn) return;

    fseek(fpIn, 0, SEEK_END);
    fileSize = ftell(fpIn);
    fseek(fpIn, 0, SEEK_SET);

    if (fileSize <= 0) {
        fclose(fpIn);
        return;
    }

    fileContent = (char*)malloc(fileSize + 1);
    if (!fileContent) { fclose(fpIn); return; }

    fread(fileContent, 1, fileSize, fpIn);
    fileContent[fileSize] = '\0';
    fclose(fpIn);

    /* Generate timestamped html filename */
    GetFileTimestamp(fileStamp, sizeof(fileStamp));
    strcpy(htmlFile, txtFile);
    lastDot = strrchr(htmlFile, '.');
    if (lastDot) {
        sprintf(lastDot, "%s.html", fileStamp);
    } else {
        strcat(htmlFile, fileStamp);
        strcat(htmlFile, ".html");
    }

    /* Write complete html file */
    fpOut = fopen(htmlFile, "wb");
    if (!fpOut) { free(fileContent); return; }

    fprintf(fpOut, "<html>\n<head>\n");
    fprintf(fpOut, "<meta charset=\"UTF-8\">\n");
    fprintf(fpOut, "<style>\n");
    fprintf(fpOut, "  table { border-collapse: collapse; width: 100%%; font-family: monospace; font-size: 12px; }\n");
    fprintf(fpOut, "  th, td { border: 1px solid #ccc; padding: 4px 8px; text-align: left; vertical-align: top; }\n");
    fprintf(fpOut, "  th { background: #f0f0f0; position: sticky; top: 0; white-space: nowrap; }\n");
    fprintf(fpOut, "  tr:nth-child(even) { background: #fafafa; }\n");
    fprintf(fpOut, "  td.sql-text { white-space: pre-wrap; word-break: break-all; max-width: 600px; }\n");
    fprintf(fpOut, "  td.nowrap { white-space: nowrap; }\n");
    fprintf(fpOut, "  td.max-col { white-space: nowrap; max-width: 180px; overflow: hidden; text-overflow: ellipsis; }\n");
    fprintf(fpOut, "</style>\n");
    fprintf(fpOut, "</head>\n<body>\n");
    fprintf(fpOut, "<table>\n");
    fprintf(fpOut, "<tr><th>Time</th><th>Datasources</th><th>Category</th><th>SQL Text</th><th>Duration (ms)</th><th>Rows</th></tr>\n");
    fprintf(fpOut, "%s", fileContent);
    fprintf(fpOut, "</html>\n");

    fclose(fpOut);
    free(fileContent);

    /* Open in default browser */
    ShellExecuteA(NULL, "open", htmlFile, NULL, NULL, SW_SHOWNORMAL);
}

/* ==================== Exported Functions ==================== */

__declspec(dllexport) char* __stdcall IdentifyPlugIn(int ID)
{
    g_PlugInID = ID;
    return PLUGIN_DESC;
}

__declspec(dllexport) void __stdcall OnCreate()
{
    char dllPath[MAX_PATH_LEN];
    char* lastSlash;
    FILE* testFp;

    /* Get DLL's own directory for history file */
    GetModuleFileName(g_hInstance, dllPath, sizeof(dllPath));
    lastSlash = strrchr(dllPath, '\\');
    if (lastSlash) *lastSlash = '\0';

    sprintf(g_HistoryFile, "%s\\SQL Historys.txt", dllPath);

    /* Test if we can write to the target directory */
    testFp = fopen(g_HistoryFile, "a");
    if (testFp) {
        fclose(testFp);
    } else {
        /* Fallback to user's temp directory */
        char tempPath[MAX_PATH_LEN];
        if (GetTempPath(MAX_PATH_LEN, tempPath)) {
            sprintf(g_HistoryFile, "%sSQL Historys.txt", tempPath);
        }
    }
}

__declspec(dllexport) void __stdcall OnDestroy()
{
    /* Free any captured SQL text */
    if (g_BeforeSQLText) {
        free(g_BeforeSQLText);
        g_BeforeSQLText = NULL;
    }
}

__declspec(dllexport) void __stdcall OnActivate()
{
}

__declspec(dllexport) char* __stdcall CreateMenuItem(int Index)
{
    switch (Index) {
        case 1: return "Tools / &DevHelper / 添加引号";
        case 2: return "Tools / &DevHelper / SQLHis文件";
    }
    return "";
}

__declspec(dllexport) void __stdcall OnMenuClick(int Index)
{
    char* selectedText = NULL;
    char result[MAX_BUFFER_SIZE];

    switch (Index) {
        case 1: /* 添加引号 */
            selectedText = funcptr_IDE_GetSelectedText ? funcptr_IDE_GetSelectedText() : NULL;
            if (selectedText && strlen(selectedText) > 0) {
                AddQuotesPerLine(selectedText, result, sizeof(result));
                if (strlen(result) > 0) {
                    char wrapped[MAX_BUFFER_SIZE];
                    sprintf(wrapped, "IN (%s)", result);
                    ReplaceSelectedText(wrapped);
                } else {
                    ReplaceSelectedText(result);
                }
            }
            break;

        case 2: /* SQLHis文件 */
            if (g_HistoryFile[0] != '\0') {
                OpenHistoryInBrowser(g_HistoryFile);
            }
            break;
    }
}

__declspec(dllexport) void __stdcall Configure()
{
    char msg[1024];
    sprintf(msg, "DevHelper Plugin v%s\n\n"
                  "Features:\n"
                  "1. Add single quotes to selected text\n"
                  "2. Auto-log executed SQL to SQL Historys.txt\n\n"
                  "History file:\n%s",
                  PLUGIN_VERSION, g_HistoryFile);
    MessageBox(NULL, msg, "About DevHelper", MB_OK | MB_ICONINFORMATION);
}

/* ==================== Execute Window Hooks (v714+) ==================== */

__declspec(dllexport) BOOL __stdcall BeforeExecuteWindow(int WindowType)
{
    char* text = NULL;

    /* Free any previously captured text */
    if (g_BeforeSQLText) {
        free(g_BeforeSQLText);
        g_BeforeSQLText = NULL;
    }
    g_CursorX = 0;
    g_CursorY = 0;

    /* Record start time for duration calculation */
    g_StartTime = GetTickCount();

    if (!funcptr_IDE_GetText) return TRUE;

    /* First try: if user selected specific text, that's what will execute */
    if (funcptr_IDE_GetSelectedText) {
        char* sel = funcptr_IDE_GetSelectedText();
        if (sel && strlen(sel) > 0) {
            g_BeforeSQLText = (char*)malloc(strlen(sel) + 1);
            if (g_BeforeSQLText) strcpy(g_BeforeSQLText, sel);
            return TRUE;
        }
    }

    /* No selection: capture full text and cursor position to extract statement later */
    text = funcptr_IDE_GetText();
    if (text && strlen(text) > 0) {
        g_BeforeSQLText = (char*)malloc(strlen(text) + 1);
        if (g_BeforeSQLText) {
            strcpy(g_BeforeSQLText, text);
            if (funcptr_IDE_GetCursorX) g_CursorX = funcptr_IDE_GetCursorX();
            if (funcptr_IDE_GetCursorY) g_CursorY = funcptr_IDE_GetCursorY();
        }
    }

    return TRUE;
}

__declspec(dllexport) void __stdcall AfterExecuteWindow(int WindowType, int Result)
{
    char extracted[MAX_BUFFER_SIZE];
    char* sqlText = NULL;

    /* Get the executed SQL text and trim whitespace */
    if (g_BeforeSQLText && g_CursorY > 0 && g_CursorX > 0) {
        ExtractSQLAtCursor(g_BeforeSQLText, g_CursorY, g_CursorX,
                           extracted, sizeof(extracted));
    } else if (g_BeforeSQLText) {
        strncpy(extracted, g_BeforeSQLText, sizeof(extracted) - 1);
        extracted[sizeof(extracted) - 1] = '\0';
    } else if (funcptr_IDE_GetText) {
        char* t = funcptr_IDE_GetText();
        if (t && strlen(t) > 0) {
            strncpy(extracted, t, sizeof(extracted) - 1);
            extracted[sizeof(extracted) - 1] = '\0';
        }
    }
    TrimSQLText(extracted);
    if (strlen(extracted) > 0) sqlText = extracted;

    /* Log successful SQL execution */
    if (sqlText && strlen(sqlText) > 0
        && (WindowType == WINDOW_SQL || WindowType == WINDOW_TEST)
        && (Result == RESULT_SUCCESS || Result == RESULT_CONTINUE))
    {
        int duration = (int)(GetTickCount() - g_StartTime);
        int rows = -1;
        const char* sqlType = GetSQLType(sqlText);

        if (strcmp(sqlType, "DQL") == 0 && funcptr_IDE_ResultGridRowCount) {
            rows = funcptr_IDE_ResultGridRowCount();
        } else if (strcmp(sqlType, "DML") == 0
                   && funcptr_SQL_Execute
                   && funcptr_SQL_SetVariable
                   && funcptr_SQL_GetVariable
                   && funcptr_SQL_ClearVariables)
        {
            /* Use SQL%ROWCOUNT in the current session to get affected rows */
            char* rowCountStr;
            funcptr_SQL_ClearVariables();
            funcptr_SQL_SetVariable("rows", "");
            if (funcptr_SQL_Execute("BEGIN :rows := SQL%ROWCOUNT; END;") == 0) {
                rowCountStr = funcptr_SQL_GetVariable("rows");
                if (rowCountStr && strlen(rowCountStr) > 0) {
                    rows = atoi(rowCountStr);
                }
            }
            funcptr_SQL_ClearVariables();
        }
        LogSQL(sqlText, duration, rows);
    }

    /* Cleanup */
    if (g_BeforeSQLText) {
        free(g_BeforeSQLText);
        g_BeforeSQLText = NULL;
    }
    g_CursorX = 0;
    g_CursorY = 0;
    g_StartTime = 0;
}

/* ==================== Connection Change Handler ==================== */

__declspec(dllexport) void __stdcall OnConnectionChange()
{
    /* Required by PL/SQL Developer to enable execution event hooks */
}

/* ==================== DLL Entry ==================== */

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    switch (fdwReason) {
        case DLL_PROCESS_ATTACH:
            g_hInstance = hinstDLL;
            break;
    }
    return TRUE;
}
