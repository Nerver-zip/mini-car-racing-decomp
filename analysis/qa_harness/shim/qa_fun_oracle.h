/* Private Fun oracle v2. Include after the shim's globals and read helpers.
 * Little-endian records, decoded in fun_capture.py. No native pointers serve
 * as entity identities. Keep the old channels available for cross-checks. */
static uint32_t oracle_draws = 0U;
static uint32_t oracle_polls = 0U;
static uint32_t oracle_phase = 0U; /* setup, init, update, presentation */
static uint32_t oracle_bad = 0U;

static void oracle_append(HANDLE* stream, const char* path, const void* bytes, uint32_t size) {
    if (oracle_bad || !size) return;
    if (*stream == INVALID_HANDLE_VALUE)
        *stream = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    DWORD n = 0U;
    if (*stream == INVALID_HANDLE_VALUE || !WriteFile(*stream, bytes, size, &n, 0) || n != size) {
        oracle_bad = 1U;
        write_log_line("ERROR Fun oracle short write");
    }
}

static void oracle_rng(uint32_t kind, uint32_t site, uint32_t before, uint32_t count,
                       uint32_t after, uint32_t value) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    /* A two-launch circuit ledger spans the complete runout and shop.
     * g_call_seq stays at race one's exit value during the next allocation. */
#ifdef MCR_QA_CIRCUIT_LEDGER
    if (!g_circuit_ledger)
#endif
    if (!g_fun_oracle_end || (g_in_race && g_call_seq > g_fun_oracle_end)) return;
#if defined(MCR_QA_CIRCUIT_SEASON)
    /* The 80-race single-player journal passed eight million calls during
     * race 80. Records stream to disk, so this bound reserves no memory. */
    const uint32_t draw_limit = 16000000U;
#elif defined(MCR_QA_BATCH_DIAGNOSTICS)
    /* Keep every gameplay and cosmetic call. A ten-race Moon recording
     * alone can exceed one million draws before the final finish. */
    const uint32_t draw_limit = 8000000U;
#else
    const uint32_t draw_limit = 1000000U;
#endif
    if (oracle_draws >= draw_limit) {
        if (!oracle_bad) write_log_line("ERROR Fun oracle RNG overflow");
        oracle_bad = 1U;
        return;
    }
    /* The second allocation pass precedes hook_init_step. Its first X
     * sample starts the new setup phase while the old call count is live. */
    if (g_fun_second_end && g_fun_matches == 1U && site == 0x421b78U) oracle_phase = 0U;
    const uint32_t row[] = {oracle_draws++, oracle_phase, oracle_phase ? g_call_seq : 0U, kind, site,
                            before, count, after, value};
    oracle_append(&file, QA_IO_DIR "\\fun_oracle_rng.bin", row, sizeof(row));
}

/* 0 = before the coordinator initialization step, 1 = after it, 2 = post-update.
 * A dense, variable-length shot list preserves the manager's order. The full
 * world pool is in fun_rear_objects.bin, indexed by coordinator tick. */
static void oracle_checkpoint(const uint8_t* coord, uint32_t phase) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    if (!g_fun_oracle_end || g_call_seq > g_fun_oracle_end || !coord) return;
    const uint32_t cars = rd_u32(coord, g_command_trace ? 0x40ffcU : OFF_COORD_PARTICIPANTS);
    const uint8_t* manager = coord + 0x2dd4cU;
    const uint32_t shots = rd_u32(manager, 0x60b8U);
    if (!cars || cars > 8U || shots > 500U) {
        if (!oracle_bad) write_log_line("ERROR Fun oracle invalid roster or shot count");
        oracle_bad = 1U;
        return;
    }
    const uint32_t row[] = {0x324e5546U, phase, g_call_seq, rd_u32(coord, OFF_COORD_TICK),
        rd_u32(coord, OFF_COORD_RACE_TYPE), rd_u32(coord, OFF_COORD_COURSE_ID),
        rd_u32(coord, OFF_COORD_COUNTDOWN), cars, shots, oracle_draws,
        *(const uint32_t*)(uintptr_t)0x0046F1ECU, *(const uint32_t*)(uintptr_t)0x0046F1F0U,
        *(const uint32_t*)(uintptr_t)VA_GLOBAL_RNG_PTR, oracle_polls,
        current_active_mask(), lookup_p1_key_mask(g_sim_ticks), lookup_p2_key_mask(g_sim_ticks)};
    oracle_append(&file, QA_IO_DIR "\\fun_oracle.bin", row, sizeof(row));
    for (uint32_t i = 0U; i < cars; ++i) {
        const uint8_t* car = coord + OFF_COORD_CAR0 + i * COLLISION_CAR_STRIDE;
        oracle_append(&file, QA_IO_DIR "\\fun_oracle.bin", car + 0x6f8U, 0xbb8U - 0x6f8U);
    }
    oracle_append(&file, QA_IO_DIR "\\fun_oracle.bin", manager + 0x2f8U, shots * 48U);
}
