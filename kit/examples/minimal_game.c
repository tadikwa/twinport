/* minimal_game.c - the smallest "game" that follows TwinPort. MIT License.
 *
 * Usage: minimal-game [folder]   (folder holding twinport.cfg, default: the current folder)
 * Run TwinPort.exe from the same folder, assign the players, and watch this console:
 * each player's buttons are printed with the pad that drives them. Q or Esc quits.
 *
 * Integration in three steps:
 *   1. every second, read twinport.cfg (keep the last good one if it is missing or invalid);
 *   2. route each pad to the player twinport_pad_for() gives;
 *   3. publish what you really use in twinport-live.txt, and clear it when you quit.
 */
#define TWINPORT_IMPLEMENTATION
#include "../include/twinport.h"
#include <windows.h>
#include <xinput.h>
#include <conio.h>
#include <stdio.h>
#include <string.h>

#define PLAYERS 2

static volatile LONG g_quit;
static BOOL WINAPI OnCtrl(DWORD type) { (void)type; InterlockedExchange(&g_quit, 1); return TRUE; }

static const char *Device(int d, char *buf, size_t n) {
    if (d >= TWINPORT_PAD0) snprintf(buf, n, "pad %d", d - TWINPORT_PAD0 + 1);
    else snprintf(buf, n, "%s", d == TWINPORT_KEYBOARD ? "keyboard" : "nothing");
    return buf;
}

int wmain(int argc, wchar_t **argv) {
    static const struct { WORD bit; const char *name; } BUTTONS[] = {
        {XINPUT_GAMEPAD_A, "A"}, {XINPUT_GAMEPAD_B, "B"}, {XINPUT_GAMEPAD_X, "X"}, {XINPUT_GAMEPAD_Y, "Y"},
        {XINPUT_GAMEPAD_LEFT_SHOULDER, "LB"}, {XINPUT_GAMEPAD_RIGHT_SHOULDER, "RB"},
        {XINPUT_GAMEPAD_START, "Start"}, {XINPUT_GAMEPAD_BACK, "Back"},
        {XINPUT_GAMEPAD_DPAD_UP, "Up"}, {XINPUT_GAMEPAD_DPAD_DOWN, "Down"},
        {XINPUT_GAMEPAD_DPAD_LEFT, "Left"}, {XINPUT_GAMEPAD_DPAD_RIGHT, "Right"},
    };
    char dir[700] = ".", cfgPath[1024], livePath[1024], a[16], b[16];
    twinport_config cfg, used, published;
    WORD prev[4] = {0, 0, 0, 0};
    DWORD lastRead = 0;
    int p, i;

    if (argc > 1 && !WideCharToMultiByte(CP_UTF8, 0, argv[1], -1, dir, sizeof dir, NULL, NULL)) return 2; /* paths are UTF-8 */
    snprintf(cfgPath, sizeof cfgPath, "%s\\%s", dir, TWINPORT_CONFIG_FILE);
    snprintf(livePath, sizeof livePath, "%s\\%s", dir, TWINPORT_LIVE_FILE);
    twinport_default(&cfg);
    memset(&published, 0x7F, sizeof published); /* forces the first publish */
    SetConsoleCtrlHandler(OnCtrl, TRUE);
    SetConsoleOutputCP(CP_UTF8);
    setvbuf(stdout, NULL, _IONBF, 0); /* lines show at once, even when the output is piped to a file */
    printf("minimal-game: reading %s (Q or Esc quits)\n", cfgPath);

    while (!g_quit) {
        XINPUT_STATE pads[4];
        int connected[4];
        /* shortcut: asks empty slots every frame too, which XInput answers slowly; a real game checks them once a second. */
        for (i = 0; i < 4; i++) {
            ZeroMemory(&pads[i], sizeof pads[i]);
            connected[i] = XInputGetState((DWORD)i, &pads[i]) == ERROR_SUCCESS;
        }
        if (GetTickCount() - lastRead >= 1000) {  /* 1. */
            lastRead = GetTickCount();
            twinport_read_config(cfgPath, &cfg);
        }
        twinport_default(&used);
        for (p = 0; p < TWINPORT_PLAYERS; p++) {  /* 2. */
            int s = p < PLAYERS ? twinport_pad_for(&cfg, p, connected) : -1;
            used.device[p] = s >= 0 && connected[s] ? TWINPORT_PAD0 + s
                           : p < PLAYERS && cfg.device[p] == TWINPORT_KEYBOARD ? TWINPORT_KEYBOARD : TWINPORT_NONE;
        }
        if (memcmp(&used, &published, sizeof used)) {  /* 3. */
            published = used;
            if (!twinport_write_live(livePath, GetCurrentProcessId(), &used)) printf("could not write %s\n", livePath);
            printf("Player 1 = %s, Player 2 = %s\n", Device(used.device[0], a, sizeof a), Device(used.device[1], b, sizeof b));
        }
        for (p = 0; p < PLAYERS; p++) {
            int s = used.device[p] - TWINPORT_PAD0;
            WORD now, pressed;
            if (s < 0) continue;
            now = pads[s].Gamepad.wButtons;
            pressed = now & (WORD)~prev[s];
            for (i = 0; i < (int)(sizeof BUTTONS / sizeof *BUTTONS); i++)
                if (pressed & BUTTONS[i].bit) printf("Player %d (pad %d): %s\n", p + 1, s + 1, BUTTONS[i].name);
        }
        for (i = 0; i < 4; i++) prev[i] = pads[i].Gamepad.wButtons;
        while (_kbhit()) {
            int k = _getch();
            if (k == 'q' || k == 'Q' || k == 27) g_quit = 1;
        }
        Sleep(16);
    }
    twinport_clear_live(livePath);
    puts("minimal-game: bye");
    return 0;
}
