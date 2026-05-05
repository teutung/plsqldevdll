/*
 * DevHelper.c - PL/SQL Developer Helper Plugin
 * Based on official SDK demo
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

/* ==================== Global Variables ==================== */

static int g_PlugInID = 0;
static char g_PluginDir[MAX_PATH_LEN] = {0};
static char g_HistoryFile[MAX_PATH_LEN] = {0};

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

/* Timer for monitoring SQL execution */
#define TIMER_ID 1001
#define TIMER_INTERVAL 500  /* Check every 0.5 seconds for better responsiveness */
static HWND g_hWnd = NULL;

/* ==================== Callback Registration ==================== */

__declspec(dllexport) void __stdcall RegisterCallback(int Index, void *Addr)
{
    switch (Index)
    {
        case 3:  /* SYS_RootDir */
            memcpy(&funcptr_SYS_RootDir, &Addr, sizeof(Addr));
            break;
        case 12: /* IDE_GetConnectionInfo */
            memcpy(&funcptr_IDE_GetConnectionInfo, &Addr, sizeof(Addr));
            break;
        case 14: /* IDE_GetWindowType */
            memcpy(&funcptr_IDE_GetWindowType, &Addr, sizeof(Addr));
            break;
        case 30: /* IDE_GetText */
            memcpy(&funcptr_IDE_GetText, &Addr, sizeof(Addr));
            break;
        case 31: /* IDE_GetSelectedText */
            memcpy(&funcptr_IDE_GetSelectedText, &Addr, sizeof(Addr));
            break;
        case 33: /* IDE_GetEditorHandle */
            memcpy(&funcptr_IDE_GetEditorHandle, &Addr, sizeof(Addr));
            break;
        case 34: /* IDE_SetText */
            memcpy(&funcptr_IDE_SetText, &Addr, sizeof(Addr));
            break;
        case 84: /* IDE_WindowIsRunning */
            memcpy(&funcptr_IDE_WindowIsRunning, &Addr, sizeof(Addr));
            break;
        case 40: /* SQL_Execute */
            memcpy(&funcptr_SQL_Execute, &Addr, sizeof(Addr));
            break;
        case 41: /* SQL_FieldCount */
            memcpy(&funcptr_SQL_FieldCount, &Addr, sizeof(Addr));
            break;
        case 42: /* SQL_Eof */
            memcpy(&funcptr_SQL_Eof, &Addr, sizeof(Addr));
            break;
        case 43: /* SQL_Next */
            memcpy(&funcptr_SQL_Next, &Addr, sizeof(Addr));
            break;
    }
}

/* ==================== Helper Functions ==================== */

static char* GetSelectedText()
{
    if (funcptr_IDE_GetSelectedText)
        return funcptr_IDE_GetSelectedText();
    return NULL;
}

static BOOL SetText(char* text)
{
    if (funcptr_IDE_SetText)
        return funcptr_IDE_SetText(text);
    return FALSE;
}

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

/* ==================== Quote Processing ==================== */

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

static void AddQuotesToText(const char* input, char* output, int outputSize)
{
    int i, j;
    int len = strlen(input);
    BOOL inToken = FALSE;
    BOOL isFirst = TRUE;
    char token[MAX_BUFFER_SIZE];
    int tokenIdx = 0;

    j = 0;
    output[0] = '\0';

    if (HasQuotes(input)) {
        for (i = 0; i < len && j < outputSize - 3; i++) {
            if (input[i] != '\'' && input[i] != ',') {
                output[j++] = input[i];
            }
        }
        output[j] = '\0';
        return;
    }

    for (i = 0; i <= len; i++) {
        char ch = (i < len) ? input[i] : ' ';
        if (ch == ' ' || ch == ',' || ch == '\t' || ch == '\n' || ch == '\r') {
            if (inToken && tokenIdx > 0) {
                token[tokenIdx] = '\0';
                if (!isFirst) { if (j < outputSize-1) output[j++] = ','; }
                if (j < outputSize-1) output[j++] = '\'';
                strncpy(output+j, token, outputSize-j-2);
                j += strlen(token);
                if (j < outputSize-1) output[j++] = '\'';
                isFirst = FALSE;
                tokenIdx = 0;
                inToken = FALSE;
            }
        } else {
            if (tokenIdx < MAX_BUFFER_SIZE-1) {
                token[tokenIdx++] = ch;
                inToken = TRUE;
            }
        }
    }
    output[j] = '\0';
}

