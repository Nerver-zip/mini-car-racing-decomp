/* Paired-only observer for the network loop at RVA 0x1f3d0. No offline
 * scenario parser, virtual time, state preparation or rendering hooks. */
static HANDLE paired_file;
static uint8_t paired_script[65537];
static DWORD paired_length;
static volatile uint32_t paired_mask, paired_polls;
static uint32_t paired_round, paired_age, paired_waits, paired_frames;
static BOOL paired_pad;

#ifdef MCR_QA_PAIRED_OBJECTIVES
static HANDLE paired_goals;

/* Additional read-only projection for Fun only. See FUN-MODE-RULE-STATIC.
 * No pointer values. The LNP3 header and frame layout stay unchanged. */
static void paired_objectives(const uint8_t* c) {
    /* 0x422d5f skips position initialization in Deathmatch.
     * +41458 is defined at 0x420820 on Keep acquisition only. */
    uint32_t variant = rd_u32(c, 0x4143cU);
    uint32_t owner = rd_u32(c, 0x41440U);
    uint32_t row[] = {
        paired_round, rd_u32(c, OFF_COORD_TICK), variant,
        rd_u32(c, 0x41438U), rd_u32(c, 0x414b8U), rd_u32(c, 0x414bcU),
        owner, variant ? rd_u32(c, 0x41444U) : 0, variant ? rd_u32(c, 0x41448U) : 0,
        variant ? rd_u32(c, 0x4144cU) : 0,
        variant == 2 && owner < 8 ? rd_u32(c, 0x41458U) : 0
    };
    DWORD written = 0;
    if (!WriteFile(paired_goals, row, sizeof(row), &written, 0) || written != sizeof(row))
        ExitProcess(84);
}
#endif

/* Optional feedback pilot. Only the same keyboard bits as the static
 * schedule are accepted, with no addresses or game-state commands. */
static uint32_t paired_read_pad(void) {
    char value[3];
    DWORD size = read_whole_file("O:\\pad.bin", value, sizeof(value));
    if (size != 1U || ((uint8_t)value[0] & ~0x4fU)) ExitProcess(83);
    return (uint8_t)value[0];
}

static void paired_keys(uint8_t* keys) {
    ++paired_polls;
    uint32_t mask = paired_mask;
    if (mask & QA_KEY_UP) keys[DIK_UP] = 0x80U;
    if (mask & QA_KEY_DOWN) keys[DIK_DOWN] = 0x80U;
    if (mask & QA_KEY_LEFT) keys[DIK_LEFT] = 0x80U;
    if (mask & QA_KEY_RIGHT) keys[DIK_RIGHT] = 0x80U;
    if (mask & QA_KEY_FRONT1) keys[DIK_LCONTROL] = 0x80U;
    if (GetAsyncKeyState(0x1B) & 0x8000) keys[DIK_ESCAPE] = 0x80U;
    if (GetAsyncKeyState(0x0D) & 0x8000) keys[DIK_RETURN] = 0x80U;
}

#ifdef MCR_QA_PAIRED_DELIVERY
static HANDLE paired_delivery;
static uint32_t delivery_index, delivered, retired;

/* 0x4480ea calls the queue reader while the caller owns +cad0 on
 * return. Observe only which of the eight rows would pass 0x448105..11e.
 * Do not copy the group's payload. Flush after the caller releases +cad0. */
static const uint8_t* __fastcall paired_group(void* queue) {
    typedef const uint8_t* (__thiscall *Reader)(void*);
    const uint8_t* group = ((Reader)(uintptr_t)0x4355b0U)(queue);
    delivered = retired = 0;
    if (group) {
        for (uint32_t i = 0; i < 8U; ++i) {
            const uint8_t* row = group + 101U * i;
            if (row[0] && row[1] == 4U) {
                if (row[2] == 0xffU) retired |= 1U << i;
                else delivered |= 1U << i;
            }
        }
    }
    return group;
}
#endif

static char __fastcall paired_poll(void* manager) {
    char result = ((fn_coord_bool_t)(uintptr_t)0x4480e0U)(manager);
    if (!result) ++paired_waits;
#ifdef MCR_QA_PAIRED_DELIVERY
    else {
        uint32_t row[] = {paired_round, 4U * delivery_index++, delivered, retired};
        DWORD written;
        if (!WriteFile(paired_delivery, row, sizeof(row), &written, 0) || written != sizeof(row))
            ExitProcess(85);
    }
#endif
    return result;
}

