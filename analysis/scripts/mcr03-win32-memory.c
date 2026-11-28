/* Diagnostic memory access to AsphaltDuell.exe inside the isolated Wine run.
 * Used only to reach screens that need a game state normal input cannot
 * produce (label such runs "state-injected"). The executable is not patched.
 *
 *   dump PATH           writes records {u32 base, u32 size, bytes} of all
 *                       committed private writable regions below 2 GiB
 *   write ADDRESS VALUE stores one 32-bit integer
 */
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HANDLE open_game(void)
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 entry;
    entry.dwSize = sizeof(entry);
    for (BOOL ok = Process32First(snapshot, &entry); ok;
         ok = Process32Next(snapshot, &entry)) {
        fprintf(stderr, "process %s\n", entry.szExeFile);
        /* Wine lists this CD-launched game with an empty name. */
        if (entry.szExeFile[0] == 0 ||
            lstrcmpiA(entry.szExeFile, "AsphaltDuell.exe") == 0) {
            HANDLE game = OpenProcess(PROCESS_ALL_ACCESS, FALSE,
                                      entry.th32ProcessID);
            fprintf(stderr, "open %p error %lu\n", game,
                    (unsigned long)GetLastError());
            return game;
        }
    }
    return NULL;
}

int main(int argc, char **argv)
{
    HANDLE game = open_game();
    if (game == NULL || argc < 3)
        return 2;
    if (strcmp(argv[1], "write") == 0 && argc == 4) {
        DWORD value = (DWORD)strtoul(argv[3], NULL, 0);
        void *address = (void *)(ULONG_PTR)strtoul(argv[2], NULL, 0);
        return WriteProcessMemory(game, address, &value, sizeof(value), NULL) ? 0 : 1;
    }
    FILE *out = fopen(argv[2], "wb");
    if (out == NULL)
        return 1;
    MEMORY_BASIC_INFORMATION info;
    ULONG_PTR at = 0x10000;
    while (at < 0x7fff0000u &&
           VirtualQueryEx(game, (void *)at, &info, sizeof(info)) == sizeof(info)) {
        if (info.State == MEM_COMMIT && info.RegionSize < (64u << 20) &&
            (info.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) &&
            !(info.Protect & PAGE_GUARD)) {
            char *buffer = malloc(info.RegionSize);
            SIZE_T got = 0;
            if (buffer && ReadProcessMemory(game, info.BaseAddress, buffer,
                                            info.RegionSize, &got) && got) {
                DWORD header[2] = {(DWORD)(ULONG_PTR)info.BaseAddress, (DWORD)got};
                fwrite(header, sizeof(header), 1, out);
                fwrite(buffer, 1, got, out);
            }
            free(buffer);
        }
        at = (ULONG_PTR)info.BaseAddress + info.RegionSize;
    }
    fclose(out);
    return 0;
}