static void RemoveQuotesFromText(const char* input, char* output, int outputSize)
{
    int i, j;
    int len = strlen(input);
    BOOL inQuote = FALSE;
    BOOL isFirst = TRUE;

    j = 0;
    for (i = 0; i < len && j < outputSize-1; i++) {
        char ch = input[i];
        if (ch == '\'') {
            inQuote = !inQuote;
        } else if (ch == ',' && !inQuote) {
            if (!isFirst) output[j++] = ',';
            isFirst = FALSE;
        } else if (ch != ' ' || inQuote) {
            if (j < outputSize-1) output[j++] = ch;
        }
    }
    output[j] = '\0';
}

static void ToggleQuotes(const char* input, char* output, int outputSize)
{
    if (HasQuotes(input))
        RemoveQuotesFromText(input, output, outputSize);
    else
        AddQuotesToText(input, output, outputSize);
}

/* ==================== SQL History ==================== */

static void CreateHTMLFile(const char* filename)
{
    FILE* fp;
    char timeStr[64];
    GetTimestamp(timeStr, sizeof(timeStr));

    fp = fopen(filename, "w");
    if (!fp) return;

    fprintf(fp, "<!DOCTYPE html>\n<html lang=\"zh-CN\">\n<head>\n");
    fprintf(fp, "<meta charset=\"UTF-8\">\n");
    fprintf(fp, "<title>SQL History - DevHelper</title>\n");
    fprintf(fp, "<style>\n");
    fprintf(fp, "body{font-family:'Microsoft YaHei',sans-serif;margin:20px;background:#f5f5f5}\n");
    fprintf(fp, ".container{max-width:1400px;margin:0 auto;background:#fff;padding:20px;border-radius:8px;box-shadow:0 2px 10px rgba(0,0,0,0.1)}\n");
    fprintf(fp, "h1{color:#333;border-bottom:2px solid #4CAF50;padding-bottom:10px}\n");
    fprintf(fp, ".info{color:#666;font-size:14px;margin-bottom:20px}\n");
    fprintf(fp, "table{width:100%%;border-collapse:collapse;margin-top:20px}\n");
    fprintf(fp, "th{background:#4CAF50;color:#fff;padding:12px 15px;text-align:left}\n");
    fprintf(fp, "td{padding:10px 15px;border-bottom:1px solid #ddd}\n");
    fprintf(fp, "tr:hover{background:#f5f5f5}\n");
    fprintf(fp, ".sql{font-family:Consolas,monospace;font-size:13px;white-space:pre-wrap;word-break:break-all}\n");
    fprintf(fp, ".ts,.ds,.rows{white-space:nowrap}\n");
    fprintf(fp, ".rows{text-align:center}\n");
    fprintf(fp, "</style>\n</head>\n<body>\n");
    fprintf(fp, "<div class=\"container\">\n");
    fprintf(fp, "<h1>SQL Execution History</h1>\n");
    fprintf(fp, "<div class=\"info\">Plugin: DevHelper v%s | Created: %s</div>\n", PLUGIN_VERSION, timeStr);
    fprintf(fp, "<table>\n<thead><tr>");
    fprintf(fp, "<th width=\"170\">Time</th>");
    fprintf(fp, "<th width=\"220\">DataSource</th>");
    fprintf(fp, "<th>SQL Script</th>");
    fprintf(fp, "<th width=\"90\">Rows Affected</th>");
    fprintf(fp, "</tr></thead>\n<tbody>\n");

    fclose(fp);
}

