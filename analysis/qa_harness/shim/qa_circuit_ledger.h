/* Private circuit ledger v1. Read-only observations of the pinned selectors
 * before row construction, at Results entry, and after each movement update.
 * Uses the existing oracle writer, error flag and independent match counter.
 * Keep native pointers out of the public report. */
static uint32_t oracle_draws, oracle_polls, oracle_phase;

#define CIRCUIT_LAUNCH_VA 0x0041ac40U
#define CIRCUIT_ROWS_VA   0x0041b1c0U
#define CIRCUIT_PANEL_VA  0x00444750U
#define CIRCUIT_RATING_VA 0x004372c0U
#define CIRCUIT_OWNER_SIZE (0x3700U - 0x3034U)

static uint32_t circuit_race_limit(void) {
    return g_circuit_races ? g_circuit_races : 2U;
}

/* One dense three-channel mask per tick. The final launch is a bounded
 * observation after the promotion. No race-state or account writes. */
static int load_circuit_inputs(void) {
    char path[64];
    if (!g_circuit_ledger || g_circuit_races > 81U || !g_fun_second_end ||
        !g_fun_matches || g_fun_matches > g_circuit_races ||
        g_num_key_spans || g_num_p1_key_spans || g_num_p2_key_spans) return 0;
    char* next = append_str(path, QA_IO_DIR "\\circuit");
    next = append_u32(next, g_fun_matches);
    next = append_str(next, ".keys");
    *next = '\0';
    const DWORD size = read_whole_file(path, (char*)g_circuit_keys, sizeof(g_circuit_keys));
    if (!size || size % 3U || size > 3U*CIRCUIT_MAX_TICKS) return 0;
    g_circuit_key_ticks = size/3U;
    return 1;
}

static void circuit_snapshot(const uint8_t* mode, uint32_t phase) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    const uint32_t race = g_fun_matches + (phase == 2U);
    if (!race || race > circuit_race_limit() ||
        (rd_u32(mode, 0U) != 1U && rd_u32(mode, 0U) != 5U)) {
        write_log_line("ERROR unexpected circuit owner");
        oracle_bad = 1U;
        return;
    }
    const uint32_t header[] = {0x31534c43U, race, phase, CIRCUIT_OWNER_SIZE};
    oracle_append(&file, QA_IO_DIR "\\circuit_settlement.bin", header, sizeof(header));
    oracle_append(&file, QA_IO_DIR "\\circuit_settlement.bin", mode, CIRCUIT_OWNER_SIZE);
}

/* 0x419a58..66 supplies the owner in ECX and two stack arguments.
 * The original launch pops both at 0x41b0c7. This is after shopping,
 * before the race counter increments in hook_init_step. */
typedef uint32_t (__thiscall *circuit_launch_fn)(void*, uint32_t, uint32_t);
static uint32_t __fastcall observe_circuit_launch(void* owner, uint32_t unused_edx,
                                                 uint32_t first, uint32_t second) {
    (void)unused_edx;
    circuit_snapshot((const uint8_t*)owner + 0x3034U, 2U);
    return ((circuit_launch_fn)(uintptr_t)CIRCUIT_LAUNCH_VA)(owner, first, second);
}

typedef void (__thiscall *circuit_row_fn)(void*, void*);
static void __fastcall observe_circuit_rows(void* owner, uint32_t unused_edx, void* race) {
    (void)unused_edx;
    oracle_phase = 0U;
    circuit_snapshot((const uint8_t*)owner + 0x3034U, 0U);
    ((circuit_row_fn)(uintptr_t)CIRCUIT_ROWS_VA)(owner, race);
}

/* The decompiler omits the seventh stack argument. The pushes at 0x419e19
 * through 0x419e37 and ret 0x1c at 0x444766 include the place map. */
typedef uint32_t (__thiscall *circuit_panel_fn)(void*, uint32_t, const uint8_t*, const uint8_t*,
                                               uint32_t, const uint8_t*, const uint8_t*, const uint8_t*);
