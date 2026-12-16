/* Send one bounded scan-code hold through Wine's Win32 SendInput API. */
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void write_result(const char *format, ...)
{
    char result_path[MAX_PATH * 8];
    const char *run_dir = getenv("MCR03_RUN_DIR");
    int path_length = run_dir == NULL
        ? -1
        : snprintf(result_path, sizeof(result_path),
                   "%s/tmp/mcr03-sendinput-result.txt", run_dir);
    if (path_length < 0 || (size_t)path_length >= sizeof(result_path)) {
        char temp_path[MAX_PATH];
        DWORD length = GetTempPathA(MAX_PATH, temp_path);
        if (length == 0 || length >= MAX_PATH)
            return;
        strncat(temp_path, "mcr03-sendinput-result.txt",
                MAX_PATH - strlen(temp_path) - 1);
        strncpy(result_path, temp_path, sizeof(result_path) - 1);
        result_path[sizeof(result_path) - 1] = '\0';
    }

    FILE *output = fopen(result_path, "w");
    if (output == NULL)
        return;

    va_list arguments;
    va_start(arguments, format);
    vfprintf(output, format, arguments);
    va_end(arguments);
    fclose(output);
}

static int send_arrow(WORD virtual_key, int key_up)
{
    INPUT input;
    memset(&input, 0, sizeof(input));
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = 0;
    input.ki.wScan = (WORD)MapVirtualKeyA(virtual_key, MAPVK_VK_TO_VSC);
    input.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_EXTENDEDKEY;
    if (key_up)
        input.ki.dwFlags |= KEYEVENTF_KEYUP;
    return SendInput(1, &input, sizeof(input)) == 1 ? 0 : 1;
}

static int resolve_key(const char *name, WORD *virtual_key, int *extended)
{
    *extended = 0;
    if (strcmp(name, "Up") == 0) {
        *virtual_key = VK_UP;
        *extended = 1;
        return 1;
    }
    if (strcmp(name, "Down") == 0) {
        *virtual_key = VK_DOWN;
        *extended = 1;
        return 1;
    }
    if (strcmp(name, "Left") == 0) {
        *virtual_key = VK_LEFT;
        *extended = 1;
        return 1;
    }
    if (strcmp(name, "Right") == 0) {
        *virtual_key = VK_RIGHT;
        *extended = 1;
        return 1;
    }
    if (strcmp(name, "Escape") == 0) {
        *virtual_key = VK_ESCAPE;
        return 1;
    }
    if (strcmp(name, "Space") == 0) {
        *virtual_key = VK_SPACE;
        return 1;
    }
    if (strcmp(name, "Backspace") == 0) {
        *virtual_key = VK_BACK;
        return 1;
    }
    if (strcmp(name, "Enter") == 0) {
        *virtual_key = VK_RETURN;
        return 1;
    }
    if (strcmp(name, "Q") == 0 || strcmp(name, "W") == 0) {
        *virtual_key = (WORD)name[0];
        return 1;
    }
    if (strcmp(name, "Tab") == 0) {
        *virtual_key = VK_TAB;
        return 1;
    }
    if (name[0] == 'F' && name[1] != '\0') {
        int number = atoi(name + 1);
        if (number >= 1 && number <= 12) {
            *virtual_key = (WORD)(VK_F1 + number - 1);
            return 1;
        }
    }
    if (name[0] != '\0' && name[1] == '\0') {
        unsigned char key = (unsigned char)name[0];
        if ((key >= 'a' && key <= 'z') || (key >= 'A' && key <= 'Z') ||
            (key >= '0' && key <= '9')) {
            *virtual_key = (WORD)key;
            return 1;
        }
    }
    return 0;
}

static void append_phase_log(char *buffer, size_t capacity, size_t *used,
                             const char *phase, DWORD started,
                             const char *detail)
{
    if (*used >= capacity)
        return;
    int written = snprintf(buffer + *used, capacity - *used,
                           "MCR09_SEQUENCE phase=%s elapsed_ms=%lu %s\n",
                           phase, (unsigned long)(GetTickCount() - started), detail);
    if (written > 0 && (size_t)written < capacity - *used)
        *used += (size_t)written;
}

