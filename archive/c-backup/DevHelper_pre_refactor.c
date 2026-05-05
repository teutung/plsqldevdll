/*
 * DevHelper.c - PL/SQL Developer Helper Plugin
 * Features:
 * 1. Add/Remove/Toggle single quotes on selected text
 * 2. Auto-log executed SQL to HTML file
 */

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ==================== Constants ==================== */

#define PLUGIN_DESC "DevHelper"
#define PLUGIN_VERSION "1.0"
#define MAX_BUFFER_SIZE 4096
#define MAX_PATH_LEN 1024
#define TIMER_ID 1001
#define TIMER_INTERVAL 1000

/* ==================== Global Variables ==================== */

static HINSTANCE g_hInstance = NULL;
static int g_PlugInID = 0;
static char g_HistoryFile[MAX_PATH_LEN] = {0};
static UINT_PTR g_TimerId = 0;

/* PL/SQL Developer callback function pointers */
static char* (*funcptr_SYS_RootDir)() = NULL;
static char* (*funcptr_IDE_GetSelectedText)() = NULL;
static BOOL  (*funcptr_IDE_SetText)(char *Text) = NULL;
static int   (*funcptr_IDE_GetEditorHandle)() = NULL;
static void  (*funcptr_IDE_GetConnectionInfo)(char **Username, char **Password, char **Database) = NULL;
static char* (*funcptr_IDE_GetText)() = NULL;
static int   (*funcptr_IDE_GetWindowType)() = NULL;
static BOOL  (*funcptr_IDE_WindowIsRunning)() = NULL;
static int   (*funcptr_SQL_Execute)(char *SQL) = NULL;
static int   (*funcptr_SQL_FieldCount)() = NULL;
static BOOL  (*funcptr_SQL_Eof)() = NULL;
static int   (*funcptr_SQL_Next)() = NULL;
static int   (*funcptr_SQL_RowCount)() = NULL;

/* ==================== Callback Registration ==================== */

__declspec(dllexport) void __stdcall RegisterCallback(int Index, void *Addr)
{
    switch (Index)
    {
        case 3:  /* SYS_RootDir */
            funcptr_SYS_RootDir = (char*(*)())Addr;
            break;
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
        case 33: /* IDE_GetEditorHandle */
            funcptr_IDE_GetEditorHandle = (int(*)())Addr;
            break;
        case 34: /* IDE_SetText */
            funcptr_IDE_SetText = (BOOL(*)(char*))Addr;
            break;
        case 40: /* SQL_Execute */
            funcptr_SQL_Execute = (int(*)(char*))Addr;
            break;
        case 41: /* SQL_FieldCount */
            funcptr_SQL_FieldCount = (int(*)())Addr;
            break;
        case 42: /* SQL_Eof */
            funcptr_SQL_Eof = (BOOL(*)())Addr;
            break;
        case 43: /* SQL_Next */
            funcptr_SQL_Next = (int(*)())Addr;
            break;
        case 44: /* SQL_RowCount */
            funcptr_SQL_RowCount = (int(*)())Addr;
            break;
        case 84: /* IDE_WindowIsRunning */
            funcptr_IDE_WindowIsRunning = (BOOL(*)())Addr;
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
            default: output[j++] = input[i]; break;
        }
    }
    output[j] = '\0';
}

/* Detect SQL type */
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

/* ==================== Feature 1: Quote Processing ==================== */

/*
 * Add single quotes and join lines with commas
 * Input:  "1\n2\n3" or "1 2 3" or "1,2,3"
 * Output: "'1','2','3'"
 */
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
            /* Strip existing quotes and commas, then re-process */
            char stripped[MAX_BUFFER_SIZE];
            int si = 0;
            for (i = 0; i < len && si < MAX_BUFFER_SIZE - 1; i++) {
                char ch = input[i];
                if (ch != '\'' && ch != ',') {
                    stripped[si++] = ch;
                }
            }
            stripped[si] = '\0';
            /* Recurse with stripped input */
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

/* Check if text contains single quotes */
static BOOL HasQuotes(const char* text)
{
    int i;
    BOOL inQuote = FALSE;
    for (i = 0; i < (int)strlen(text); i++) {
        if (text[i] == '\'') {
            if (inQuote) return TRUE;
            inQuote = TRUE;
        }
    }
    return FALSE;
}

