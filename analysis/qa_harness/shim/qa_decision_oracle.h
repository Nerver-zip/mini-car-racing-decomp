/* Read-only command boundary on the canonical 75df2508 build. Stream records
 * are private. Register and stack arguments are forwarded without conversion.
 * Only the low byte of the decision flag is defined (0x420230, 0x403870). */
typedef void (__thiscall *decision_fn)(void*, uint32_t);
typedef void (__thiscall *latch_fn)(void*, uint32_t, uint32_t, uint32_t);
static uint32_t command_seq;

/* COMMAND_TRACE=2 adds a separate controller channel, leaving the command
 * layout intact. Bind each snapshot to the corresponding decision row.
 * Do not follow route, target or equipment pointers in the recorder. */
static void controller_record(const uint8_t* state, uint32_t after) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    if (g_command_trace != 2U || !g_race_coord || !g_in_race || g_call_seq > g_fun_oracle_end) return;
    const uint32_t row[] = {0x31555043U, command_seq - 1U, after, g_call_seq, oracle_phase};
    oracle_append(&file, QA_IO_DIR "\\controller.bin", row, sizeof(row));
    oracle_append(&file, QA_IO_DIR "\\controller.bin", state, 0x23cU);
}

static void command_record(const uint8_t* car, uint32_t site, uint32_t after,
                           uint32_t steer, uint32_t throttle, uint32_t buttons, uint32_t fresh) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    if (!g_race_coord || !g_in_race || g_call_seq > g_fun_oracle_end) return;
    const uint8_t* coord = g_race_coord;
    const uint32_t count = rd_u32(coord, 0x40ffcU);
    const uintptr_t offset = (uintptr_t)car - (uintptr_t)(coord + OFF_COORD_CAR0);
    const uint32_t slot = offset / COLLISION_CAR_STRIDE;
    if (count > 8U || slot >= count || offset % COLLISION_CAR_STRIDE || command_seq >= 200000U) {
        if (!oracle_bad) write_log_line("ERROR invalid command span or driver");
        oracle_bad = 1U;
        return;
    }
    const uint32_t row[] = {
        command_seq++, oracle_phase, g_call_seq, rd_u32(coord, OFF_COORD_TICK),
        count, rd_u32(coord, OFF_COORD_PARTICIPANTS), slot, rd_u32(coord, 0x2af9cU + slot*4U),
        site, after, steer, throttle, buttons, fresh, oracle_draws
    };
    oracle_append(&file, QA_IO_DIR "\\commands.bin", row, sizeof(row));
    oracle_append(&file, QA_IO_DIR "\\commands.bin", car + 0x6f8U, 0xbb8U - 0x6f8U);
}

static void __fastcall observe_decision(void* self, uint32_t unused, uint32_t fresh) {
    (void)unused;
    const uint8_t* state = self;
    const uint8_t* car = (const uint8_t*)(uintptr_t)rd_u32(state, 0x150U);
    command_record(car, 0x420250U, 0, rd_u32(state, 0x164U), rd_u32(state, 0x168U),
                   rd_u32(state, 0x16cU), fresh & 255U);
    controller_record(state, 0);
    ((decision_fn)(uintptr_t)0x403870U)(self, fresh);
    command_record(car, 0x420250U, 1, rd_u32(state, 0x164U), rd_u32(state, 0x168U),
                   rd_u32(state, 0x16cU), fresh & 255U);
    controller_record(state, 1);
}

static void __fastcall observe_latch(void* car, uint32_t unused, uint32_t steer,
                                    uint32_t throttle, uint32_t buttons) {
    (void)unused;
    const uint32_t site = (uint32_t)(uintptr_t)__builtin_return_address(0) - 5U;
    command_record(car, site, 0, steer, throttle, buttons, 0);
    ((latch_fn)(uintptr_t)0x40d2b0U)(car, steer, throttle, buttons);
    command_record(car, site, 1, steer, throttle, buttons, 0);
}