static int run_drive_sequence(void)
{
    char log[2048] = {0};
    size_t used = 0;
    DWORD started = GetTickCount();
    int failed = 0;

    append_phase_log(log, sizeof(log), &used, "idle", started,
                     "keys=none duration_ms=300");
    Sleep(300);
    if (send_arrow(VK_UP, 0) != 0) failed = 1;
    append_phase_log(log, sizeof(log), &used, "throttle", started,
                     "keys=Up duration_ms=1600");
    Sleep(1600);
    if (send_arrow(VK_UP, 1) != 0) failed = 1;

    append_phase_log(log, sizeof(log), &used, "coast", started,
                     "keys=none duration_ms=500");
    Sleep(500);
    if (send_arrow(VK_UP, 0) != 0) failed = 1;
    if (send_arrow(VK_LEFT, 0) != 0) failed = 1;
    append_phase_log(log, sizeof(log), &used, "left_under_throttle", started,
                     "keys=Up+Left duration_ms=1600");
    Sleep(1600);
    if (send_arrow(VK_LEFT, 1) != 0) failed = 1;
    if (send_arrow(VK_UP, 1) != 0) failed = 1;

    if (send_arrow(VK_UP, 0) != 0) failed = 1;
    if (send_arrow(VK_RIGHT, 0) != 0) failed = 1;
    append_phase_log(log, sizeof(log), &used, "right_under_throttle", started,
                     "keys=Up+Right duration_ms=1600");
    Sleep(1600);
    if (send_arrow(VK_RIGHT, 1) != 0) failed = 1;
    if (send_arrow(VK_UP, 1) != 0) failed = 1;

    if (send_arrow(VK_DOWN, 0) != 0) failed = 1;
    append_phase_log(log, sizeof(log), &used, "brake_or_reverse", started,
                     "keys=Down duration_ms=3900");
    Sleep(3900);
    if (send_arrow(VK_DOWN, 1) != 0) failed = 1;
    /* Release every sequence key even if one SendInput call failed. */
    send_arrow(VK_UP, 1);
    send_arrow(VK_LEFT, 1);
    send_arrow(VK_RIGHT, 1);
    send_arrow(VK_DOWN, 1);
    append_phase_log(log, sizeof(log), &used, "complete", started,
                     failed ? "sendinput=failed" : "sendinput=passed");
    write_result("%s", log);
    return failed;
}