/* Remove quotes: '1','2','3' -> 1,2,3 */
static void RemoveQuotesFromText(const char* input, char* output, int outputSize)
{
    int i, j;
    int len = strlen(input);
    BOOL inQuote = FALSE;
    BOOL isFirst = TRUE;

    j = 0;
    for (i = 0; i < len && j < outputSize - 1; i++) {
        char ch = input[i];
        if (ch == '\'') {
            inQuote = !inQuote;
        } else if (ch == ',' && !inQuote) {
            if (!isFirst) output[j++] = ',';
            isFirst = FALSE;
        } else if (ch != ' ' || inQuote) {
            if (j < outputSize - 1) output[j++] = ch;
        }
    }
    output[j] = '\0';
}

/* Toggle quotes: auto-detect and switch */
static void ToggleQuotes(const char* input, char* output, int outputSize)
{
    if (HasQuotes(input))
        RemoveQuotesFromText(input, output, outputSize);
    else
        AddQuotesPerLine(input, output, outputSize);
}

/* ==================== Feature 2: SQL History Logging ==================== */

static void CreateHTMLFile(const char* filename)
{
    FILE* fp;

    fp = fopen(filename, "w");
    if (!fp) return;

    fprintf(fp, "<!DOCTYPE html>\n");
    fprintf(fp, "<html lang=\"zh-CN\">\n<head>\n");
    fprintf(fp, "<meta charset=\"UTF-8\">\n");
    fprintf(fp, "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n");
    fprintf(fp, "<title>SQL Execution History</title>\n");
    fprintf(fp, "<style>\n");
    fprintf(fp, "  body { margin: 0; padding: 8px; font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif; }\n");
    fprintf(fp, "  h2 { margin: 0 0 8px 0; font-size: 14px; color: #333; }\n");
    fprintf(fp, "  table { border-collapse: collapse; width: 100%%; font-family: 'Cascadia Code', 'Consolas', 'Courier New', monospace; font-size: 12px; }\n");
    fprintf(fp, "  th, td { border: 1px solid #ccc; padding: 4px 8px; text-align: left; vertical-align: top; }\n");
    fprintf(fp, "  th { background: #f0f0f0; position: sticky; top: 0; white-space: nowrap; }\n");
    fprintf(fp, "  tr:nth-child(even) { background: #fafafa; }\n");
    fprintf(fp, "  td.sql-text { white-space: pre-wrap; word-break: break-all; max-width: 600px; }\n");
    fprintf(fp, "  td.nowrap { white-space: nowrap; }\n");
    fprintf(fp, "  td.max-col { white-space: nowrap; max-width: 180px; overflow: hidden; text-overflow: ellipsis; }\n");
    fprintf(fp, "</style>\n");
    fprintf(fp, "</head>\n<body>\n");
    fprintf(fp, "<h2>SQL Execution History</h2>\n");
    fprintf(fp, "<table>\n");
    fprintf(fp, "<tr><th>Time</th><th>Datasources</th><th>Category</th><th>SQL Text</th><th>Duration (ms)</th><th>Rows</th></tr>\n");
    fprintf(fp, "</table>\n</body>\n</html>\n");

    fclose(fp);
}