static uint32_t __fastcall observe_circuit_panel(
        void* panel, uint32_t unused_edx, uint32_t first, const uint8_t* roster, const uint8_t* mode,
        uint32_t fourth, const uint8_t* rows, const uint8_t* matrix, const uint8_t* places) {
    (void)unused_edx;
    if (rows != mode + 0x28U || matrix != mode + 0x228U || places != mode + 0x328U ||
        roster != mode + 0x36cU) {
        write_log_line("ERROR unexpected circuit panel layout");
        oracle_bad = 1U;
    } else {
        circuit_snapshot(mode, 1U);
    }
    return ((circuit_panel_fn)(uintptr_t)CIRCUIT_PANEL_VA)(
        panel, first, roster, mode, fourth, rows, matrix, places);
}

/* The virtual render path contains a direct call at 0x437039. Observe
 * the eight sorted IDs and threshold markers after that call. Repainting
 * the same panel must not change its order or add another settlement. */
typedef uint32_t (__thiscall *circuit_rating_fn)(void*);
static uint32_t __fastcall observe_circuit_rating(void* panel) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    static uint32_t previous[11];
    const uint32_t result = ((circuit_rating_fn)(uintptr_t)CIRCUIT_RATING_VA)(panel);
    uint32_t row[11] = {g_fun_matches};
    memcpy(row + 1, (const uint8_t*)panel + 0x1f4cU, 40U);
    if (previous[0] == g_fun_matches) {
        for (unsigned i = 1; i < 11; ++i) {
            if (row[i] != previous[i]) {
                write_log_line("ERROR rating changed during repaint");
                oracle_bad = 1U;
                break;
            }
        }
    } else {
        oracle_append(&file, QA_IO_DIR "\\circuit_rating.bin", row, sizeof(row));
        memcpy(previous, row, sizeof(row));
    }
    return result;
}

#ifdef MCR_QA_CIRCUIT_PAUSE
/* Escape reaches the race through the window procedure. Send a single
 * down/up pair on the active thread's window at a repeatable boundary.
 * The original handler opens Pause. The external X11 runner chooses
 * Cancel Race, then advances both panels using the usual click gates. */
__declspec(dllimport) HWND __stdcall GetActiveWindow(void);
__declspec(dllimport) BOOL __stdcall PostMessageA(HWND window, DWORD message, DWORD key, DWORD flags);
static void request_circuit_pause(void) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    static uint32_t sent;
    if (!g_circuit_ledger || !g_circuit_races || !g_fun_matches ||
        sent == g_fun_matches || g_sim_ticks < 1200U) return;
    sent = g_fun_matches;
    HWND window = GetActiveWindow();
    if (!window || g_sim_ticks != 1200U ||
        !PostMessageA(window, 0x100U, 0x1bU, 0x00010001U) ||
        !PostMessageA(window, 0x101U, 0x1bU, 0xc0010001U)) {
        write_log_line("ERROR cannot post Escape at the expected race boundary");
        oracle_bad = 1U;
        return;
    }
    const uint32_t row[] = {sent, g_sim_ticks};
    oracle_append(&file, QA_IO_DIR "\\circuit_pause.bin", row, sizeof(row));
}
#endif

#ifdef MCR_QA_CIRCUIT_ENDING
/* Separate observer builds for terminal transitions. The opening menu
 * passes through unchanged. After ten complete races the observation ends
 * on re-entry to the frontend, after all calls to the film player return.
 * The probe never supplies an outcome or dismisses a film. */