static void AppendSQLRecord(const char* filename, const char* sqlText, const char* dataSource, int affectedRows)
{
    FILE* fp;
    char* content;
    long fileSize;
    char escapedSQL[MAX_BUFFER_SIZE * 2];
    char newRow[MAX_BUFFER_SIZE * 2];
    char timestamp[64];
    char* insertPos;
    char rowsStr[32];

    fp = fopen(filename, "r");
    if (!fp) {
        CreateHTMLFile(filename);
    } else {
        fclose(fp);
    }

    GetTimestamp(timestamp, sizeof(timestamp));
    EscapeHTML(sqlText, escapedSQL, sizeof(escapedSQL));

    if (affectedRows >= 0)
        sprintf(rowsStr, "%d", affectedRows);
    else
        strcpy(rowsStr, "-");

    sprintf(newRow,
        "        <tr>\n"
        "          <td class=\"ts\">%s</td>\n"
        "          <td class=\"ds\">%s</td>\n"
        "          <td class=\"sql\">%s</td>\n"
        "          <td class=\"rows\">%s</td>\n"
        "        </tr>\n",
        timestamp, dataSource, escapedSQL, rowsStr);

    fp = fopen(filename, "r");
    if (!fp) return;

    fseek(fp, 0, SEEK_END);
    fileSize = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    content = (char*)malloc(fileSize + MAX_BUFFER_SIZE * 2);
    if (!content) { fclose(fp); return; }

    fread(content, 1, fileSize, fp);
    content[fileSize] = '\0';
    fclose(fp);

    insertPos = strstr(content, "</tbody>");
    if (insertPos) {
        int beforeLen = insertPos - content;
        int afterLen = strlen(insertPos);
        int newRowLen = strlen(newRow);

        memmove(insertPos + newRowLen, insertPos, afterLen + 1);
        memcpy(insertPos, newRow, newRowLen);

        fp = fopen(filename, "w");
        if (fp) {
            fwrite(content, 1, beforeLen + newRowLen + afterLen, fp);
            fclose(fp);
        }
    }

    free(content);
}

static void LogSQL(const char* sqlText, int affectedRows)
{
    char dataSource[256];
    GetDataSource(dataSource, sizeof(dataSource));

    if (g_HistoryFile[0] != '\0') {
        AppendSQLRecord(g_HistoryFile, sqlText, dataSource, affectedRows);
    }
}

/* ==================== Timer Function ==================== */