static void AppendSQLRecord(const char* filename, const char* sqlText, const char* dataSource, int duration, int affectedRows)
{
    FILE* fp;
    char timestamp[64];
    const char* sqlType;
    char durationStr[32];
    char rowsStr[32];
    int sqlLen, escapedSize, newRowSize;
    char* escapedSQL;
    char* newRow;
    long fileSize;
    char* fileContent;
    char* tableEnd;

    /* Ensure file exists, create if not */
    fp = fopen(filename, "r");
    if (fp) {
        fclose(fp);
    } else {
        CreateHTMLFile(filename);
        fp = fopen(filename, "r");
        if (!fp) {
            MessageBox(NULL, "无法创建历史文件，请检查路径权限", "DevHelper Error", MB_OK | MB_ICONERROR);
            return;
        }
        fclose(fp);
    }

    GetTimestamp(timestamp, sizeof(timestamp));

    /* Dynamically allocate based on SQL text length - no fixed limit */
    sqlLen = strlen(sqlText);
    escapedSize = sqlLen * 6 + 1;
    escapedSQL = (char*)malloc(escapedSize);
    if (!escapedSQL) return;

    EscapeHTML(sqlText, escapedSQL, escapedSize);
    sqlType = GetSQLType(sqlText);

    if (duration >= 0)
        sprintf(durationStr, "%d", duration);
    else
        strcpy(durationStr, "-");

    if (affectedRows >= 0)
        sprintf(rowsStr, "%d", affectedRows);
    else
        strcpy(rowsStr, "-");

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

    /* Read existing file to insert row before closing tags */
    fp = fopen(filename, "rb");
    if (!fp) { free(newRow); return; }

    fseek(fp, 0, SEEK_END);
    fileSize = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    fileContent = (char*)malloc(fileSize + 1);
    if (!fileContent) { fclose(fp); free(newRow); return; }

    fread(fileContent, 1, fileSize, fp);
    fileContent[fileSize] = '\0';
    fclose(fp);

    /* Find </table> and insert new row before it */
    tableEnd = strstr(fileContent, "</table>");
    if (tableEnd) {
        fp = fopen(filename, "wb");
        if (fp) {
            fwrite(fileContent, 1, tableEnd - fileContent, fp);
            fprintf(fp, "%s", newRow);
            fprintf(fp, "</table>\n</body>\n</html>\n");
            fclose(fp);
        }
    } else {
        /* Fallback: append if structure is unexpected */
        fp = fopen(filename, "ab");
        if (fp) {
            fprintf(fp, "%s", newRow);
            fclose(fp);
        }
    }

    free(fileContent);
    free(newRow);
}

static void LogSQL(const char* sqlText, int duration, int affectedRows)
{
    char dataSource[256];
    GetDataSource(dataSource, sizeof(dataSource));

    if (g_HistoryFile[0] != '\0') {
        AppendSQLRecord(g_HistoryFile, sqlText, dataSource, duration, affectedRows);
    }
}

/* ==================== Timer for Auto-Logging ==================== */

static BOOL IsSQLStatement(const char* text)
{
    if (!text || strlen(text) < 4) return FALSE;

    while (*text == ' ' || *text == '\t' || *text == '\n' || *text == '\r') text++;

    if (strncmp(text, "SELECT", 6) == 0 || strncmp(text, "select", 6) == 0) return TRUE;
    if (strncmp(text, "INSERT", 6) == 0 || strncmp(text, "insert", 6) == 0) return TRUE;
    if (strncmp(text, "UPDATE", 6) == 0 || strncmp(text, "update", 6) == 0) return TRUE;
    if (strncmp(text, "DELETE", 6) == 0 || strncmp(text, "delete", 6) == 0) return TRUE;
    if (strncmp(text, "CREATE", 6) == 0 || strncmp(text, "create", 6) == 0) return TRUE;
    if (strncmp(text, "ALTER", 5) == 0 || strncmp(text, "alter", 5) == 0) return TRUE;
    if (strncmp(text, "DROP", 4) == 0 || strncmp(text, "drop", 4) == 0) return TRUE;
    if (strncmp(text, "EXEC", 4) == 0 || strncmp(text, "exec", 4) == 0) return TRUE;
    if (strncmp(text, "BEGIN", 5) == 0 || strncmp(text, "begin", 5) == 0) return TRUE;
    if (strncmp(text, "DECLARE", 7) == 0 || strncmp(text, "declare", 7) == 0) return TRUE;

    return FALSE;
}