#define CIRCUIT_FILM_VA 0x0044E580U
#define CIRCUIT_MENU_VA 0x00450260U
static void finish_and_exit_cleanly(const char* final_state);
static void terminal_event(uint32_t phase, uint32_t resource) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    const uint32_t data[] = {0x31444e45U, g_fun_matches, phase, resource, GetTickCount()};
    oracle_append(&file, QA_IO_DIR "\\circuit_terminal.bin", data, sizeof(data));
}
typedef uint32_t (__thiscall *circuit_film_fn)(void*, uint32_t, void*);
static uint32_t __fastcall observe_circuit_film(void* player, void* unused,
                                               uint32_t resource, void* window) {
    (void)unused;
    terminal_event(1U, resource);
    const uint32_t result = ((circuit_film_fn)(uintptr_t)CIRCUIT_FILM_VA)(player, resource, window);
    terminal_event(2U, resource);
    return result;
}
typedef uint32_t (__cdecl *circuit_menu_fn)(void*, void*);
static uint32_t __cdecl observe_circuit_menu(void* window, void* setup) {
    if (g_fun_matches) {
        terminal_event(3U, 0U);
        finish_and_exit_cleanly("CIRCUIT_RETURN");
    }
    return ((circuit_menu_fn)(uintptr_t)CIRCUIT_MENU_VA)(window, setup);
}
#endif

static int is_circuit_hook(const HookSite* site) {
#ifdef MCR_QA_CIRCUIT_ENDING
    if (site->hook_fn == (void*)observe_circuit_film ||
        site->hook_fn == (void*)observe_circuit_menu) return 1;
#endif
    return site->hook_fn == (void*)observe_circuit_launch ||
           site->hook_fn == (void*)observe_circuit_rows ||
           site->hook_fn == (void*)observe_circuit_panel ||
           site->hook_fn == (void*)observe_circuit_rating;
}

/* Full-grid money/repair lifetime deltas. Emit every deviation from a
 * stationary live slot counting down one tick, including releases. */
static void observe_circuit_pickups(const uint8_t* coord) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    static uint32_t previous[600][5];
    const uint8_t* objects = coord + 0x3b70cU + 0x348U;
    if (!g_call_seq) memset(previous, 0, sizeof(previous));
    for (unsigned i = 0; i < 600; ++i) {
        const uint8_t* object = objects + i * 32U;
        const uint32_t kind = rd_u32(object, 12U) & 0xffffU;
        const int present = rd_i32(object, 16U) >= 0 && (kind == 5U || kind == 9U);
        uint32_t* old = previous[i];
        if (!present && !old[0]) continue;
        uint32_t row[8] = {g_fun_matches, g_call_seq, i, 0U, 0U, 0U, 0U, 0U};
        if (present) {
            row[3] = kind;
            row[4] = rd_u32(object, 16U);
            memcpy(row + 5, object, 12U);
        }
        if (row[3] != old[0] || row[4] + 1U != old[1] ||
            row[5] != old[2] || row[6] != old[3] || row[7] != old[4]) {
            oracle_append(&file, QA_IO_DIR "\\circuit_pickups.bin", row, sizeof(row));
        }
        memcpy(old, row + 3, sizeof(previous[0]));
    }
}