static char __fastcall paired_step(void* coord) {
    const uint8_t* c = (const uint8_t*)coord;
    char result = ((fn_coord_bool_t)(uintptr_t)TARGET_LOOP_STEP)(coord);
    uint32_t count = rd_u32(c, 0x40ffcU);
    if (count > 8U || ++paired_frames > 120000U) ExitProcess(81);
    /* Only semantic fields, no process addresses. Each car row follows the
     * engine's participant index, independent of camera or input ownership. */
    uint32_t words[16 + 8 * 40] = {
        paired_round, rd_u32(c, OFF_COORD_TICK), GetTickCount(), paired_polls,
        rd_u32(c, OFF_COORD_RACE_TYPE), rd_u32(c, OFF_COORD_COURSE_ID),
        rd_u32(c, OFF_COORD_COUNTDOWN), count, paired_mask, paired_waits,
        *(const uint32_t*)(uintptr_t)VA_GLOBAL_RNG_PTR, (uint8_t)result,
        *(const uint32_t*)(uintptr_t)0x46f1ecU,
        *(const uint32_t*)(uintptr_t)0x46f1f0U,
        rd_u32(c, 0x41058U), rd_u32(c, 0x41014U)
    };
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* car = c + OFF_COORD_CAR0 + 0xbb8U * i;
        uint32_t* w = words + 16 + i * 40;
        memcpy(w, car + OFF_CAR_POS_X, 16);
        memcpy(w + 4, car + OFF_CAR_PLANAR_VX, 16);
        memcpy(w + 8, car + OFF_CAR_YAW, 8);
        w[10] = rd_u32(car, OFF_CAR_STEER_TARGET);
        w[11] = rd_u32(car, OFF_CAR_THROT_TARGET);
        w[12] = rd_u32(car, OFF_CAR_DRIVER_BUTTONS);
        w[13] = rd_u32(car, OFF_CAR_HEALTH);
        w[14] = rd_u32(c, 0x41018U + i * 4);
        w[15] = rd_u32(c, 0x41038U + i * 4);
        /* Same semantic counters as qa_circuit_ledger.h. Exclude the
         * process-local segment pointer and the camera-specific sound. */
        w[16] = rd_u8(car, 0x795U);
        w[17] = rd_u32(car, 0xac4U);
        w[18] = rd_u32(car, 0xad4U);
        w[19] = rd_u32(car, 0xaccU);
        w[20] = rd_u32(car, 0xaf4U);
        w[21] = rd_u32(car, 0x988U);
        w[22] = rd_u32(car, 0xb00U);
        w[23] = rd_u32(car, 0x980U);
        w[24] = rd_u32(car, 0x984U);
        w[25] = rd_u32(car, 0x990U);
        w[26] = rd_u8(car, 0xad0U);
        w[27] = rd_u8(car, 0xad3U);
        memcpy(w + 28, car + 0xb38U, 8 * sizeof(uint32_t));
        memcpy(w + 36, car + OFF_CAR_POS_X + 16U, 8);
        memcpy(w + 38, car + OFF_CAR_PLANAR_VX + 16U, 8);
    }
#ifdef MCR_QA_PAIRED_OBJECTIVES
    paired_objectives(c);
#endif
    DWORD written;
    if (!WriteFile(paired_file, words, sizeof(words), &written, 0) ||
        written != sizeof(words)) ExitProcess(82);
    if (!result || is_countdown_frozen(c))
        paired_mask = 0;
    else if (paired_pad) {
        if ((words[1] & 3U) == 3U) paired_mask = paired_read_pad();
    } else if (paired_age < paired_length)
        paired_mask = paired_script[paired_age++];
    else paired_mask = 0;
    return result;
}

static char __fastcall paired_begin(void* coord) {
    char value[3];
    paired_pad = read_whole_file("O:\\pad.bin", value, sizeof(value)) != 0;
    ++paired_round;
#ifdef MCR_QA_PAIRED_DELIVERY
    delivery_index = 0;
#endif
    paired_age = paired_waits = paired_mask = 0;
    return paired_step(coord);
}

static BOOL paired_install(void) {
    const HookSite sites[] = {
#ifdef MCR_QA_PAIRED_DELIVERY
        {"network_group", 0x4480eaU, 0x4355b0U, (void*)paired_group},
#endif
        {"network_init", 0x41f4f3U, TARGET_LOOP_STEP, (void*)paired_begin},
        {"network_poll", 0x41f62aU, 0x4480e0U, (void*)paired_poll},
        {"network_step", 0x41f6edU, TARGET_LOOP_STEP, (void*)paired_step}
    };
    paired_length = read_whole_file("O:\\keys.bin", (char*)paired_script, sizeof(paired_script));
    if (!paired_length || paired_length == sizeof(paired_script) - 1U) return FALSE;
    for (uint32_t i = 0; i < paired_length; ++i)
        if (paired_script[i] & ~0x4fU) return FALSE;
    for (unsigned i = 0; i < sizeof(sites) / sizeof(*sites); ++i) {
        const uint8_t* insn = (const uint8_t*)(uintptr_t)sites[i].call_va;
        if (insn[0] != 0xe8U ||
            sites[i].call_va + 5U + rd_u32(insn, 1) != sites[i].expected_target)
            return FALSE;
    }
    for (unsigned i = 0; i < sizeof(sites) / sizeof(*sites); ++i) {
        uint8_t* insn = (uint8_t*)(uintptr_t)sites[i].call_va;
        DWORD old, unused;
        uint32_t displacement = (uintptr_t)sites[i].hook_fn - sites[i].call_va - 5U;
        if (!VirtualProtect(insn, 5, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
        memcpy(insn + 1, &displacement, 4);
        if (!VirtualProtect(insn, 5, old, &unused)) return FALSE;
    }
    paired_file = CreateFileA("O:\\lan.bin", GENERIC_WRITE, FILE_SHARE_READ, 0,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    DWORD written;
#ifdef MCR_QA_PAIRED_OBJECTIVES
    paired_goals = CreateFileA("O:\\goals.bin", GENERIC_WRITE, FILE_SHARE_READ, 0,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (paired_goals == INVALID_HANDLE_VALUE ||
        !WriteFile(paired_goals, "LNF2", 4, &written, 0) || written != 4)
        return FALSE;
#endif
#ifdef MCR_QA_PAIRED_DELIVERY
    paired_delivery = CreateFileA("O:\\delivery.bin", GENERIC_WRITE, FILE_SHARE_READ, 0,
                                  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (paired_delivery == INVALID_HANDLE_VALUE ||
        !WriteFile(paired_delivery, "LND1", 4, &written, 0) || written != 4)
        return FALSE;
#endif
    return paired_file != INVALID_HANDLE_VALUE &&
           WriteFile(paired_file, "LNP3", 4, &written, 0) && written == 4;
}