/* Check if text looks like a SQL statement */
static BOOL IsSQLStatement(const char* text)
{
    if (!text || strlen(text) < 4) return FALSE;

    /* Skip whitespace */
    while (*text == ' ' || *text == '\t' || *text == '\n' || *text == '\r') text++;

    /* Check for common SQL keywords */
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
    static char lastText[MAX_BUFFER_SIZE] = {0};
    static DWORD lastChangeTime = 0;
    static BOOL wasRunning = FALSE;

    BOOL isRunning = FALSE;
    char* currentText = NULL;

    /* Check if SQL is running */
    if (funcptr_IDE_WindowIsRunning) {
        isRunning = funcptr_IDE_WindowIsRunning();
    }

    /* Get current editor text */
    if (funcptr_IDE_GetText) {
        currentText = funcptr_IDE_GetText();
    }

    /* Detect SQL completion: was running, now stopped */
    if (wasRunning && !isRunning) {
        /* SQL just completed - log the text we captured */
        if (lastText[0] != '\0' && IsSQLStatement(lastText)) {
            LogSQL(lastText, -1);
        }
    }

    /* Capture text when running starts */
    if (isRunning && currentText && strlen(currentText) > 0) {
        if (strlen(currentText) < MAX_BUFFER_SIZE) {
            strncpy(lastText, currentText, MAX_BUFFER_SIZE - 1);
            lastText[MAX_BUFFER_SIZE - 1] = '\0';
        }
    }

    /* Also detect text changes when not running (for manual execution tracking) */
    if (!isRunning && currentText && strlen(currentText) > 0) {
        if (strcmp(lastText, currentText) != 0) {
            /* Text changed */
            lastChangeTime = GetTickCount();
            if (strlen(currentText) < MAX_BUFFER_SIZE) {
                strncpy(lastText, currentText, MAX_BUFFER_SIZE - 1);
                lastText[MAX_BUFFER_SIZE - 1] = '\0';
            }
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

    if (funcptr_SYS_RootDir) {
        char* dir = funcptr_SYS_RootDir();
        if (dir) {
            strncpy(g_PluginDir, dir, MAX_PATH_LEN - 1);
        }
    }

    /* Get DLL directory for history file */
    GetModuleFileName(NULL, dllPath, sizeof(dllPath));
    lastSlash = strrchr(dllPath, '\\');
    if (lastSlash) *lastSlash = '\0';

    sprintf(g_HistoryFile, "%s\\SQL Historys.html", dllPath);

    /* Create hidden window for timer */
    g_hWnd = CreateWindowExA(0, "STATIC", "DevHelperTimer", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    if (g_hWnd) {
        SetTimer(g_hWnd, TIMER_ID, TIMER_INTERVAL, TimerProc);
    }
}

__declspec(dllexport) void __stdcall OnDestroy()
{
    if (g_hWnd) {
        KillTimer(g_hWnd, TIMER_ID);
        DestroyWindow(g_hWnd);
        g_hWnd = NULL;
    }
}

__declspec(dllexport) void __stdcall OnActivate()
{
}

__declspec(dllexport) char* __stdcall CreateMenuItem(int Index)
{
    switch (Index) {
        case 1: return "Tools / &DevHelper / Add Quotes(&A)";
        case 2: return "Tools / &DevHelper / Remove Quotes(&R)";
        case 3: return "Tools / &DevHelper / Toggle Quotes(&T)";
        case 4: return "Tools / &DevHelper / -";  /* separator */
        case 5: return "Tools / &DevHelper / Test Log(&L)";
    }
    return "";
}

__declspec(dllexport) void __stdcall OnMenuClick(int Index)
{
    char* selectedText = NULL;
    char result[MAX_BUFFER_SIZE];
    int affectedRows = -1;

    switch (Index) {
        case 1: /* Add Quotes */
            selectedText = GetSelectedText();
            if (selectedText && strlen(selectedText) > 0) {
                AddQuotesToText(selectedText, result, sizeof(result));
                if (OpenClipboard(NULL)) {
                    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, strlen(result) + 1);
                    if (hMem) {
                        char* pMem = (char*)GlobalLock(hMem);
                        strcpy(pMem, result);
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
            break;

        case 2: /* Remove Quotes */
            selectedText = GetSelectedText();
            if (selectedText && strlen(selectedText) > 0) {
                RemoveQuotesFromText(selectedText, result, sizeof(result));
                if (OpenClipboard(NULL)) {
                    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, strlen(result) + 1);
                    if (hMem) {
                        char* pMem = (char*)GlobalLock(hMem);
                        strcpy(pMem, result);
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
            break;

        case 3: /* Toggle Quotes */
            selectedText = GetSelectedText();
            if (selectedText && strlen(selectedText) > 0) {
                ToggleQuotes(selectedText, result, sizeof(result));
                if (OpenClipboard(NULL)) {
                    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, strlen(result) + 1);
                    if (hMem) {
                        char* pMem = (char*)GlobalLock(hMem);
                        strcpy(pMem, result);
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
            break;

        case 5: /* Test Log */
            if (funcptr_IDE_GetText) {
                char* text = funcptr_IDE_GetText();
                if (text && strlen(text) > 0) {
                    LogSQL(text, -1);
                    MessageBox(NULL, "SQL logged! Check SQL Historys.html", "DevHelper Test", MB_OK | MB_ICONINFORMATION);
                } else {
                    MessageBox(NULL, "No text in editor!", "DevHelper Test", MB_OK | MB_ICONWARNING);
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
                  "1. Quote processing (Add/Remove/Toggle)\n"
                  "2. SQL execution history logging\n\n"
                  "History file:\n%s",
                  PLUGIN_VERSION, g_HistoryFile);
    MessageBox(NULL, msg, "About DevHelper", MB_OK | MB_ICONINFORMATION);
}

/* ==================== DLL Entry ==================== */

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    return TRUE;
}