/* "U00E9": one character delivered as WM_CHAR (name editor input). */
static int send_character(const char *name)
{
    INPUT input[2];
    memset(input, 0, sizeof(input));
    input[0].type = input[1].type = INPUT_KEYBOARD;
    input[0].ki.wScan = input[1].ki.wScan = (WORD)strtoul(name + 1, NULL, 16);
    input[0].ki.dwFlags = KEYEVENTF_UNICODE;
    input[1].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
    UINT sent = SendInput(2, input, sizeof(input[0]));
    write_result("SendInput %s unicode count=%u\n", name, sent);
    return sent == 2 ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc == 3 && argv[1][0] == 'U' && strlen(argv[1]) == 5)
        return send_character(argv[1]);
    WORD virtual_key = 0;
    int extended = 0;
    /* "ShiftTab" holds Shift around Tab. */
    int shifted = argc == 3 && strcmp(argv[1], "ShiftTab") == 0;
    if (argc != 3 ||
        !resolve_key(shifted ? "Tab" : argv[1], &virtual_key, &extended)) {
        write_result("usage: mcr03-win32-sendinput.exe KEY MILLISECONDS\n");
        return 2;
    }

    char *end = NULL;
    unsigned long hold_ms = strtoul(argv[2], &end, 10);
    if (end == argv[2] || *end != '\0' || hold_ms == 0 || hold_ms > 10000) {
        write_result("invalid bounded hold duration: %s\n", argv[2]);
        return 2;
    }

    HWND foreground = GetForegroundWindow();
    char window_title[256] = {0};
    char window_class[256] = {0};
    if (foreground != NULL) {
        GetWindowTextA(foreground, window_title, sizeof(window_title));
        GetClassNameA(foreground, window_class, sizeof(window_class));
    } else {
        write_result("no foreground Win32 window in the mcr03 desktop\n");
        fprintf(stderr, "no foreground Win32 window in the mcr03 desktop\n");
        return 1;
    }
    if (getenv("MCR03_PAIRED") != NULL && strcmp(window_class, "AsphaltDuell") != 0) {
        write_result("unexpected foreground window for paired capture\n");
        return 1;
    }

    char sequence_setting[8] = {0};
    DWORD sequence_setting_length = GetEnvironmentVariableA(
        "MCR09_INPUT_SEQUENCE", sequence_setting, sizeof(sequence_setting));
    if (sequence_setting_length == 1 && sequence_setting[0] == '1') {
        int sequence_status = run_drive_sequence();
        if (sequence_status != 0) {
            fprintf(stderr, "MCR-09 bounded SendInput sequence failed\n");
            return 1;
        }
        printf("MCR-09 bounded SendInput sequence completed; foreground=%p class=%s title=%s\n",
               foreground, window_class, window_title);
        fflush(stdout);
        return 0;
    }

    INPUT input;
    memset(&input, 0, sizeof(input));
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = 0;
    input.ki.wScan = (WORD)MapVirtualKeyA(virtual_key, MAPVK_VK_TO_VSC);
    input.ki.dwFlags = KEYEVENTF_SCANCODE | (extended ? KEYEVENTF_EXTENDEDKEY : 0);
    INPUT shift = input;
    shift.ki.wScan = (WORD)MapVirtualKeyA(VK_SHIFT, MAPVK_VK_TO_VSC);
    shift.ki.dwFlags = KEYEVENTF_SCANCODE;
    if (shifted && SendInput(1, &shift, sizeof(shift)) != 1)
        return 1;
    SetLastError(0);
    UINT key_down_count = SendInput(1, &input, sizeof(input));
    DWORD key_down_error = GetLastError();
    if (key_down_count != 1) {
        write_result(
            "SendInput scan-code key-down failed: count=%u error=%lu foreground=%p "
            "class=%s title=%s\n",
            key_down_count, (unsigned long)key_down_error, foreground, window_class,
            window_title);
        fprintf(stderr, "SendInput scan-code key-down failed: count=%u error=%lu\n",
                key_down_count, (unsigned long)key_down_error);
        return 1;
    }

    Sleep((DWORD)hold_ms);
    input.ki.dwFlags = KEYEVENTF_SCANCODE | (extended ? KEYEVENTF_EXTENDEDKEY : 0) | KEYEVENTF_KEYUP;
    SetLastError(0);
    UINT key_up_count = SendInput(1, &input, sizeof(input));
    DWORD key_up_error = GetLastError();
    shift.ki.dwFlags |= KEYEVENTF_KEYUP;
    if (shifted && SendInput(1, &shift, sizeof(shift)) != 1)
        return 1;
    write_result(
        "SendInput %s scan-code=0x%02x extended=%d hold requested=%lu ms key-down=%u key-up=%u "
        "key-up-error=%lu foreground=%p class=%s title=%s\n",
        argv[1], input.ki.wScan, extended, hold_ms, key_down_count, key_up_count,
        (unsigned long)key_up_error, foreground,
        window_class, window_title);
    printf("SendInput %s scan-code=0x%02x extended=%d hold requested=%lu ms key-down=%u key-up=%u "
           "key-up-error=%lu foreground=%p class=%s title=%s\n",
           argv[1], input.ki.wScan, extended, hold_ms, key_down_count, key_up_count,
           (unsigned long)key_up_error, foreground,
           window_class, window_title);
    fflush(stdout);
    return key_up_count == 1 ? 0 : 1;
}