static VOID CALLBACK TimerProc(HWND hwnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime)
{
    static BOOL wasRunning = FALSE;
    static DWORD startTime = 0;
    BOOL isRunning = FALSE;

    if (funcptr_IDE_WindowIsRunning) {
        isRunning = funcptr_IDE_WindowIsRunning();
    }

    /* Record start time when SQL execution begins */
    if (isRunning && !wasRunning) {
        startTime = GetTickCount();
    }

    /* Log when SQL finishes */
    if (wasRunning && !isRunning) {
        char* sqlText = funcptr_IDE_GetText ? funcptr_IDE_GetText() : NULL;
        if (sqlText && strlen(sqlText) > 0 && IsSQLStatement(sqlText)) {
            int duration = (int)(GetTickCount() - startTime);
            int affectedRows = funcptr_SQL_RowCount ? funcptr_SQL_RowCount() : -1;
            LogSQL(sqlText, duration, affectedRows);
        }
    }

    wasRunning = isRunning;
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

    /* Get DLL's own directory for history file (not the exe directory) */
    GetModuleFileName(g_hInstance, dllPath, sizeof(dllPath));
    lastSlash = strrchr(dllPath, '\\');
    if (lastSlash) *lastSlash = '\0';

    sprintf(g_HistoryFile, "%s\\SQL Historys.html", dllPath);

    /* Test if we can write to the target directory */
    testFp = fopen(g_HistoryFile, "a");
    if (testFp) {
        fclose(testFp);
    } else {
        /* Fallback to user's temp directory */
        char tempPath[MAX_PATH_LEN];
        if (GetTempPath(MAX_PATH_LEN, tempPath)) {
            sprintf(g_HistoryFile, "%sSQL Historys.html", tempPath);
        }
    }

    /* Create timer without a window - more compatible across environments */
    g_TimerId = SetTimer(NULL, 0, TIMER_INTERVAL, TimerProc);
}

__declspec(dllexport) void __stdcall OnDestroy()
{
    if (g_TimerId) {
        KillTimer(NULL, g_TimerId);
        g_TimerId = 0;
    }
}

__declspec(dllexport) void __stdcall OnActivate()
{
}

__declspec(dllexport) char* __stdcall CreateMenuItem(int Index)
{
    switch (Index) {
        case 1: return "Tools / &DevHelper / Add Single Quotes(&A)";
        case 2: return "Tools / &DevHelper / Remove Quotes(&R)";
        case 3: return "Tools / &DevHelper / Toggle Quotes(&T)";
        case 4: return "Tools / &DevHelper / -";
        case 5: return "Tools / &DevHelper / Test Log(&L)";
    }
    return "";
}

/* Replace selected text by copying to clipboard and simulating Ctrl+V */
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

__declspec(dllexport) void __stdcall OnMenuClick(int Index)
{
    char* selectedText = NULL;
    char result[MAX_BUFFER_SIZE];

    switch (Index) {
        case 1: /* Add Single Quotes */
        case 2: /* Remove Quotes */
        case 3: /* Toggle Quotes */
            selectedText = funcptr_IDE_GetSelectedText ? funcptr_IDE_GetSelectedText() : NULL;
            if (selectedText && strlen(selectedText) > 0) {
                switch (Index) {
                    case 1: AddQuotesPerLine(selectedText, result, sizeof(result)); break;
                    case 2: RemoveQuotesFromText(selectedText, result, sizeof(result)); break;
                    case 3: ToggleQuotes(selectedText, result, sizeof(result)); break;
                }
                ReplaceSelectedText(result);
            }
            break;

        case 5: /* Test Log - show debug info and log */
            {
                char* getText = funcptr_IDE_GetText ? funcptr_IDE_GetText() : NULL;
                char* selText = funcptr_IDE_GetSelectedText ? funcptr_IDE_GetSelectedText() : NULL;
                char debugMsg[2048];

                sprintf(debugMsg,
                    "IDE_GetText:\n%s\n\n"
                    "IDE_GetSelectedText:\n%s\n\n"
                    "History file: %s",
                    getText ? getText : "(null)",
                    selText ? selText : "(null)",
                    g_HistoryFile);
                MessageBox(NULL, debugMsg, "DevHelper Debug", MB_OK | MB_ICONINFORMATION);

                if (getText && strlen(getText) > 0) {
                    LogSQL(getText, -1, -1);
                    MessageBox(NULL, "SQL已记录到SQL Historys.html", "DevHelper", MB_OK | MB_ICONINFORMATION);
                }
            }
            break;
    }
}

__declspec(dllexport) void __stdcall Configure()
{
    char msg[1024];
    sprintf(msg, "DevHelper Plugin v%s\n\n"
                  "Features:\n"
                  "1. Add/Remove/Toggle single quotes\n"
                  "2. Auto-log executed SQL to SQL Historys.html\n\n"
                  "History file:\n%s",
                  PLUGIN_VERSION, g_HistoryFile);
    MessageBox(NULL, msg, "About DevHelper", MB_OK | MB_ICONINFORMATION);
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