static void observe_circuit_tick(const uint8_t* coord, uint32_t active) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    if (!g_circuit_ledger) return;
    if (!g_fun_matches || g_fun_matches > circuit_race_limit() || g_call_seq >= CIRCUIT_MAX_TICKS ||
        rd_u32(coord, 0x40ffcU) != 8U || rd_u32(coord, OFF_COORD_RACE_TYPE) != 0U) {
        write_log_line("ERROR invalid or unbounded circuit ledger");
        oracle_bad = 1U;
        return;
    }
    /* Rank and event counters are current. Places/countdown still precede
     * the completion gate at 0x41f378. */
    uint32_t record[17 + 8 * 48] = {
        0x31474c43U, g_fun_matches, g_call_seq, rd_u32(coord, OFF_COORD_TICK),
        rd_u32(coord, OFF_COORD_COURSE_ID), rd_u32(coord, OFF_COORD_PARTICIPANTS),
        rd_u32(coord, 0x41058U), rd_u32(coord, 0x41014U), active,
        lookup_p1_key_mask(g_sim_ticks), lookup_p2_key_mask(g_sim_ticks),
        rd_u32(coord, OFF_COORD_COUNTDOWN), oracle_draws, oracle_polls,
        *(const uint32_t*)(uintptr_t)0x0046F1ECU, *(const uint32_t*)(uintptr_t)0x0046F1F0U,
        *(const uint32_t*)(uintptr_t)VA_GLOBAL_RNG_PTR
    };
    for (unsigned i = 0; i < 8; ++i) {
        const uint8_t* car = coord + OFF_COORD_CAR0 + i * COLLISION_CAR_STRIDE;
        uint32_t* row = record + 17 + i * 48;
        row[0] = rd_u32(coord, 0x41018U + 4U * i);
        row[1] = rd_u32(coord, 0x41038U + 4U * i);
        row[2] = rd_u32(car, OFF_CAR_HEALTH);
        row[3] = rd_u8(car, 0x795U);
        row[4] = rd_u32(car, 0xa0cU);
        row[5] = rd_u32(car, 0xac4U);
        row[6] = rd_u32(car, 0xa18U);
        row[7] = rd_u32(car, 0xaf4U);
        row[8] = rd_u32(car, 0x988U);
        row[9] = rd_u32(car, 0xb00U);
        row[10] = rd_u32(coord, 0x2af9cU + 4U * i);
        const uint32_t events[] = {0U, 1U, 4U};
        for (unsigned j = 0; j < 3; ++j) {
            const uint32_t offset = 4U * events[j];
            row[11 + j * 3] = rd_u32(car, 0x980U + offset);
            row[12 + j * 3] = rd_u32(car, 0x9a4U + offset);
            row[13 + j * 3] = rd_u32(car, 0x9c8U + offset);
        }
        memcpy(row + 20, car + 0xb38U, 8 * sizeof(uint32_t));
        row[28] = rd_u32(car, 0xad4U);
        row[29] = rd_u32(car, 0xaccU);
        row[30] = rd_u32(car, 0xaf8U);
        row[31] = rd_u8(car, 0xad0U);
        row[32] = rd_u8(car, 0xad3U);
        row[33] = rd_u8(car, 0xb98U);
        memcpy(row + 34, car + OFF_CAR_POS_X, 3 * sizeof(double));
        memcpy(row + 40, car + OFF_CAR_PLANAR_VX, 3 * sizeof(double));
        memcpy(row + 46, car + OFF_CAR_YAW, sizeof(double));
    }
#if defined(MCR_QA_CIRCUIT_ENDING) && !defined(MCR_QA_CIRCUIT_PAUSE)
    /* The terminal league has a separate channel. Keep the regular
     * ledger stride unchanged and sample at the same coordinator call. */
    static HANDLE moon = INVALID_HANDLE_VALUE;
    uint32_t contact[8 * 14];
    for (unsigned i = 0; i < 8; ++i) {
        const uint8_t* car = coord + OFF_COORD_CAR0 + i * COLLISION_CAR_STRIDE;
        uint32_t* row = contact + i * 14;
        row[0] = rd_u8(car, OFF_CAR_ON_GROUND);
        row[1] = rd_u32(car, OFF_CAR_SURFACE_LAYER);
        row[2] = rd_u32(car, OFF_CAR_FACE_ID);
        row[3] = rd_u32(car, OFF_CAR_SURFACE_INDEX);
        row[4] = rd_u32(car, OFF_CAR_RECOVERY_TIMER);
        row[5] = rd_u32(car, OFF_CAR_BOOST_PUSH_TICKS);
        row[6] = rd_u32(car, OFF_CAR_MASS_F);
        row[7] = rd_u32(car, OFF_CAR_GRAVITY_F);
        memcpy(row + 8, car + OFF_CAR_GROUND_Z, sizeof(double));
        memcpy(row + 10, car + OFF_CAR_PITCH, sizeof(double));
        memcpy(row + 12, car + OFF_CAR_ROLL, sizeof(double));
    }
#ifdef MCR_QA_CIRCUIT_SEASON
    if (g_fun_matches > 70U)
#endif
    oracle_append(&moon, QA_IO_DIR "\\circuit_moon.bin", contact, sizeof(contact));
#endif
    observe_circuit_pickups(coord);
    oracle_append(&file, QA_IO_DIR "\\circuit_ledger.bin", record, sizeof(record));
}
