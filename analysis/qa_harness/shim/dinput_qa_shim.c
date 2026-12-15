/*
 * Freestanding 32-bit dinput.dll QA shim for canonical AsphaltDuell.exe
 * (SHA-256 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af).
 *
 * Provides deterministic 120 Hz virtual timing, fail-closed .text callsite hooks,
 * DirectInput keyboard state injection, 512-byte telemetry streaming,
 * pre-HUD 640x460 RGB565 frame capture, and interactive chunked stepping.
 */

#include <stdint.h>
#include "qa_telemetry.h"

/* Minimal Win32 types and constants (freestanding, no <windows.h> / CRT). */
typedef int BOOL;
typedef uint32_t DWORD;
typedef uint16_t WORD;
typedef uint8_t BYTE;
typedef int32_t LONG;
typedef int32_t HRESULT;
typedef void* HANDLE;
typedef void* HWND;
typedef void* HINSTANCE;
typedef void* LPVOID;
typedef const char* LPCSTR;
typedef char* LPSTR;

#define TRUE 1
#define FALSE 0
#define INVALID_HANDLE_VALUE ((HANDLE)(uintptr_t)-1)

#define PAGE_EXECUTE_READWRITE 0x40U
#define GENERIC_READ           0x80000000U
#define GENERIC_WRITE          0x40000000U
#define FILE_SHARE_READ        0x00000001U
#define FILE_SHARE_WRITE       0x00000002U
#define CREATE_ALWAYS          2U
#define OPEN_EXISTING          3U
#define FILE_ATTRIBUTE_NORMAL  0x00000080U
#define INVALID_FILE_ATTRIBUTES 0xFFFFFFFFU
#define MOVEFILE_REPLACE_EXISTING 0x1U
#define PM_REMOVE              0x0001U

#define DI_OK                  ((HRESULT)0x00000000L)
#define E_NOINTERFACE          ((HRESULT)0x80004002L)
#define E_NOTIMPL              ((HRESULT)0x80004001L)
#define E_POINTER              ((HRESULT)0x80004003L)

/* DirectInput keyboard scan codes (set 1) verified in FUN_0042a022 / default config. */
#define DIK_ESCAPE 0x01U
#define DIK_Q      0x10U
#define DIK_W      0x11U
#define DIK_R      0x13U
#define DIK_RETURN 0x1CU
#define DIK_LCONTROL 0x1DU
#define DIK_LMENU 0x38U
#define DIK_SPACE  0x39U
#define DIK_UP     0xC8U
#define DIK_LEFT   0xCBU
#define DIK_RIGHT  0xCDU
#define DIK_DOWN   0xD0U
/* Driver 1 seeded bindings (fun_duel_run.py P1_ISOLATED_BINDINGS). */
#define DIK_A      0x1EU
#define DIK_S      0x1FU
#define DIK_D      0x20U
#define DIK_Z      0x2CU
#define DIK_X      0x2DU
#define DIK_U      0x16U
#define DIK_I      0x17U
#define DIK_O      0x18U
#define DIK_J      0x24U
#define DIK_K      0x25U
#define DIK_L      0x26U

/* Canonical AsphaltDuell.exe (75df2508...) VAs verified via objdump. */
#define VA_GLOBAL_ENGINE_PTR 0x0046F164U
#define VA_GLOBAL_RNG_PTR    0x00470C4CU

#define OFF_ENGINE_DDRAW_MGR     0x0BFB8U
#define OFF_ENGINE_WINDOW_STATE  0x0C5CCU

#define OFF_COORD_TICK           0x016D4U
#define OFF_COORD_RACE_TYPE      0x016D8U
#define OFF_COORD_INPUT_MGR      0x2341CU
#define OFF_COORD_CAR0           0x234B8U
#define OFF_COORD_PARTICIPANTS   0x41000U
#define OFF_COORD_COUNTDOWN      0x41078U
#define OFF_COORD_COURSE_ID      0x414B0U
#define OFF_COORD_LAP_TOTAL      0x41420U
#define OFF_CAR_LAP_TOTAL        0x00AC8U

#define OFF_DDRAW_CAM_X          0x003D8U
#define OFF_DDRAW_CAM_Y          0x003E8U

#define OFF_CAR_POS_X            0x006F8U
#define OFF_CAR_POS_Y            0x00700U
#define OFF_CAR_POS_Z            0x00708U
#define OFF_CAR_VEL_X            0x00710U
#define OFF_CAR_VEL_Y            0x00718U
/* The +0x710/+0x718/+0x720 triple carries decaying seed values; the motion
 * vertical velocity (gravity 0x408dbb, landing transform 0x40a439) is
 * +0x748. */
#define OFF_CAR_VEL_Z            0x00748U
#define OFF_CAR_SPEED            0x00730U
#define OFF_CAR_PLANAR_VX        0x00738U
#define OFF_CAR_PLANAR_VY        0x00740U
#define OFF_CAR_FWD_X            0x00750U
#define OFF_CAR_FWD_Y            0x00758U
#define OFF_CAR_FWD_Z            0x00760U
#define OFF_CAR_YAW              0x00770U
#define OFF_CAR_VISUAL_STEER     0x00778U
#define OFF_CAR_PITCH            0x00780U
#define OFF_CAR_ROLL             0x00788U
#define OFF_CAR_WHEEL_SPIN       0x00790U
#define OFF_CAR_ACTIVE           0x00795U
#define OFF_CAR_ON_GROUND        0x007A5U
#define OFF_CAR_GROUND_Z         0x007B0U
#define OFF_CAR_SURFACE_LAYER    0x007B8U
#define OFF_CAR_CAMERA_CENTER    0x007DCU
#define OFF_CAR_HALF_EXTENT      0x0080CU
#define OFF_CAR_RECOVERY_TIMER   0x00878U
#define OFF_CAR_STEER_SMOOTHED   0x00894U
#define OFF_CAR_THROT_SMOOTHED   0x00898U
#define OFF_CAR_DRIVER_BUTTONS   0x0089CU
#define OFF_CAR_STEER_TARGET     0x008A8U
#define OFF_CAR_SLIDING          0x008B0U
#define OFF_CAR_GRIP_STATE       0x008B4U
#define OFF_CAR_GRIP_PREV        0x008B5U
#define OFF_CAR_INV_HZ           0x008B8U
#define OFF_CAR_BOOSTER_TIMER    0x00874U
#define OFF_CAR_BOOST_PUSH_TICKS 0x00A54U
/* v2 diagnostic movement/slope inputs (qa_telemetry.h). */
#define OFF_CAR_SLOPE_MAG        0x008ACU
#define OFF_CAR_SLOPE_AZ         0x008B0U
#define OFF_CAR_GRAVITY_F        0x008C0U
#define OFF_CAR_MASS_F           0x008BCU
#define OFF_CAR_BASE_ACCEL       0x00868U
#define OFF_CAR_LAT_THRESHOLD    0x00860U
#define OFF_CAR_K_DRAG           0x00850U
#define OFF_CAR_K_ROLL           0x00858U
#define OFF_CAR_TOP_SPEED2       0x00848U
#define OFF_CAR_STEER_SENS       0x0086CU
#define OFF_CAR_NOMINAL          0x00AA8U
#define OFF_CAR_DT_SCALE         0x008A4U
#define OFF_CAR_MINI_PUSH_AMP    0x00870U
#define OFF_CAR_SLIP_RATIO       0x00A00U
#define OFF_CAR_LAT_ACCEL        0x00B88U
#define OFF_CAR_WALL_DRAG_TIMER  0x008F8U
#define OFF_CAR_SURFACE_INDEX    0x007C8U
#define OFF_CAR_SKID_MODE        0x00970U
#define OFF_CAR_SKID_COUNTER     0x00978U
#define OFF_CAR_OIL_SPIN_ACTIVE  0x00888U
#define OFF_CAR_OIL_SPIN_TIMER   0x00890U
#define OFF_CAR_MAX_HEALTH       0x00904U
#define OFF_CAR_HEALTH           0x00908U
#define OFF_CAR_COMPLETED_LAPS   0x00AC4U
#define OFF_CAR_CROSSED_START    0x00AD1U
#define OFF_CAR_RACE_TICKS       0x00AE8U
#define OFF_CAR_SKID_PHASES      0x00B31U
#define OFF_CAR_FACE_ID          0x00B60U
#define OFF_CAR_GROUND_FACE_IDX  0x00B64U
#define OFF_CAR_THROT_TARGET     0x00B78U

#define TARGET_LOOP_STEP     0x004201B0U
#define TARGET_LOOP_RENDER   0x004215C0U
#define TARGET_MSG_PUMP      0x00426870U
#define TARGET_GET_CLOCK_MS  0x00426D30U
#define TARGET_SCENE_UNLOCK  0x00441680U
#define TARGET_HUD_UNLOCK    0x00441680U
#define TARGET_INPUT_POLL    0x00447F50U
/* x87 cos/sin/st helper entries called from FUN_00408590. */
#define TARGET_TRIG_COS      0x00452800U
#define TARGET_TRIG_SQRT     0x004528B0U
/* FUN_00413e40: prepares projected face records from transformed vertices. */
#define TARGET_FACE_PREP     0x00413E40U
/* FUN_00414140: sorts the prepared visible faces after FUN_00413e40. */
#define TARGET_FACE_SORT     0x00414140U
/* FUN_004148e0: flat-color face rasterizer called from FUN_00413df0. */
#define TARGET_FLAT_FACE     0x004148E0U
/* FUN_00401120: type-1 run-coded sprite blitter. */
#define TARGET_SPRITE_BLIT   0x00401120U
/* Machine-gun subtype-3 tracer: course-run routine FUN_00437750 (call site 0x424400). */
#define TARGET_LINE_RUN      0x00437750U
#define TARGET_LINE_DDA      0x004377A0U
#define TARGET_AUDIO_ENQUEUE 0x00443E10U
#ifndef FILE_APPEND_DATA
#define FILE_APPEND_DATA     0x0004U
#endif
#ifndef OPEN_ALWAYS
#define OPEN_ALWAYS          4U
#endif

typedef struct MSG_MIN {
    HWND hwnd;
    DWORD message;
    DWORD wParam;
    DWORD lParam;
    DWORD time;
    int32_t pt_x;
    int32_t pt_y;
} MSG_MIN;

/* Kernel32 / User32 stdcall imports resolved via .def import libraries. */
__declspec(dllimport) BOOL __stdcall CloseHandle(HANDLE hObject);
__declspec(dllimport) BOOL __stdcall CreateDirectoryA(LPCSTR lpPathName, LPVOID lpSecurityAttributes);
__declspec(dllimport) HANDLE __stdcall CreateFileA(
    LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode, LPVOID lpSecurityAttributes,
    DWORD dwCreationDisposition, DWORD dwFlagsAndAttributes, HANDLE hTemplateFile);
__declspec(dllimport) BOOL __stdcall DeleteFileA(LPCSTR lpFileName);
__declspec(dllimport) DWORD __stdcall GetEnvironmentVariableA(LPCSTR lpName, LPSTR lpBuffer, DWORD nSize);
__declspec(dllimport) BOOL __stdcall DisableThreadLibraryCalls(HINSTANCE hLibModule);
__declspec(dllimport) void __stdcall ExitProcess(DWORD uExitCode);
__declspec(dllimport) BOOL __stdcall FlushFileBuffers(HANDLE hFile);
__declspec(dllimport) DWORD __stdcall GetFileAttributesA(LPCSTR lpFileName);
__declspec(dllimport) DWORD __stdcall GetTickCount(void);
__declspec(dllimport) void __stdcall GetSystemTimeAsFileTime(void* file_time);
__declspec(dllimport) BOOL __stdcall MoveFileExA(LPCSTR lpExistingFileName, LPCSTR lpNewFileName, DWORD dwFlags);
__declspec(dllimport) BOOL __stdcall ReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nNumberOfBytesToRead, DWORD* lpNumberOfBytesRead, LPVOID lpOverlapped);
__declspec(dllimport) BOOL __stdcall ReadProcessMemory(HANDLE process, const void* address, void* buffer, DWORD size, DWORD* bytes_read);
__declspec(dllimport) void __stdcall Sleep(DWORD dwMilliseconds);
__declspec(dllimport) BOOL __stdcall VirtualProtect(LPVOID lpAddress, DWORD dwSize, DWORD flNewProtect, DWORD* lpflOldProtect);
__declspec(dllimport) BOOL __stdcall WriteFile(HANDLE hFile, const void* lpBuffer, DWORD nNumberOfBytesToWrite, DWORD* lpNumberOfBytesWritten, LPVOID lpOverlapped);

__declspec(dllimport) DWORD __stdcall DispatchMessageA(const MSG_MIN* lpMsg);
__declspec(dllimport) int16_t __stdcall GetAsyncKeyState(int vKey);
__declspec(dllimport) BOOL __stdcall PeekMessageA(MSG_MIN* lpMsg, HWND hWnd, DWORD wMsgFilterMin, DWORD wMsgFilterMax, DWORD wRemoveMsg);
__declspec(dllimport) BOOL __stdcall TranslateMessage(const MSG_MIN* lpMsg);

/* Provide freestanding CRT markers/helpers so lld-link needs zero external CRT. */
int _fltused = 1;

void* __cdecl memset(void* dst, int val, unsigned int n) {
    uint8_t* p = (uint8_t*)dst;
    for (unsigned int i = 0; i < n; ++i) {
        p[i] = (uint8_t)val;
    }
    return dst;
}

void* __cdecl memcpy(void* dst, const void* src, unsigned int n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (unsigned int i = 0; i < n; ++i) {
        d[i] = s[i];
    }
    return dst;
}

/* Safe typed unaligned memory readers over canonical VAs. */
static inline const uint8_t* read_ptr(uint32_t va) {
    return *(const uint8_t* const*)(uintptr_t)va;
}
static inline int8_t rd_i8(const uint8_t* p, uint32_t off) {
    return *(const int8_t*)(p + off);
}
static inline uint8_t rd_u8(const uint8_t* p, uint32_t off) {
    return *(const uint8_t*)(p + off);
}
static inline int32_t rd_i32(const uint8_t* p, uint32_t off) {
    int32_t v;
    memcpy(&v, p + off, sizeof(v));
    return v;
}
static inline uint32_t rd_u32(const uint8_t* p, uint32_t off) {
    uint32_t v;
    memcpy(&v, p + off, sizeof(v));
    return v;
}
static inline float rd_f32(const uint8_t* p, uint32_t off) {
    float v;
    memcpy(&v, p + off, sizeof(v));
    return v;
}
static inline double rd_f64(const uint8_t* p, uint32_t off) {
    double v;
    memcpy(&v, p + off, sizeof(v));
    return v;
}

/* Small freestanding string/number helpers (no CRT). */
static unsigned int c_strlen(const char* s) {
    unsigned int n = 0;
    while (s[n]) ++n;
    return n;
}

static int c_streq(const char* a, const char* b) {
    unsigned int i = 0;
    while (a[i] && b[i]) {
        if (a[i] != b[i]) return 0;
        ++i;
    }
    return a[i] == b[i];
}

static uint32_t parse_u32(const char* s, const char** endp) {
    uint32_t v = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
        while (*s) {
            uint32_t d;
            if (*s >= '0' && *s <= '9') d = (uint32_t)(*s - '0');
            else if (*s >= 'a' && *s <= 'f') d = (uint32_t)(*s - 'a' + 10);
            else if (*s >= 'A' && *s <= 'F') d = (uint32_t)(*s - 'A' + 10);
            else break;
            v = (v << 4) | d;
            ++s;
        }
    } else {
        while (*s >= '0' && *s <= '9') {
            v = v * 10U + (uint32_t)(*s - '0');
            ++s;
        }
    }
    if (endp) *endp = s;
    return v;
}

static char* append_str(char* p, const char* s) {
    while (*s) *p++ = *s++;
    return p;
}

static char* append_u32(char* p, uint32_t v) {
    char tmp[16];
    int n = 0;
    if (v == 0) {
        *p++ = '0';
        return p;
    }
    while (v > 0 && n < 16) {
        tmp[n++] = (char)('0' + (v % 10U));
        v /= 10U;
    }
    while (n > 0) *p++ = tmp[--n];
    return p;
}

static char* append_u32_pad6(char* p, uint32_t v) {
    char tmp[6];
    for (int i = 5; i >= 0; --i) {
        tmp[i] = (char)('0' + (v % 10U));
        v /= 10U;
    }
    for (int i = 0; i < 6; ++i) *p++ = tmp[i];
    return p;
}

static char* append_hex32(char* p, uint32_t v) {
    *p++ = '0';
    *p++ = 'x';
    for (int shift = 28; shift >= 0; shift -= 4) {
        uint32_t nib = (v >> shift) & 0xFU;
        *p++ = (char)(nib < 10 ? ('0' + nib) : ('a' + nib - 10));
    }
    return p;
}

/* Format double as signed micro-units/fixed 6 decimal places without %f CRT. */
static char* append_f64_6(char* p, double val) {
    if (val != val) return append_str(p, "nan");
    if (val < 0.0) {
        *p++ = '-';
        val = -val;
    }
    if (val > 4000000000.0) return append_str(p, "inf");
    uint32_t whole = (uint32_t)val;
    double rem = (val - (double)whole) * 1000000.0 + 0.5;
    uint32_t frac = (uint32_t)rem;
    if (frac >= 1000000U) {
        ++whole;
        frac -= 1000000U;
    }
    p = append_u32(p, whole);
    *p++ = '.';
    char tmp[6];
    for (int i = 5; i >= 0; --i) {
        tmp[i] = (char)('0' + (frac % 10U));
        frac /= 10U;
    }
    for (int i = 0; i < 6; ++i) *p++ = tmp[i];
    return p;
}

static char* append_i32(char* p, int32_t v) {
    if (v < 0) {
        *p++ = '-';
        uint32_t uv = (uint32_t)(-(v + 1)) + 1U;
        return append_u32(p, uv);
    }
    return append_u32(p, (uint32_t)v);
}

/* IO paths inside isolated Wine drive_c/qa-io. */
#define QA_IO_DIR          "C:\\qa-io"
#define QA_FRAMES_DIR      "C:\\qa-io\\frames"
/* Post-HUD frames (full 640x480 back buffer after FUN_0043c390). */
#define QA_FRAMES_FULL_DIR "C:\\qa-io\\frames_full"
#define QA_CONFIG_PATH     "C:\\qa-io\\config.txt"
#define QA_LOG_PATH        "C:\\qa-io\\shim.log"
#define QA_TELEM_PATH      "C:\\qa-io\\telemetry.bin"
#define QA_SF_TRACE_TMP    "C:\\qa-io\\sf_trace.tmp"
#define QA_SF_TRACE_PATH   "C:\\qa-io\\sf_trace.txt"
#define QA_STEP_STATE_TMP  "C:\\qa-io\\step_state.tmp"
#define QA_STEP_STATE_PATH "C:\\qa-io\\step_state.txt"
#define QA_STEP_CMD_PATH   "C:\\qa-io\\step_cmd.txt"

typedef struct QaKeySpan {
    uint32_t start_tick;
    uint32_t end_tick; /* exclusive */
    uint16_t mask;  /* QA_KEY_* bits; bit 8 (QA_KEY_EXTRA) is read for driver 0 only */
} QaKeySpan;

#define MAX_KEY_SPANS     4096U
#define MAX_CAPTURE_TICKS 512U
#define MAX_FUN_TRACE_ROWS 12000U

enum QaMode {
    QA_MODE_DISABLED = 0,
    QA_MODE_BATCH = 1,
    QA_MODE_INTERACTIVE = 2
};

/* Global shim state (BSS-initialized cleanly on DLL load). */
static uint32_t g_mode = QA_MODE_DISABLED;
static uint32_t g_max_sim_ticks = 720U;
static uint32_t g_max_total_steps = 8000U;
static uint32_t g_render_stride = 1U;
static uint32_t g_capture_every = 0U;
static uint32_t g_exit_on_done = 1U;
static uint32_t g_pause_at_start = 1U;
static uint32_t g_allow_false_start = 0U;

static QaKeySpan g_key_spans[MAX_KEY_SPANS];
static uint32_t  g_num_key_spans = 0U;
/* Research-only scripted input for driver 1 (config key P1KEY=start:end:mask,
 * batch mode). The same QA_KEY_* masks as KEY; they reach the game only as the
 * keys driver 1's seeded bindings use (W/A/S/D steering, Z front 1, X rear), so
 * driver 0's arrow input is unaffected. Empty by default: driver 1 is parked. */
static QaKeySpan g_p1_key_spans[MAX_KEY_SPANS];
static uint32_t  g_num_p1_key_spans = 0U;
/* Research-only scripted input for driver 2 (config key P2KEY=start:end:mask, batch
 * mode). Driver 2 reads its seeded bindings: DIK I (up), J (left), K (down), L (right),
 * U (front 1) and O (rear). No other driver reads these codes. Empty by default. */
static QaKeySpan g_p2_key_spans[MAX_KEY_SPANS];
static uint32_t  g_num_p2_key_spans = 0U;
static uint32_t  g_capture_ticks[MAX_CAPTURE_TICKS];
static uint32_t  g_num_capture_ticks = 0U;

static HANDLE g_log_handle = INVALID_HANDLE_VALUE;
static HANDLE g_telem_handle = INVALID_HANDLE_VALUE;

static int      g_hooks_installed = 0;
static int      g_in_race = 0;
static int g_menu_keys = 0;
static uint32_t g_base_ms = 10000U;
static uint32_t g_virt_ms = 10000U;
static uint32_t g_call_seq = 0U;
static uint32_t g_sim_ticks = 0U;
static uint32_t g_pending_frame_sim_tick = 0xFFFFFFFFU;
static uint32_t g_captured_this_step = 0U;
static int      g_has_last_record = 0;
static QaTelemetryRecord g_last_record;
static uint8_t  g_last_driver_steer_i8 = 0U;
static uint8_t  g_last_driver_throt_i8 = 0U;
static const uint8_t* g_race_coord = 0;
static uint32_t g_step_rec_sim_tick = 0xFFFFFFFFU;
static uint32_t g_dumped_hud = 0U;
/* Research-only destruction scene/atlas dump (SCENE_DUMP=1 in config.txt). */
static uint32_t g_scene_dump = 0U;
/* Research-only smoke quad records (SMOKE_DUMP=1 in config.txt). */
static uint32_t g_smoke_dump = 0U;
/* Opt-in read-only subtype-4 projectile renderer snapshot. */
static uint32_t g_fun_weapon_visual_trace = 0U;
static uint32_t g_fun_weapon_visual_pixels = 0U;
static uint32_t g_fun_weapon_visual_visibility = 0U;
static uint32_t g_fun_scene_order_trace = 0U;
static uint32_t g_fun_shadow_pixels = 0U;
static uint32_t g_fun_swarmer_mesh_pixels = 0U;
static uint32_t g_fun_missile_mesh_pixels = 0U;
static uint32_t g_fun_car_mesh_pixels = 0U;
static uint32_t g_fun_swarmer_order_trace = 0U;
static uint32_t g_fun_swarmer_shadow_pixels = 0U;
static uint32_t g_fun_swarmer_smoke_pixels = 0U;
static uint32_t g_fun_sprite_pixels = 0U;
/* FUN_LINE_PIXELS=1: record the machine-gun line object and before/after raster (research). */
static uint32_t g_fun_line_pixels = 0U;
/* FUN_SCENE_BUCKETS=1: after the render of each captured tick, dump the scene bucket records
 * and the draw-list chain (research; read-only, see dump_scene_buckets). */
static uint32_t g_fun_scene_buckets = 0U;
static uint32_t g_fun_fireball_pixels = 0U;
static uint32_t g_fun_car_effect_pixels = 0U;
static uint32_t g_fun_hit_effect_pixels = 0U;
static uint32_t g_fun_car_effect_state = 0U;
static uint32_t g_fun_sprite_visibility = 0U;
/* FUN_REAR_SPRITE_PIXELS=1 (research, needs SCENE_DUMP=1): capture every type-1 blit whose
 * sprite object is a rear-object bank (scene slots 4..8: mine, oil, glue, EMP mine, cluster).
 * fun_rear_sprite_pixels.bin: head {tick, pitch, 220, flag, slot, object, 0, 0}, the 0x80-byte
 * object, pre-blit raster, post-blit raster. With FUN_SPRITE_VISIBILITY=1,
 * fun_rear_sprite_visibility.bin holds the spans in the fun_sprite_visibility.bin layout. */
static uint32_t g_fun_rear_sprite_pixels = 0U;
static HANDLE g_rear_sprite_file = INVALID_HANDLE_VALUE;
static HANDLE g_rear_sprite_vis_file = INVALID_HANDLE_VALUE;
static uint32_t g_rear_sprite_rows = 0U;
/* FUN_IMPACT_SPRITE_PIXELS=1 (research, needs SCENE_DUMP=1): the FUN_REAR_SPRITE_PIXELS record for every
 * type-1 blit whose sprite object is scene slot 11..25 (accepted-hit, mine and cluster effects, slots 14
 * and 24 included), written to fun_impact_sprite_pixels.bin and, with FUN_SPRITE_VISIBILITY=1,
 * fun_impact_sprite_visibility.bin. */
static uint32_t g_fun_impact_sprite_pixels = 0U;
static HANDLE g_impact_sprite_file = INVALID_HANDLE_VALUE;
static HANDLE g_impact_sprite_vis_file = INVALID_HANDLE_VALUE;
static uint32_t g_impact_sprite_rows = 0U;
static uint32_t g_fun_bonus_trace = 0U;
static uint32_t g_fun_trace = 0U;
static uint32_t g_fun_candidate_trace = 0U;
static uint32_t g_fun_prepare_pickup = 0U;
static uint32_t g_fun_prepare_pickup_tick = 500U;
static uint32_t g_fun_prepare_pickup_approach = 0U;
static uint32_t g_fun_prepare_fatal_flag_contact = 0U;
static uint32_t g_fun_prepare_refill = 0U;
static uint32_t g_fun_prepare_refill_car = 0U;
static uint32_t g_fun_prepare_armor_low_health = 0U;
static uint32_t g_fun_prepare_deathmatch_point = 0U;
static uint32_t g_fun_armor_pickup_trace = 0U;
static uint32_t g_fun_prepare_projectile_hit = 0U;
static uint32_t g_fun_prepare_cluster_hit = 0U;
static uint32_t g_fun_prepare_cluster_edge = 0U;
static uint32_t g_fun_cluster_edge_trace = 0U;
static uint32_t g_fun_prepare_swarmer = 0U;
static uint32_t g_fun_prepare_rear = 0U;
static uint32_t g_fun_prepare_extra = 0U;
static uint32_t g_fun_extra_trace = 0U;
static uint32_t g_fun_extra_trace_end = 850U;
/* FUN_NITRO_CAR_TRACE=1 dumps participant 0's 0xbb8-byte car block and the cosmetic RNG
 * word (0x470c4c) for ticks FUN_NITRO_TRACE_START..FUN_NITRO_TRACE_END (fun_nitro_car.bin).
 * FUN_NITRO_PIXELS=1 captures each type-1 blit whose object is the car+0x300 flame sprite
 * (fun_nitro_pixels.bin, pre-blit raster) in the same tick window. Research only. */
static uint32_t g_fun_nitro_car_trace = 0U;
static uint32_t g_fun_nitro_pixels = 0U;
static uint32_t g_fun_nitro_trace_start = 520U;
static uint32_t g_fun_nitro_trace_end = 560U;
static HANDLE g_nitro_car_file = INVALID_HANDLE_VALUE;
/* Extra-action key for driver 0 (KEY mask bit QA_KEY_EXTRA). Default X (0x2D). */
#ifndef QA_KEY_EXTRA
#define QA_KEY_EXTRA (1U << 8)
#endif
static uint32_t g_fun_extra_dik = 0x2DU;
static uint32_t g_fun_rear_trace = 0U;
static uint32_t g_fun_rear_trace_end = 640U;
static uint32_t g_command_trace = 0U;
static uint32_t g_fun_oracle_end = 0U;
static uint32_t g_fun_oracle_seed = 0U;
/* Opt-in consecutive match observation. Never reset the process RNG or
 * alter the game's finish/return path. Bound both matches separately. */
static uint32_t g_fun_second_end = 0U;
static uint32_t g_fun_matches = 0U;
static uint32_t g_fun_prepare_rear_contact = 0U;
static uint32_t g_fun_prepare_projectile_mine = 0U;
static uint32_t g_fun_prepare_armor_mine = 0U;
static uint32_t g_fun_prepare_disruptor = 0U;
static uint32_t g_fun_prepare_missile = 0U;
static uint32_t g_fun_prepare_quantum = 0U;
static uint32_t g_fun_prepare_homing = 0U;
/* MCR-13 car selection for the tick-499 preparation keys (research only). The
 * default 0 keeps every preparation on the P0 car. FUN_PREPARE_CAR=N retargets
 * the pose, FUN_PREPARE_POSE_WEAPON, FUN_PREPARE_EXTRA and the front/rear item
 * writes to participant N (N < participant count). FUN_PREPARE_ACTIVE_ARMOR=N
 * sets Active armor on participant N at tick 499: the purchased state of cell 2
 * (+0xb09 = 1, protection +0xb8c = 1; see mcr13-special-armor-m2-a). FUN_PREPARE_FRONT_TICK
 * with FUN_PREPARE_FRONT_CAR and FUN_PREPARE_FRONT_ID writes one round of front
 * ID into slot 1 at that tick (a second prepared round). All of these need
 * FUN_TRACE=1, like the other preparation keys. */
static uint32_t g_fun_prepare_car = 0U;
static uint32_t g_fun_prepare_armor_car = 0xFFFFFFFFU;
static uint32_t g_fun_prepare_front_tick = 0U;
static uint32_t g_fun_prepare_front_car = 0U;
static uint32_t g_fun_prepare_front_id = 0xFFFFFFFFU;
/* FUN_DUEL_SPECIAL_TRACE=1 (read-only): one row per tick and participant with the
 * owner-hit state the armor path reads (see the trace writer near fun_duel_emp.bin). */
static uint32_t g_fun_duel_special_trace = 0U;
/* MCR-13 prepared-pose hook (research only). FUN_PREPARE_POSE_TICK names the
 * coordinator tick before whose original update the car is placed at the
 * FUN_PREPARE_POSE micro-unit tuple, and FUN_PREPARE_POSE_WEAPON prepares front
 * slot 1 with that ID. The original trigger and FUN_00411390 still fire it. */
/* Research-only: clone one existing EMP record into slots 1 and 2 and set
 * all three countdowns to zero before the configured update. */
static uint32_t g_fun_emp_sweep_tick = 0U;
static uint32_t g_fun_mixed_impact_tick = 0U;
static uint32_t g_fun_pose_tick = 0U;
static uint32_t g_fun_pose_applied = 0U;
static uint32_t g_fun_pose_valid = 0U;
static int64_t  g_fun_pose_um[6] = {0, 0, 0, 0, 0, 0};
static uint32_t g_fun_pose_weapon = 0xFFFFFFFFU;
/* FUN_PREPARE_POSE_CAR<N>=x,y,z,yaw,fx,fy (N = 1..7, micro-units) places participant N
 * at FUN_PREPARE_POSE_TICK as a parked target: position and forward words only, no
 * weapon. Each car has its own valid and applied flags. Car 0 stays on FUN_PREPARE_POSE. */
#define FUN_POSE_CAR_MAX 8U
static uint32_t g_fun_pose_car_valid[FUN_POSE_CAR_MAX];
static uint32_t g_fun_pose_car_applied[FUN_POSE_CAR_MAX];
static int64_t  g_fun_pose_car_um[FUN_POSE_CAR_MAX][6];
/* Per-tick projectile/car state window (FUN_PROJ_STATE_TRACE=end tick). */
static uint32_t g_fun_proj_state_end = 0U;
static uint32_t g_fun_proj_state_from = 0U;
static uint32_t g_fun_proj_state_rows = 0U;
static uint32_t g_fun_proj_edge_rows = 0U;
static uint32_t g_fun_proj_ground_rows = 0U;
/* MCR-13 D-27 probe (read-only, FUN_D27_PROBE=1 with FUN_TRACE and the state window):
 * the stored ground +0x314 and the neighbouring spawn-written words of every slot as
 * the edge gate (0x4118a2) reads them, before the original call. */
static uint32_t g_fun_d27_probe = 0U;
static uint32_t g_fun_d27_rows = 0U;
/* Read-only ordered dispatch trace for the rear-object manager. */
static uint32_t g_fun_rear_order_trace = 0U;
static uint32_t g_fun_rear_pool_probe = 0U;
/* Private clone for an explicitly enabled allocator experiment. */
__declspec(align(4)) static uint8_t g_fun_rear_pool_clone[0x5900U];
static uint32_t g_fun_rear_order_rows = 0U;
static uint32_t g_fun_rear_bounds_rows = 0U;
/* Prepared two-object probe: shift P0 X by 0.02 before the second placement. */
static uint32_t g_fun_rear_order_shift = 0U;
static uint32_t g_fun_rear_order_near_separate = 0U;
/* MCR-13 D-29 probe (read-only, FUN_CONTACT_PROBE=1 with FUN_TRACE): one row per
 * FUN_0040a680 call (owner-contact predicate, call site 0x4118f8): the vehicle
 * index, the predicate result, prev/cur shot position and the car fields the
 * predicate reads (+0x795 active, +0x6f8/+0x700/+0x708 position, +0x750/+0x758
 * forward, +0x798 up, +0x7e0 radius, +0x7e4 aspect, +0x908 health). */
static uint32_t g_fun_contact_probe = 0U;
static uint32_t g_fun_contact_rows = 0U;
static uint32_t g_fun_homing_target_probe = 0U;
/* MCR-13 D2 probe: records the slot float base+0x300+48*face at the
 * containing-face height call (0x41225f -> FUN_00412430) inside FUN_00412190. */
static uint32_t g_fun_face_trace = 0U;
/* QA course-resource override (FUN_COURSE_RESOURCE=N): see hook_course_load. */
static uint32_t g_fun_course_resource = 0U;
static uint32_t g_fun_course_rows = 0U;
static uint32_t g_fun_face_rows = 0U;
static int      g_fun_face_in_window = 0;
static uint32_t g_fun_face_index = 0U;
/* MCR-13 collision probe (research only): FUN_COLLISION_TRACE=1 records the car
 * bodies around each FUN_0040d9b0 call. FUN_PREPARE_RAM_BOOSTER=<participant>
 * sets that car's Ram-Booster source byte (+0xb08) once, at the first update whose
 * tick is at least FUN_PREPARE_RAM_TICK (default 500). Prepared state only. */
static uint32_t g_fun_collision_trace = 0U;
static uint32_t g_fun_collision_rows = 0U;
static uint32_t g_fun_prepare_ram_booster = 0xFFFFFFFFU;
static uint32_t g_fun_prepare_ram_tick = 500U;
/* FUN_HOMING_TARGET_XY=x1,y1,x2,y2,x3,y3 (micro-units) replaces the fixture XY of the
 * homing probe; the default positions are used when absent. */
static uint32_t g_fun_homing_xy_valid = 0U;
static int64_t  g_fun_homing_xy_um[6] = {0, 0, 0, 0, 0, 0};
static uint32_t g_fun_prepare_limit_pickup = 0U;
static uint32_t g_fun_prepare_time_expiry = 0U;
static uint32_t g_fun_prepare_self_destruction = 0U;
static uint32_t g_fun_prepare_keep_carrier_destruction = 0U;
static uint32_t g_fun_prepare_keep_score = 0U;
static uint32_t g_fun_lifecycle_trace = 0U;
static uint32_t g_fun_rng_trace = 0U;
static uint32_t g_fun_cosmetic_rng_trace = 0U;
static uint32_t g_fun_cosmetic_rng_full = 0U;
static uint32_t g_fun_shield_trace = 0U;
static uint32_t g_fun_emp_trace = 0U;
static uint32_t g_fun_penalty_trace = 0U;
static uint32_t g_fun_duel_trace = 0U;
static uint32_t g_fun_duel_pose_trace = 0U;
static uint32_t g_fun_duel_emp_trace = 0U;
/* FUN_P1_INPUT_SCRIPT=1 lets the P1KEY spans drive driver 1 in interactive mode
 * too (default 0: batch only, as before). Research only. */
static uint32_t g_fun_p1_input_script = 0U;
static uint32_t g_fun_finish_trace = 0U;
#ifdef MCR_QA_CIRCUIT_LEDGER
static uint32_t g_circuit_ledger = 0U;
static uint32_t g_circuit_races = 0U;
#define CIRCUIT_MAX_TICKS 60000U
static uint8_t g_circuit_keys[3U*CIRCUIT_MAX_TICKS + 2U];
static uint32_t g_circuit_key_ticks = 0U;

static uint8_t circuit_mask(uint32_t tick, unsigned channel) {
    return tick < g_circuit_key_ticks ? g_circuit_keys[3U*tick + channel] : 0U;
}
#endif
static uint32_t g_fun_upgrade_trace = 0U;
static uint32_t g_audio_trace = 0U;
static uint32_t g_frontend_audio_trace = 0U;
static int      g_step_frozen = 0;
static uint8_t  g_step_active_mask = 0U;

/* Interactive state. */
static uint32_t g_interactive_mask = 0U;
static uint32_t g_interactive_stop_sim_tick = 0xFFFFFFFFU;
static uint32_t g_last_cmd_seq = 0U;

/* Scratch buffer for atomic text/PPM IO (~900 KB for 640x480 RGB24). */
static uint8_t g_ppm_buf[64U + 640U * 480U * 3U];

static void ensure_dirs(void) {
    CreateDirectoryA(QA_IO_DIR, 0);
    CreateDirectoryA(QA_FRAMES_DIR, 0);
    CreateDirectoryA(QA_FRAMES_FULL_DIR, 0);
}

static void write_log_line(const char* msg) {
    if (g_log_handle == INVALID_HANDLE_VALUE) {
        g_log_handle = CreateFileA(
            QA_LOG_PATH, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
            0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    }
    if (g_log_handle != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(g_log_handle, msg, (DWORD)c_strlen(msg), &written, 0);
        WriteFile(g_log_handle, "\n", 1U, &written, 0);
        FlushFileBuffers(g_log_handle);
    }
}

static int file_exists(const char* path) {
    DWORD attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES;
}

static DWORD read_whole_file(const char* path, char* buf, DWORD cap) {
    HANDLE h = CreateFileA(
        path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD total = 0;
    while (total + 1 < cap) {
        DWORD got = 0;
        if (!ReadFile(h, buf + total, cap - 1 - total, &got, 0) || got == 0) break;
        total += got;
    }
    CloseHandle(h);
    buf[total] = '\0';
    return total;
}

static void write_text_atomic(const char* tmp_path, const char* final_path, const char* text, unsigned int len) {
    HANDLE h = CreateFileA(
        tmp_path, GENERIC_WRITE, FILE_SHARE_READ,
        0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(h, text, (DWORD)len, &written, 0);
    FlushFileBuffers(h);
    CloseHandle(h);
    MoveFileExA(tmp_path, final_path, MOVEFILE_REPLACE_EXISTING);
}

/* MCR-10 c4-bounce diagnosis: slope-force capture globals, written by the
 * minimal all-proven trampoline (hook_lat_cos_minimal) at the lateral-block
 * cos call 0x408e43 and drained by flush_hook_capture_rows into
 * qa-io/sf_trace.txt from the telemetry-stream context. The velx/vely/grip
 * columns stay zero with this trampoline (it performs no ESI derefs); the
 * column layout is kept for the trace parser. */

static uint32_t g_cap_seen = 0U;
static uint32_t g_cap_call_seq = 0U;
static uint32_t g_cap_sim_tick = 0U;
static uint32_t g_cap_sf_lo = 0U, g_cap_sf_hi = 0U;
static uint32_t g_cap_delta_lo = 0U, g_cap_delta_hi = 0U;
static uint32_t g_cap_velx_lo = 0U, g_cap_velx_hi = 0U;
static uint32_t g_cap_vely_lo = 0U, g_cap_vely_hi = 0U;
static uint32_t g_cap_grip = 0U;

/* Called directly from the naked trampoline after the capture globals are
 * filled: copies one row into the in-memory ring. Integer operations only
 * (no file I/O, no x87) so it is safe from the mid-coordinator stack
 * context. The rows are flushed to qa-io/sf_trace.txt from
 * append_telemetry_record, whose per-frame context is the proven-safe one
 * used by the telemetry stream itself.
 * SIZE NOTE: the ring is ONE row, not 4096. The fire rate is at most one
 * per driver-update tick and append_telemetry_record drains per tick, so
 * one row of headroom suffices - and a large zero-fill array grew the DLL
 * .data VirtualSize from 0x1054CC to 0x1320E0, which correlates with
 * pre-race menu-phase hangs (the envctl build with the smaller image
 * succeeds minutes apart under identical conditions). */
#define SF_PENDING_FIELDS 11U
#define SF_PENDING_MAX 2U
static uint32_t g_sf_pending[SF_PENDING_MAX * SF_PENDING_FIELDS];
static uint32_t g_sf_pending_count = 0U;
static uint32_t g_sf_pending_dropped = 0U;
static HANDLE g_sf_trace_handle = INVALID_HANDLE_VALUE;

static void flush_hook_capture_rows(void) {
    /* The minimal trampoline writes the g_cap_* globals directly; drain
     * one row per fire into the pending ring, then flush the ring. */
    if (g_cap_seen) {
        g_cap_seen = 0U;
        if (g_sf_pending_count < SF_PENDING_MAX) {
            uint32_t* row = &g_sf_pending[g_sf_pending_count * SF_PENDING_FIELDS];
            row[0] = g_cap_sim_tick;
            row[1] = g_cap_call_seq;
            row[2] = g_cap_sf_lo;
            row[3] = g_cap_sf_hi;
            row[4] = g_cap_delta_lo;
            row[5] = g_cap_delta_hi;
            row[6] = g_cap_velx_lo;
            row[7] = g_cap_velx_hi;
            row[8] = g_cap_vely_lo;
            row[9] = g_cap_vely_hi;
            row[10] = g_cap_grip;
            ++g_sf_pending_count;
        } else {
            g_sf_pending_dropped = 1U;
        }
    }
    if (g_sf_pending_count == 0U) return;
    static char buf[128U * 24U];
    char* p = buf;
    const uint32_t n = (g_sf_pending_count < 24U)
        ? g_sf_pending_count : 24U;
    for (uint32_t i = 0U; i < n; ++i) {
        const uint32_t* r = &g_sf_pending[i * SF_PENDING_FIELDS];
        p = append_str(p, "SF,");
        p = append_u32(p, r[0]);
        *p++ = ',';
        p = append_u32(p, r[1]);
        *p++ = ',';
        p = append_hex32(p, r[3]);
        p = append_hex32(p, r[2]);
        *p++ = ',';
        p = append_hex32(p, r[5]);
        p = append_hex32(p, r[4]);
        *p++ = ',';
        p = append_hex32(p, r[7]);
        p = append_hex32(p, r[6]);
        *p++ = ',';
        p = append_hex32(p, r[9]);
        p = append_hex32(p, r[8]);
        *p++ = ',';
        p = append_u32(p, r[10]);
        *p++ = '\n';
    }
    if (g_sf_pending_dropped) {
        p = append_str(p, "DROPPED\n");
        g_sf_pending_dropped = 0U;
    }
    /* Keep any rows beyond this batch pending for the next frame. */
    for (uint32_t i = n; i < g_sf_pending_count; ++i) {
        uint32_t* dst = &g_sf_pending[(i - n) * SF_PENDING_FIELDS];
        const uint32_t* src = &g_sf_pending[i * SF_PENDING_FIELDS];
        for (uint32_t k = 0U; k < SF_PENDING_FIELDS; ++k) dst[k] = src[k];
    }
    g_sf_pending_count -= n;
    if (g_sf_trace_handle == INVALID_HANDLE_VALUE) {
        g_sf_trace_handle = CreateFileA(
            QA_SF_TRACE_PATH, GENERIC_WRITE, FILE_SHARE_READ,
            0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    }
    if (g_sf_trace_handle != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(g_sf_trace_handle, buf, (DWORD)(p - buf), &written, 0);
#ifdef MCR_QA_BATCH_DIAGNOSTICS
        /* This diagnostic has no live consumer during a campaign.
         * Write every record now, sync once per simulated second. */
        if (g_sim_ticks % 120U == 0U)
#endif
            FlushFileBuffers(g_sf_trace_handle);
    }
}

/* MCR-10 c4-bounce diagnosis: the minimal all-proven capture trampoline at
 * the lateral-block cos callsite 0x408e43. Every component is individually
 * validated by a bit-identical capture arm:
 *   - site 0x408e43 patched with a pushad/push-ret body: ctrl2;
 *   - the four stack reads [esp+0x64/0x68/0x3c/0x40]: ctrl5 (these map to
 *     the caller's slope-force [esp+0x40] pair and delta [esp+0x18] pair);
 *   - writes into the late .data capture globals: ctrl4.
 * No ESI derefs (ctrl6 hangs with them), no C calls from the trampoline,
 * no VEH/int3 (four VEH builds hung in the menus while the known-good
 * image succeeded 2/2 - the VEH route is abandoned in this environment).
 * The flush reads the globals from append_telemetry_record's per-frame
 * context, the proven telemetry-stream path. */
__attribute__((unused)) __declspec(naked) static void hook_lat_cos_minimal(void) {
    __asm {
        pushad
        mov  eax, dword ptr [esp+0x64]        ; caller [esp+0x40] slope force low
        mov  g_cap_sf_lo, eax
        mov  eax, dword ptr [esp+0x68]        ; slope force high
        mov  g_cap_sf_hi, eax
        mov  eax, dword ptr [esp+0x3c]        ; caller [esp+0x18] delta low
        mov  g_cap_delta_lo, eax
        mov  eax, dword ptr [esp+0x40]        ; delta high
        mov  g_cap_delta_hi, eax
        mov  eax, dword ptr g_sim_ticks
        mov  g_cap_sim_tick, eax
        mov  eax, dword ptr g_call_seq
        mov  g_cap_call_seq, eax
        mov  dword ptr g_cap_seen, 1
        popad
        push 0x452800                        ; real cos(st0) helper (absolute)
        ret                                  ; tail-jump; caller retaddr stays for cos
    }
}

static uint32_t ms_for_tick(uint32_t tick) {
    /* Exact inverse of ((now - base) * 120) / 1000 used in FUN_0041f0d0:
     * 3 ticks == 25 ms -> r=0:+0ms, r=1:+9ms (1080/1000=1), r=2:+17ms (2040/1000=2).
     */
    uint32_t groups = tick / 3U;
    uint32_t rem = tick % 3U;
    uint32_t rem_ms = (rem == 0U) ? 0U : ((rem == 1U) ? 9U : 17U);
    return g_base_ms + groups * 25U + rem_ms;
}

static int is_countdown_frozen(const uint8_t* coord) {
    if (!coord || g_allow_false_start != 0U) return 0;
    int32_t stage = rd_i32(coord, OFF_COORD_COUNTDOWN);
    return (stage >= 0 && stage < 3) ? 1 : 0;
}

static uint16_t lookup_batch_mask(uint32_t sim_tick) {
#ifdef MCR_QA_CIRCUIT_LEDGER
    if (g_circuit_races) return circuit_mask(sim_tick, 0U);
#endif
    uint16_t mask = 0U;
    for (uint32_t i = 0; i < g_num_key_spans; ++i) {
        if (sim_tick >= g_key_spans[i].start_tick && sim_tick < g_key_spans[i].end_tick) {
            mask |= g_key_spans[i].mask;
        }
    }
    return mask;
}

static uint8_t lookup_p1_key_mask(uint32_t sim_tick) {
#ifdef MCR_QA_CIRCUIT_LEDGER
    if (g_circuit_races) return circuit_mask(sim_tick, 1U);
#endif
    uint8_t mask = 0U;
    for (uint32_t i = 0; i < g_num_p1_key_spans; ++i) {
        if (sim_tick >= g_p1_key_spans[i].start_tick && sim_tick < g_p1_key_spans[i].end_tick) {
            mask |= g_p1_key_spans[i].mask;
        }
    }
    return mask;
}

static uint8_t lookup_p2_key_mask(uint32_t sim_tick) {
#ifdef MCR_QA_CIRCUIT_LEDGER
    if (g_circuit_races) return circuit_mask(sim_tick, 2U);
#endif
    uint8_t mask = 0U;
    for (uint32_t i = 0; i < g_num_p2_key_spans; ++i) {
        if (sim_tick >= g_p2_key_spans[i].start_tick && sim_tick < g_p2_key_spans[i].end_tick) {
            mask |= g_p2_key_spans[i].mask;
        }
    }
    return mask;
}

static uint16_t current_active_mask(void) {
    if (!g_in_race) return 0U;
    if (g_mode == QA_MODE_INTERACTIVE) {
        return (uint16_t)(g_interactive_mask & 0xFFU);
    }
    return lookup_batch_mask(g_sim_ticks);
}

static int should_capture_sim_tick(uint32_t sim_tick) {
    if (g_capture_every > 0U && (sim_tick % g_capture_every) == 0U) return 1;
    for (uint32_t i = 0; i < g_num_capture_ticks; ++i) {
        if (g_capture_ticks[i] == sim_tick) return 1;
    }
    if (g_mode == QA_MODE_BATCH && sim_tick + 1U >= g_max_sim_ticks) return 1;
    if (g_mode == QA_MODE_INTERACTIVE && g_interactive_stop_sim_tick != 0xFFFFFFFFU &&
        sim_tick + 1U >= g_interactive_stop_sim_tick) {
        return 1;
    }
    return 0;
}

/* FUN_PREPARE_POSE=x,y,z,yaw,fx,fy as signed decimal micro-units (yaw in
 * micro-radians). Each value is converted as (double)v / 1000000.0, so the
 * Python side can reproduce the exact doubles. Exactly six values are required. */
static void parse_pose_list(const char* s) {
    uint32_t n = 0U;
    while (n < 6U && *s) {
        int neg = 0;
        int64_t v = 0;
        if (*s == '-') { neg = 1; ++s; }
        while (*s >= '0' && *s <= '9') { v = v * 10 + (int64_t)(*s - '0'); ++s; }
        g_fun_pose_um[n++] = neg ? -v : v;
        if (*s == ',') ++s;
        else break;
    }
    g_fun_pose_valid = (n == 6U && *s == '\0') ? 1U : 0U;
}

/* FUN_PREPARE_POSE_CAR<N> key: returns N for "FUN_PREPARE_POSE_CAR1".."FUN_PREPARE_POSE_CAR7",
 * otherwise 0. */
static uint32_t pose_car_index(const char* key) {
    static const char prefix[] = "FUN_PREPARE_POSE_CAR";
    uint32_t i = 0U;
    while (prefix[i] != '\0' && key[i] == prefix[i]) ++i;
    if (prefix[i] != '\0') return 0U;
    if (key[i] < '1' || key[i] > '7' || key[i + 1U] != '\0') return 0U;
    return (uint32_t)(key[i] - '0');
}

static void parse_pose_car(uint32_t car, const char* s) {
    uint32_t n = 0U;
    while (n < 6U && *s) {
        int neg = 0;
        int64_t v = 0;
        if (*s == '-') { neg = 1; ++s; }
        while (*s >= '0' && *s <= '9') { v = v * 10 + (int64_t)(*s - '0'); ++s; }
        g_fun_pose_car_um[car][n++] = neg ? -v : v;
        if (*s == ',') ++s;
        else break;
    }
    g_fun_pose_car_valid[car] = (n == 6U && *s == '\0') ? 1U : 0U;
}

static void parse_homing_xy(const char* s) {
    uint32_t n = 0U;
    while (n < 6U && *s) {
        int neg = 0;
        int64_t v = 0;
        if (*s == '-') { neg = 1; ++s; }
        while (*s >= '0' && *s <= '9') { v = v * 10 + (int64_t)(*s - '0'); ++s; }
        g_fun_homing_xy_um[n++] = neg ? -v : v;
        if (*s == ',') ++s;
        else break;
    }
    g_fun_homing_xy_valid = (n == 6U && *s == '\0') ? 1U : 0U;
}

static void parse_config_line(const char* key, const char* val) {
    if (c_streq(key, "MODE")) {
        if (c_streq(val, "interactive")) g_mode = QA_MODE_INTERACTIVE;
        else if (c_streq(val, "batch")) g_mode = QA_MODE_BATCH;
    } else if (c_streq(key, "MENU_KEYS")) {
        g_menu_keys = (int)parse_u32(val, 0);
    } else if (c_streq(key, "MAX_SIM_TICKS")) {
        g_max_sim_ticks = parse_u32(val, 0);
    } else if (c_streq(key, "MAX_TOTAL_STEPS")) {
        g_max_total_steps = parse_u32(val, 0);
    } else if (c_streq(key, "RENDER_STRIDE")) {
        uint32_t s = parse_u32(val, 0);
        g_render_stride = (s == 0U) ? 1U : s;
    } else if (c_streq(key, "CAPTURE_EVERY")) {
        g_capture_every = parse_u32(val, 0);
    } else if (c_streq(key, "EXIT_ON_DONE")) {
        g_exit_on_done = parse_u32(val, 0);
    } else if (c_streq(key, "PAUSE_AT_START")) {
        g_pause_at_start = parse_u32(val, 0);
    } else if (c_streq(key, "ALLOW_FALSE_START")) {
        g_allow_false_start = parse_u32(val, 0);
    } else if (c_streq(key, "SCENE_DUMP")) {
        g_scene_dump = parse_u32(val, 0);
    } else if (c_streq(key, "SMOKE_DUMP")) {
        g_smoke_dump = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_WEAPON_VISUAL_TRACE")) {
        g_fun_weapon_visual_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_WEAPON_VISUAL_PIXELS")) {
        g_fun_weapon_visual_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_SWARMER_MESH_PIXELS")) {
        g_fun_swarmer_mesh_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_MISSILE_MESH_PIXELS")) {
        g_fun_missile_mesh_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_CAR_MESH_PIXELS")) {
        g_fun_car_mesh_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_SWARMER_ORDER_TRACE")) {
        g_fun_swarmer_order_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_SWARMER_SHADOW_PIXELS")) {
        g_fun_swarmer_shadow_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_SWARMER_SMOKE_PIXELS")) {
        g_fun_swarmer_smoke_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_SHADOW_PIXELS")) {
        g_fun_shadow_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_SCENE_ORDER_TRACE")) {
        g_fun_scene_order_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_WEAPON_VISUAL_VISIBILITY")) {
        g_fun_weapon_visual_visibility = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_CAR_EFFECT_STATE")) {
        g_fun_car_effect_state = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_CAR_EFFECT_PIXELS")) {
        g_fun_car_effect_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_HIT_EFFECT_PIXELS")) {
        g_fun_hit_effect_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_FIREBALL_PIXELS")) {
        g_fun_fireball_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_SPRITE_PIXELS")) {
        g_fun_sprite_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_LINE_PIXELS")) {
        g_fun_line_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_SCENE_BUCKETS")) {
        g_fun_scene_buckets = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_SPRITE_VISIBILITY")) {
        g_fun_sprite_visibility = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_REAR_SPRITE_PIXELS")) {
        g_fun_rear_sprite_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_IMPACT_SPRITE_PIXELS")) {
        g_fun_impact_sprite_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_BONUS_TRACE")) {
        g_fun_bonus_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_RNG_TRACE")) {
        g_fun_rng_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_COSMETIC_RNG_FULL")) {
        g_fun_cosmetic_rng_full = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_COSMETIC_RNG_TRACE")) {
        g_fun_cosmetic_rng_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_CANDIDATE_TRACE")) {
        g_fun_candidate_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_SELF_DESTRUCTION")) {
        g_fun_prepare_self_destruction = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_KEEP_CARRIER_DESTRUCTION")) {
        g_fun_prepare_keep_carrier_destruction = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_KEEP_SCORE")) {
        g_fun_prepare_keep_score = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_LIFECYCLE_TRACE")) {
        g_fun_lifecycle_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_LIMIT_PICKUP")) {
        g_fun_prepare_limit_pickup = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_TIME_EXPIRY")) {
        g_fun_prepare_time_expiry = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_PROJECTILE_HIT")) {
        g_fun_prepare_projectile_hit = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_CLUSTER_HIT")) {
        g_fun_prepare_cluster_hit = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_CLUSTER_EDGE")) {
        g_fun_prepare_cluster_edge = parse_u32(val, 0);
        g_fun_cluster_edge_trace = g_fun_prepare_cluster_edge;
    } else if (c_streq(key, "FUN_PREPARE_REAR_CONTACT")) {
        g_fun_prepare_rear_contact = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_PROJECTILE_MINE")) {
        g_fun_prepare_projectile_mine = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_ARMOR_MINE")) {
        g_fun_prepare_armor_mine = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_REAR")) {
        g_fun_prepare_rear = parse_u32(val, 0);
        g_fun_rear_trace = g_fun_prepare_rear;
    } else if (c_streq(key, "FUN_REAR_ORDER_TRACE")) {
        g_fun_rear_order_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_REAR_POOL_PROBE")) {
        g_fun_rear_pool_probe = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_REAR_ORDER_SHIFT")) {
        g_fun_rear_order_shift = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_REAR_ORDER_NEAR_SEPARATE")) {
        g_fun_rear_order_near_separate = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_REAR_TRACE")) {
        /* Trace only (MCR-13): records fun_rear_objects.bin / fun_rear_contact.bin
         * without preparing a rear item. Requires FUN_TRACE=1. */
        g_fun_rear_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_REAR_TRACE_END")) {
        const uint32_t end = parse_u32(val, 0);
        g_fun_rear_trace_end = end <= 4000U ? end : 4000U;
    } else if (c_streq(key, "COMMAND_TRACE")) {
        g_command_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_ORACLE_END")) {
        const uint32_t end = parse_u32(val, 0);
        g_fun_oracle_end = end <= 4000U ? end : 0U;
    } else if (c_streq(key, "FUN_SECOND_END")) {
        const uint32_t end = parse_u32(val, 0);
        g_fun_second_end = end <= 4000U ? end : 0U;
    } else if (c_streq(key, "FUN_ORACLE_SEED")) {
        g_fun_oracle_seed = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_EXTRA")) {
        g_fun_prepare_extra = parse_u32(val, 0);
        g_fun_extra_trace = g_fun_prepare_extra;
    } else if (c_streq(key, "FUN_EXTRA_TRACE")) {
        g_fun_extra_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_EXTRA_TRACE_END")) {
        const uint32_t end = parse_u32(val, 0);
        g_fun_extra_trace_end = end <= 10000U ? end : 10000U;
    } else if (c_streq(key, "FUN_NITRO_CAR_TRACE")) {
        g_fun_nitro_car_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_NITRO_PIXELS")) {
        g_fun_nitro_pixels = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_NITRO_TRACE_START")) {
        g_fun_nitro_trace_start = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_NITRO_TRACE_END")) {
        g_fun_nitro_trace_end = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_EXTRA_DIK")) {
        /* MCR-13 round 14: DIK code the QA_KEY_EXTRA bit (0x100 in KEY spans) presses for
         * driver 0 (the Jumpjets / Nitro action). Default 0x2D (X), see the round-14 notes. */
        g_fun_extra_dik = parse_u32(val, 0) & 0xFFU;
    } else if (c_streq(key, "FUN_DUEL_POSE_TRACE")) {
        g_fun_duel_pose_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_DUEL_EMP_TRACE")) {
        g_fun_duel_emp_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_DUEL_SPECIAL_TRACE")) {
        g_fun_duel_special_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_CAR")) {
        g_fun_prepare_car = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_ACTIVE_ARMOR")) {
        g_fun_prepare_armor_car = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_FRONT_TICK")) {
        g_fun_prepare_front_tick = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_FRONT_CAR")) {
        g_fun_prepare_front_car = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_FRONT_ID")) {
        g_fun_prepare_front_id = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_P1_INPUT_SCRIPT")) {
        g_fun_p1_input_script = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_SWARMER")) {
        g_fun_prepare_swarmer = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_DISRUPTOR")) {
        g_fun_prepare_disruptor = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_MISSILE")) {
        g_fun_prepare_missile = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_QUANTUM")) {
        g_fun_prepare_quantum = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_POSE_TICK")) {
        g_fun_pose_tick = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_POSE")) {
        parse_pose_list(val);
    } else if (c_streq(key, "FUN_PREPARE_MIXED_IMPACT_TICK")) {
        g_fun_mixed_impact_tick = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_EMP_SWEEP_TICK")) {
        g_fun_emp_sweep_tick = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_POSE_WEAPON")) {
        g_fun_pose_weapon = parse_u32(val, 0);
    } else if (pose_car_index(key) != 0U) {
        parse_pose_car(pose_car_index(key), val);
    } else if (c_streq(key, "FUN_PROJ_STATE_TRACE")) {
        g_fun_proj_state_end = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PROJ_STATE_FROM")) {
        g_fun_proj_state_from = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_D27_PROBE")) {
        g_fun_d27_probe = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_CONTACT_PROBE")) {
        g_fun_contact_probe = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_HOMING")) {
        g_fun_prepare_homing = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_HOMING_TARGET_XY")) {
        parse_homing_xy(val);
    } else if (c_streq(key, "FUN_FACE_TRACE")) {
        g_fun_face_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_COURSE_RESOURCE")) {
        g_fun_course_resource = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_COLLISION_TRACE")) {
        g_fun_collision_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_RAM_BOOSTER")) {
        g_fun_prepare_ram_booster = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_RAM_TICK")) {
        g_fun_prepare_ram_tick = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_HOMING_TARGET_PROBE")) {
        g_fun_homing_target_probe = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_REFILL")) {
        g_fun_prepare_refill = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_REFILL_CAR")) {
        g_fun_prepare_refill_car = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_ARMOR_LOW_HEALTH")) {
        g_fun_prepare_armor_low_health = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_DEATHMATCH_POINT")) {
        g_fun_prepare_deathmatch_point = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_ARMOR_PICKUP_TRACE")) {
        g_fun_armor_pickup_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_PICKUP")) {
        g_fun_prepare_pickup = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_PICKUP_TICK")) {
        g_fun_prepare_pickup_tick = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_PICKUP_APPROACH")) {
        g_fun_prepare_pickup_approach = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_PREPARE_FATAL_FLAG_CONTACT")) {
        g_fun_prepare_fatal_flag_contact = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_TRACE")) {
        g_fun_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_UPGRADE_TRACE")) {
        g_fun_upgrade_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_EMP_TRACE")) {
        g_fun_emp_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FUN_FINISH_TRACE")) {
        g_fun_finish_trace = parse_u32(val, 0);
#ifdef MCR_QA_CIRCUIT_LEDGER
    } else if (c_streq(key, "CIRCUIT_LEDGER")) {
        g_circuit_ledger = parse_u32(val, 0) == 1U;
    } else if (c_streq(key, "CIRCUIT_RACES")) {
        g_circuit_races = parse_u32(val, 0);
#endif
    } else if (c_streq(key, "AUDIO_TRACE")) {
        g_audio_trace = parse_u32(val, 0);
    } else if (c_streq(key, "FRONTEND_AUDIO_TRACE")) {
        g_frontend_audio_trace = parse_u32(val, 0);
    } else if (c_streq(key, "CAPTURE") || c_streq(key, "FUN_CAPTURE")) {
        if (g_num_capture_ticks < MAX_CAPTURE_TICKS) {
            g_capture_ticks[g_num_capture_ticks++] = parse_u32(val, 0);
        }
    } else if (c_streq(key, "KEY")) {
        if (g_num_key_spans < MAX_KEY_SPANS) {
            const char* p = val;
            uint32_t st = parse_u32(p, &p);
            if (*p == ':') {
                ++p;
                uint32_t en = parse_u32(p, &p);
                if (*p == ':') {
                    ++p;
                    uint32_t m = parse_u32(p, &p);
                    g_key_spans[g_num_key_spans].start_tick = st;
                    g_key_spans[g_num_key_spans].end_tick = en;
                    g_key_spans[g_num_key_spans].mask = (uint16_t)(m & 0x1FFU);
                    ++g_num_key_spans;
                }
            }
        }
    } else if (c_streq(key, "P1KEY")) {
        if (g_num_p1_key_spans < MAX_KEY_SPANS) {
            const char* p = val;
            uint32_t st = parse_u32(p, &p);
            if (*p == ':') {
                ++p;
                uint32_t en = parse_u32(p, &p);
                if (*p == ':') {
                    ++p;
                    uint32_t m = parse_u32(p, &p);
                    g_p1_key_spans[g_num_p1_key_spans].start_tick = st;
                    g_p1_key_spans[g_num_p1_key_spans].end_tick = en;
                    g_p1_key_spans[g_num_p1_key_spans].mask = (uint8_t)(m & 0xFFU);
                    ++g_num_p1_key_spans;
                }
            }
        }
    } else if (c_streq(key, "P2KEY")) {
        if (g_num_p2_key_spans < MAX_KEY_SPANS) {
            const char* p = val;
            uint32_t st = parse_u32(p, &p);
            if (*p == ':') {
                ++p;
                uint32_t en = parse_u32(p, &p);
                if (*p == ':') {
                    ++p;
                    uint32_t m = parse_u32(p, &p);
                    g_p2_key_spans[g_num_p2_key_spans].start_tick = st;
                    g_p2_key_spans[g_num_p2_key_spans].end_tick = en;
                    g_p2_key_spans[g_num_p2_key_spans].mask = (uint8_t)(m & 0xFFU);
                    ++g_num_p2_key_spans;
                }
            }
        }
    }
}

static void load_config_file(void) {
    static char cfg_buf[131072];
    if (!file_exists(QA_CONFIG_PATH)) {
        g_mode = QA_MODE_DISABLED;
        return;
    }
    ensure_dirs();
    g_mode = QA_MODE_BATCH;
    DWORD len = read_whole_file(QA_CONFIG_PATH, cfg_buf, sizeof(cfg_buf));
    if (len == 0) {
        write_log_line("WARN empty config.txt, defaulting to batch");
        return;
    }
    char* cur = cfg_buf;
    while (*cur) {
        while (*cur == ' ' || *cur == '\t' || *cur == '\r' || *cur == '\n') ++cur;
        if (!*cur) break;
        char* line = cur;
        while (*cur && *cur != '\r' && *cur != '\n') ++cur;
        if (*cur) *cur++ = '\0';
        if (line[0] == '#') continue;
        char* eq = line;
        while (*eq && *eq != '=') ++eq;
        if (*eq == '=') {
            *eq = '\0';
            parse_config_line(line, eq + 1);
        }
    }
    char msg[128];
    char* p = append_str(msg, "INFO loaded config mode=");
    p = append_u32(p, g_mode);
    p = append_str(p, " max_sim=");
    p = append_u32(p, g_max_sim_ticks);
    p = append_str(p, " spans=");
    p = append_u32(p, g_num_key_spans);
    *p = '\0';
    write_log_line(msg);
}

static void publish_step_state(const char* state_name) {
    char buf[1024];
    char* p = append_str(buf, "STATE=");
    p = append_str(p, state_name);
    p = append_str(p, "\nCMD_SEQ=");
    p = append_u32(p, g_last_cmd_seq);
    p = append_str(p, "\nNEXT_SIM_TICK=");
    p = append_u32(p, g_sim_ticks);
    p = append_str(p, "\nCALL_SEQ=");
    p = append_u32(p, g_call_seq);
    if (g_has_last_record) {
        p = append_str(p, "\nLAST_SIM_TICK=");
        p = append_u32(p, g_last_record.sim_tick_index);
        p = append_str(p, "\nGAME_TICK=");
        p = append_u32(p, g_last_record.game_tick);
        p = append_str(p, "\nCOURSE_ID=");
        p = append_u32(p, g_last_record.course_id);
        p = append_str(p, "\nCOUNTDOWN_STAGE=");
        p = append_i32(p, g_last_record.countdown_stage);
        p = append_str(p, "\nPOS_X=");
        p = append_f64_6(p, g_last_record.pos_x);
        p = append_str(p, "\nPOS_Y=");
        p = append_f64_6(p, g_last_record.pos_y);
        p = append_str(p, "\nPOS_Z=");
        p = append_f64_6(p, g_last_record.pos_z);
        p = append_str(p, "\nSPEED=");
        p = append_f64_6(p, (double)g_last_record.speed);
        p = append_str(p, "\nYAW=");
        p = append_f64_6(p, g_last_record.yaw);
        p = append_str(p, "\nSURFACE=");
        p = append_i32(p, (int32_t)g_last_record.surface_layer);
        p = append_str(p, "\nFLAGS=");
        p = append_hex32(p, (uint32_t)g_last_record.flags);
        p = append_str(p, "\nMASK=");
        p = append_hex32(p, (uint32_t)g_last_record.input_mask);
    }
    *p++ = '\n';
    write_text_atomic(QA_STEP_STATE_TMP, QA_STEP_STATE_PATH, buf, (unsigned int)(p - buf));
}

/* Hook targets matching canonical AsphaltDuell.exe (75df2508...) call rel32 instructions. */
typedef char (__thiscall *fn_coord_bool_t)(void* coord);
typedef uint32_t (__cdecl *fn_get_clock_ms_t)(void);
typedef void (__thiscall *fn_input_poll_t)(void* driver_mgr);
typedef void (__thiscall *fn_scene_unlock_t)(void* ddraw_mgr, uint16_t** pp_pixels);
typedef void (__thiscall *fn_fun_candidate_builder_t)(void* course, void* candidate_storage);

static void __fastcall observe_decision(void*, uint32_t, uint32_t);
static void __fastcall observe_latch(void*, uint32_t, uint32_t, uint32_t, uint32_t);
static void __cdecl hook_fun_rng_seed(uint32_t seed);
static uint32_t __cdecl hook_fun_rng_draw(void);
static uint32_t __cdecl hook_fun_cosmetic_rng_draw(void);
static uint32_t __cdecl hook_fun_cosmetic_rng_full(void);
static void __fastcall hook_fun_candidate_builder(void* course, uint32_t unused_edx,
                                                  void* candidate_storage);
static char __fastcall hook_init_step(void* coord);
static char __fastcall hook_loop_step(void* coord);
static char __fastcall hook_loop_render(void* coord);
static uint32_t __cdecl hook_clk_init(void);
static uint32_t __cdecl hook_clk_loop(void);
static uint32_t __cdecl hook_clk_virtual(void);
static uint32_t __cdecl hook_msg_pump(void);
static void __fastcall hook_input_poll(void* driver_mgr);
static void __fastcall hook_scene_unlock(void* ddraw_mgr, uint32_t unused_edx, uint16_t** pp_pixels);
static void __fastcall hook_hud_unlock(void* ddraw_mgr, uint32_t unused_edx, uint16_t** pp_pixels);
static void __fastcall hook_line_run(void* object, uint32_t unused_edx);
static void __fastcall hook_line_dda(void* object, uint32_t unused_edx);
static void __fastcall hook_face_sort(void* object, uint32_t unused_edx, int count);
static int __fastcall hook_face_prepare(void* object, uint32_t unused_edx);

/* Research-only: dump the prepared object-10 face descriptors after
 * FUN_00413e40 and before FUN_00414140 sorts them. The flat rasterizer reads
 * the prepared colors at face +0x24/+0x26, so this captures the runtime fire
 * gradient inputs instead of the placeholder static face data. */
static void dump_fireball_faces(const void* object, int count) {
    if (count <= 0 || count > 0x100) return;
    const uint32_t tick = g_pending_frame_sim_tick;
    static uint32_t last_tick = 0xFFFFFFFFU;
    if (tick == last_tick) return;
    last_tick = tick;
    const uint8_t* obj = (const uint8_t*)object;
    const uint32_t faces = rd_u32(obj, 0x3cU);
    char path[96];
    char* pp = path;
    pp = append_str(pp, QA_IO_DIR "\\fireball_faces_");
    pp = append_u32_pad6(pp, tick);
    pp = append_str(pp, ".bin");
    *pp = '\0';
    if (faces >= 0x00010000U && faces < 0x7fff0000U) {
        HANDLE bf = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (bf != INVALID_HANDLE_VALUE) {
            DWORD bw = 0;
            WriteFile(bf, (const void*)(uintptr_t)faces,
                      (DWORD)(count * 0x34), &bw, 0);
            CloseHandle(bf);
        }
    }
    pp = path;
    pp = append_str(pp, QA_IO_DIR "\\fireball_faces_");
    pp = append_u32_pad6(pp, tick);
    pp = append_str(pp, ".txt");
    *pp = '\0';
    HANDLE tf = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (tf == INVALID_HANDLE_VALUE) return;
    static char line[512];
    char* q = line;
    q = append_str(q, "tick=");
    q = append_u32(q, tick);
    q = append_str(q, " count=");
    q = append_u32(q, (uint32_t)count);
    q = append_str(q, " faces=");
    q = append_hex32(q, faces);
    q = append_str(q, " shade=");
    q = append_hex32(q, rd_u32(obj, 0x2a4U));
    q = append_str(q, " flag2a6=");
    q = append_hex32(q, rd_u32(obj, 0x2a6U));
    *q++ = '\n';
    DWORD written = 0;
    WriteFile(tf, line, (DWORD)(q - line), &written, 0);
    for (int i = 0; i < count; ++i) {
        const uint8_t* face = (const uint8_t*)(uintptr_t)faces + i * 0x34;
        q = line;
        q = append_str(q, "face ");
        q = append_u32(q, (uint32_t)i);
        q = append_str(q, " w24=");
        q = append_hex32(q, rd_u32(face, 0x24U));
        q = append_str(q, " w28=");
        q = append_hex32(q, rd_u32(face, 0x28U));
        q = append_str(q, " w2c=");
        q = append_hex32(q, rd_u32(face, 0x2cU));
        q = append_str(q, " w30=");
        q = append_hex32(q, rd_u32(face, 0x30U));
        *q++ = '\n';
        WriteFile(tf, line, (DWORD)(q - line), &written, 0);
    }
    CloseHandle(tf);
}

/* Research-only post-FUN_00413e40 snapshot. At this call site the original
 * has transformed object vertices and prepared face depth/light/UV fields,
 * but FUN_00414140 has not yet reordered the visible-face pointer list. The
 * selected scene objects are debris meshes (7..13), plus projectile slot 5
 * when the Swarmer draw probe is enabled. Binary output stays in QA_IO_DIR
 * and has a nine-dword header followed by the
 * 0x1c-byte vertex array, 0x34-byte face array and per-face flag bytes. */
static void dump_destruction_geometry_call(const void* object,
                                          uint32_t object_index,
                                          uint32_t prepared_count) {
    static uint32_t last_tick = 0xFFFFFFFFU;
    static uint32_t call_index = 0U;
    const uint32_t tick = g_pending_frame_sim_tick;
    if (tick != last_tick) {
        last_tick = tick;
        call_index = 0U;
    }
    if (!object || tick == 0xFFFFFFFFU ||
        !((object_index >= 7U && object_index <= 13U) ||
          (g_fun_car_mesh_pixels == 3U && object_index == 1U) ||
          (g_fun_swarmer_mesh_pixels && object_index == 5U) ||
          (g_fun_missile_mesh_pixels && object_index == ((g_fun_missile_mesh_pixels == 2U || g_fun_missile_mesh_pixels == 4U) ? 2U : g_fun_missile_mesh_pixels == 3U ? 4U : 3U)))) return;

    const uint8_t* obj = (const uint8_t*)object;
    const uint32_t faces = rd_u32(obj, 0x3cU);
    const uint32_t face_count = rd_u32(obj, 0x44U);
    const uint32_t vertices = rd_u32(obj, 0x40U);
    const uint32_t vertex_count = rd_u32(obj, 0x48U);
    const uint32_t flags = rd_u32(obj, 0x4cU);
    if (face_count > 256U || vertex_count > 512U ||
        (face_count != 0U &&
         (faces < 0x00010000U || faces >= 0x7fff0000U ||
          flags < 0x00010000U || flags >= 0x7fff0000U)) ||
        (vertex_count != 0U &&
         (vertices < 0x00010000U || vertices >= 0x7fff0000U))) {
        return;
    }

    const uint32_t ordinal = call_index++;
    uint32_t header[9];
    header[0] = 0x3147444dU; /* "MDG1" */
    header[1] = tick;
    header[2] = object_index;
    header[3] = ordinal;
    header[4] = face_count;
    header[5] = vertex_count;
    header[6] = prepared_count;
    header[7] = 0x34U;
    header[8] = 0x1cU;

    char path[256];
    char* pp = path;
    pp = append_str(pp, QA_IO_DIR "\\destruction_geometry_");
    pp = append_u32_pad6(pp, tick);
    pp = append_str(pp, "_");
    pp = append_u32(pp, object_index);
    pp = append_str(pp, "_");
    pp = append_u32(pp, ordinal);
    pp = append_str(pp, ".bin");
    *pp = '\0';
    HANDLE bf = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (bf == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(bf, header, (DWORD)sizeof(header), &written, 0);
    if (vertex_count != 0U) {
        WriteFile(bf, (const void*)(uintptr_t)vertices, vertex_count * 0x1cU,
                  &written, 0);
    }
    if (face_count != 0U) {
        WriteFile(bf, (const void*)(uintptr_t)faces, face_count * 0x34U,
                  &written, 0);
        WriteFile(bf, (const void*)(uintptr_t)flags, face_count, &written, 0);
    }
    CloseHandle(bf);
}

static int __fastcall hook_face_prepare(void* object, uint32_t unused_edx) {
    typedef int (__fastcall *face_prepare_fn)(void*, uint32_t);
    const int prepared_count =
        ((face_prepare_fn)(uintptr_t)TARGET_FACE_PREP)(object, unused_edx);
    if (g_scene_dump && g_race_coord && object &&
        g_pending_frame_sim_tick != 0xFFFFFFFFU) {
        const uint8_t* scene = g_race_coord + 0x843cU;
        uint32_t count = rd_u32(scene, 0x1abfcU);
        if (count > 0x32U) count = 0x32U;
        for (uint32_t i = g_fun_car_mesh_pixels == 3U ? 1U : g_fun_missile_mesh_pixels ? ((g_fun_missile_mesh_pixels == 2U || g_fun_missile_mesh_pixels == 4U) ? 2U : g_fun_missile_mesh_pixels == 3U ? 4U : 3U) : (g_fun_swarmer_mesh_pixels ? 5U : 7U); i <= 13U && i < count; ++i) {
            if (i == 6U) continue;
            if (rd_u32(scene, 0x1a9a4U + i * 4U) ==
                (uint32_t)(uintptr_t)object) {
                dump_destruction_geometry_call(
                    object, i, prepared_count < 0 ? 0U : (uint32_t)prepared_count);
                break;
            }
        }
    }
    return prepared_count;
}

static void __fastcall hook_face_sort(void* object, uint32_t unused_edx, int count) {
    if (g_scene_dump && g_race_coord && object) {
        const uint8_t* scene = g_race_coord + 0x843cU;
        const uint32_t obj10 = rd_u32(scene, 0x1a9a4U + 10U * 4U);
        if ((uint32_t)(uintptr_t)object == obj10) {
            dump_fireball_faces(object, count);
        }
    }
    typedef void (__fastcall *face_sort_fn)(void*, uint32_t, int);
    ((face_sort_fn)(uintptr_t)TARGET_FACE_SORT)(object, unused_edx, count);
}

static void __fastcall hook_flat_face(void* object, uint32_t unused_edx, void* face) {
    if (g_scene_dump && g_race_coord && object && face) {
        const uint8_t* scene = g_race_coord + 0x843cU;
        const uint32_t obj10 = rd_u32(scene, 0x1a9a4U + 10U * 4U);
        if ((uint32_t)(uintptr_t)object == obj10) {
            const uint32_t tick = g_pending_frame_sim_tick;
            char path[96];
            char* pp = path;
            pp = append_str(pp, QA_IO_DIR "\\fireball_flat_");
            pp = append_u32_pad6(pp, tick);
            pp = append_str(pp, ".txt");
            *pp = '\0';
            HANDLE hf = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ,
                                    0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (hf != INVALID_HANDLE_VALUE) {
                static char line[256];
                char* q = line;
                q = append_str(q, "face=");
                q = append_hex32(q, (uint32_t)(uintptr_t)face);
                q = append_str(q, " w24=");
                q = append_hex32(q, rd_u32(face, 0x24U));
                q = append_str(q, " w28=");
                q = append_hex32(q, rd_u32(face, 0x28U));
                q = append_str(q, " w2c=");
                q = append_hex32(q, rd_u32(face, 0x2cU));
                q = append_str(q, " w30=");
                q = append_hex32(q, rd_u32(face, 0x30U));
                q = append_str(q, "\n");
                DWORD written = 0;
                WriteFile(hf, line, (DWORD)(q - line), &written, 0);
                CloseHandle(hf);
            }
        }
    }
    typedef void (__fastcall *flat_face_fn)(void*, uint32_t, void*);
    ((flat_face_fn)(uintptr_t)TARGET_FLAT_FACE)(object, unused_edx, face);
}

static void dump_sprite_region(uint32_t tick, uint32_t obj_addr,
                               const char* suffix, uint32_t addr,
                               uint32_t size) {
    if (addr < 0x00010000U || addr >= 0x7fff0000U) return;
    char fpath[128];
    char* fp = fpath;
    fp = append_str(fp, QA_IO_DIR "\\sprite_");
    fp = append_u32_pad6(fp, tick);
    fp = append_str(fp, "_");
    fp = append_u32(fp, obj_addr);
    fp = append_str(fp, "_");
    fp = append_str(fp, suffix);
    fp = append_str(fp, ".bin");
    *fp = '\0';
    HANDLE bf = CreateFileA(fpath, GENERIC_WRITE, FILE_SHARE_READ, 0,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (bf == INVALID_HANDLE_VALUE) return;
    DWORD bw = 0;
    WriteFile(bf, (const void*)(uintptr_t)addr, size, &bw, 0);
    CloseHandle(bf);
}

/* FUN_LINE_PIXELS=1 (research only). The machine-gun subtype-3 tracer call
 * (0x424400 -> FUN_00437750) is recorded for the first LINE_PIXEL_CALLS calls
 * inside captured frames. Each record: six u32 header words {tick, call index,
 * pitch (pixels), width, height, framebuffer}; the 0x100-byte line object at
 * scene+0x1085c; height rows of {u32 run-table pointer, 128 bytes at that
 * pointer} for the visibility table at object+0x5c; the RGB565 raster before
 * the call; and the same raster after it. The real routine always runs. */
#define LINE_PIXEL_CALLS 8U
#define LINE_PIXEL_RUN_BYTES 128U
typedef void (__fastcall *line_run_fn)(void* object, uint32_t unused_edx);
static uint32_t g_line_pixel_calls = 0U;
static HANDLE g_line_pixel_file = INVALID_HANDLE_VALUE;
static HANDLE g_line_dda_file = INVALID_HANDLE_VALUE;
static int g_line_recording = 0;
static uint32_t g_line_call_index = 0U;

static uint32_t g_line_diag_calls = 0U;
static void __fastcall hook_line_run(void* object, uint32_t unused_edx) {
    uint32_t framebuffer = 0U, pitch = 0U, width = 0U, height = 0U;
    /* Bounded diagnostic: every reached call, recorded or not, so an empty raster
     * dump can be told apart from a routine that never ran. */
    if (g_fun_line_pixels && g_line_diag_calls < 32U) {
        char msg[128];
        char* q = append_str(msg, "INFO line_run call=");
        q = append_u32(q, g_line_diag_calls++);
        q = append_str(q, " pending_tick=");
        q = append_hex32(q, g_pending_frame_sim_tick);
        q = append_str(q, " object=");
        q = append_hex32(q, (uint32_t)(uintptr_t)object);
        *q = '\0';
        write_log_line(msg);
    }
    int record = g_fun_line_pixels && object && g_pending_frame_sim_tick != 0xFFFFFFFFU &&
                 g_line_pixel_calls < LINE_PIXEL_CALLS;
    if (record) {
        framebuffer = rd_u32(object, 0x54U);
        pitch = rd_u32(object, 0x14U);
        width = rd_u32(object, 0x04U);
        height = rd_u32(object, 0x08U);
        if (framebuffer < 0x10000U || framebuffer >= 0x7fff0000U || pitch < width || pitch > 1024U ||
            width == 0U || width > 1024U || height == 0U || height > 480U) {
            record = 0;
        }
    }
    if (record && g_line_pixel_file == INVALID_HANDLE_VALUE) {
        g_line_pixel_file = CreateFileA(QA_IO_DIR "\\fun_line_pixels.bin", GENERIC_WRITE,
                                        FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    }
    if (record && g_line_pixel_file != INVALID_HANDLE_VALUE) {
        const uint32_t call = g_line_pixel_calls++;
        g_line_call_index = call;
        g_line_recording = 1;
        const uint32_t head[] = {g_pending_frame_sim_tick, call, pitch, width, height, framebuffer};
        const uint32_t byte_count = pitch * height * 2U;
        DWORD written = 0U;
        WriteFile(g_line_pixel_file, head, sizeof(head), &written, 0);
        WriteFile(g_line_pixel_file, object, 0x100U, &written, 0);
        const uint32_t table = rd_u32(object, 0x5cU);
        for (uint32_t row = 0U; row < height; ++row) {
            uint8_t run[LINE_PIXEL_RUN_BYTES];
            uint32_t run_address = 0U;
            memset(run, 0, sizeof(run));
            if (table >= 0x10000U && table < 0x7fff0000U) {
                /* Guarded reads: rows outside the routine's clipped range can hold
                 * unmapped table entries (a plain memcpy faulted at row 71 in run
                 * mcr13-v4-mg-line-a). A failed read leaves the row zeroed. */
                uint32_t entry = 0U;
                DWORD got = 0U;
                if (ReadProcessMemory((HANDLE)(uintptr_t)-1, (const void*)(uintptr_t)(table + row * 4U),
                                      &entry, 4U, &got) && got == 4U &&
                    entry >= 0x10000U && entry < 0x7fff0000U) {
                    got = 0U;
                    if (ReadProcessMemory((HANDLE)(uintptr_t)-1, (const void*)(uintptr_t)entry,
                                          run, sizeof(run), &got) && got == sizeof(run)) {
                        run_address = entry;
                    } else {
                        memset(run, 0, sizeof(run));
                    }
                }
            }
            WriteFile(g_line_pixel_file, &run_address, sizeof(run_address), &written, 0);
            WriteFile(g_line_pixel_file, run, sizeof(run), &written, 0);
        }
        WriteFile(g_line_pixel_file, (const void*)(uintptr_t)framebuffer, byte_count, &written, 0);
        ((line_run_fn)(uintptr_t)TARGET_LINE_RUN)(object, unused_edx);
        g_line_recording = 0;
        WriteFile(g_line_pixel_file, (const void*)(uintptr_t)framebuffer, byte_count, &written, 0);
        FlushFileBuffers(g_line_pixel_file);
        return;
    }
    ((line_run_fn)(uintptr_t)TARGET_LINE_RUN)(object, unused_edx);
}

/* DDA entry (call 0x437794 -> FUN_004377a0) of a recorded call: the object after the
 * course-run routine has written its clipped bounds and run-table pointer. Each record:
 * {tick, call index, pitch, width, height, 0}, the 0x100-byte object, then the rows as
 * {u32 pointer, 128 bytes} for the table at object+0x5c. */
static void __fastcall hook_line_dda(void* object, uint32_t unused_edx) {
    if (g_line_recording && object && g_line_dda_file == INVALID_HANDLE_VALUE) {
        g_line_dda_file = CreateFileA(QA_IO_DIR "\\fun_line_dda.bin", GENERIC_WRITE,
                                      FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    }
    if (g_line_recording && object && g_line_dda_file != INVALID_HANDLE_VALUE) {
        const uint32_t height = rd_u32(object, 0x08U);
        const uint32_t width = rd_u32(object, 0x04U);
        const uint32_t pitch = rd_u32(object, 0x14U);
        const uint32_t table = rd_u32(object, 0x5cU);
        const uint32_t head[] = {g_pending_frame_sim_tick, g_line_call_index, pitch, width, height, 0U};
        DWORD written = 0U;
        WriteFile(g_line_dda_file, head, sizeof(head), &written, 0);
        WriteFile(g_line_dda_file, object, 0x100U, &written, 0);
        for (uint32_t row = 0U; row < height && row < 480U; ++row) {
            uint8_t run[LINE_PIXEL_RUN_BYTES];
            uint32_t run_address = 0U;
            memset(run, 0, sizeof(run));
            if (table >= 0x10000U && table < 0x7fff0000U) {
                /* Guarded reads: rows outside the routine's clipped range can hold
                 * unmapped table entries (a plain memcpy faulted at row 71 in run
                 * mcr13-v4-mg-line-a). A failed read leaves the row zeroed. */
                uint32_t entry = 0U;
                DWORD got = 0U;
                if (ReadProcessMemory((HANDLE)(uintptr_t)-1, (const void*)(uintptr_t)(table + row * 4U),
                                      &entry, 4U, &got) && got == 4U &&
                    entry >= 0x10000U && entry < 0x7fff0000U) {
                    got = 0U;
                    if (ReadProcessMemory((HANDLE)(uintptr_t)-1, (const void*)(uintptr_t)entry,
                                          run, sizeof(run), &got) && got == sizeof(run)) {
                        run_address = entry;
                    } else {
                        memset(run, 0, sizeof(run));
                    }
                }
            }
            WriteFile(g_line_dda_file, &run_address, sizeof(run_address), &written, 0);
            WriteFile(g_line_dda_file, run, sizeof(run), &written, 0);
        }
        FlushFileBuffers(g_line_dda_file);
    }
    ((line_run_fn)(uintptr_t)TARGET_LINE_DDA)(object, unused_edx);
}

/* Span dump in the fun_sprite_visibility.bin layout: {tick, rows, flag}, then 256 row records
 * of {count, received, 192 span bytes}. Read-only. */
static void write_rear_sprite_visibility(HANDLE file, const void* object, int* buffer,
                                         uint32_t* counts, uint32_t tick, int flag) {
    const int32_t clip_top = rd_i32(object, 0x5cU);
    const int32_t clip_bottom = rd_i32(object, 0x64U);
    const uint32_t rows = clip_bottom >= clip_top && clip_bottom - clip_top <= 256
        ? (uint32_t)(clip_bottom - clip_top) : 0U;
    const uint32_t vh[] = {tick, rows, (uint32_t)flag};
    DWORD written = 0U;
    WriteFile(file, vh, sizeof(vh), &written, 0);
    for (uint32_t row = 0U; row < 256U; ++row) {
        uint8_t spans[192U]; uint32_t address = 0U, count = 0U;
        DWORD received = 0U, tmp = 0U;
        memset(spans, 0, sizeof(spans));
        if (row < rows) {
            ReadProcessMemory((HANDLE)(uintptr_t)-1, &buffer[row], &address, 4U, &tmp);
            ReadProcessMemory((HANDLE)(uintptr_t)-1, &counts[row], &count, 4U, &tmp);
            if (address >= 0x10000U && address < 0x7fff0000U)
                ReadProcessMemory((HANDLE)(uintptr_t)-1, (const void*)(uintptr_t)address,
                                  spans, sizeof(spans), &received);
        }
        WriteFile(file, &count, sizeof(count), &written, 0);
        WriteFile(file, &received, sizeof(received), &written, 0);
        WriteFile(file, spans, sizeof(spans), &written, 0);
    }
}

static void __fastcall hook_sprite_blit(void* object, uint32_t unused_edx,
                                        int* buffer, uint32_t* counts,
                                        int flag) {
    (void)unused_edx;
    (void)buffer;
    (void)counts;
    (void)flag;
    if (g_scene_dump && object) {
        const uint32_t tick = g_pending_frame_sim_tick;
        const uint32_t obj_addr = (uint32_t)(uintptr_t)object;
        static uint32_t last_tick = 0xFFFFFFFFU;
        static uint32_t last_obj = 0U;
        if (tick != last_tick || obj_addr != last_obj) {
            last_tick = tick;
            last_obj = obj_addr;
            const uint32_t frame = rd_u8(object, 0x68U);
            const uint32_t desc = rd_u32(object, 0x3cU) + frame * 0x10U;
            const uint8_t* descp = (const uint8_t*)(uintptr_t)desc;
            const uint32_t w = rd_u32(descp, 0U) & 0xffffU;
            const uint32_t h = rd_u32(descp, 2U) & 0xffffU;
            const uint32_t xoff = rd_u32(descp, 4U) & 0xffffU;
            const uint32_t yoff = rd_u32(descp, 6U) & 0xffffU;
            const uint32_t color_ptr = rd_u32(descp, 8U);
            const uint32_t alpha_ptr = rd_u32(descp, 0x0cU);
            const uint32_t pal0 = rd_u32(object, 0x7cU);
            const uint32_t pal1 = rd_u32(object, 0x80U);
            char path[128];
            char* pp = path;
            pp = append_str(pp, QA_IO_DIR "\\sprite_");
            pp = append_u32_pad6(pp, tick);
            pp = append_str(pp, "_");
            pp = append_u32(pp, obj_addr);
            pp = append_str(pp, ".txt");
            *pp = '\0';
            HANDLE tf = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0,
                                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (tf != INVALID_HANDLE_VALUE) {
                static char line[512];
                char* q = line;
                q = append_str(q, "tick=");
                q = append_u32(q, tick);
                q = append_str(q, " obj=");
                q = append_hex32(q, obj_addr);
                q = append_str(q, " frame=");
                q = append_u32(q, frame);
                q = append_str(q, " w=");
                q = append_u32(q, w);
                q = append_str(q, " h=");
                q = append_u32(q, h);
                q = append_str(q, " xoff=");
                q = append_u32(q, xoff);
                q = append_str(q, " yoff=");
                q = append_u32(q, yoff);
                q = append_str(q, " color=");
                q = append_hex32(q, color_ptr);
                q = append_str(q, " alpha=");
                q = append_hex32(q, alpha_ptr);
                q = append_str(q, " pal0=");
                q = append_hex32(q, pal0);
                q = append_str(q, " pal1=");
                q = append_hex32(q, pal1);
                q = append_str(q, " pos=");
                q = append_u32(q, rd_u32(object, 0x50U));
                q = append_str(q, ",");
                q = append_u32(q, rd_u32(object, 0x54U));
                q = append_str(q, " clip=");
                q = append_u32(q, rd_u32(object, 0x58U));
                q = append_str(q, ",");
                q = append_u32(q, rd_u32(object, 0x5cU));
                q = append_str(q, ",");
                q = append_u32(q, rd_u32(object, 0x60U));
                q = append_str(q, ",");
                q = append_u32(q, rd_u32(object, 0x64U));
                q = append_str(q, " mask=");
                q = append_hex32(q, rd_u32(object, 0x78U));
                q = append_str(q, "\n");
                DWORD written = 0;
                WriteFile(tf, line, (DWORD)(q - line), &written, 0);
                CloseHandle(tf);
            }
            if (w > 0U && h > 0U && w <= 256U && h <= 256U) {
                dump_sprite_region(tick, obj_addr, "pal0", pal0, 0x200U);
                dump_sprite_region(tick, obj_addr, "pal1", pal1, 0x200U);
                dump_sprite_region(tick, obj_addr, "color", color_ptr, w * h);
                dump_sprite_region(tick, obj_addr, "alpha", alpha_ptr,
                                   (w * h + 1U) / 2U);
            }
        }
    }
    /* One read-only target snapshot at each requested rendered tick. Resolve
     * object identity through the scene queue's car-local source pointer. */
    if (g_fun_car_effect_state && g_race_coord && object &&
        rd_u32(g_race_coord, OFF_COORD_PARTICIPANTS) >= 2U &&
        g_pending_frame_sim_tick != 0xffffffffU) {
        static uint32_t last_tick = 0xffffffffU;
        const uint32_t tick = g_pending_frame_sim_tick;
        const uint8_t* car = g_race_coord + OFF_COORD_CAR0 + 0xbb8U;
        const uint8_t* scene = g_race_coord + 0x843cU;
        const uint32_t base = (uint32_t)(uintptr_t)car;
        const uint32_t count = rd_u32(scene, 0xdee0U);
        int found = 0;
        if (tick != last_tick && count <= 1000U) for (uint32_t i = 0; i < count; ++i) {
            const uint8_t* rec = scene + 0x1b84U + i * 28U;
            const uint32_t source = rd_u32(rec, 0U);
            if (source >= base + 0x30cU && source < base + 0x444U &&
                rd_u32(rec, 0x14U) == (uint32_t)(uintptr_t)object) { found = 1; break; }
        }
        if (found) {
            static HANDLE file = INVALID_HANDLE_VALUE;
            if (file == INVALID_HANDLE_VALUE)
                file = CreateFileA(QA_IO_DIR "\\fun_car_effect_render_state.bin", GENERIC_WRITE,
                                   FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (file != INVALID_HANDLE_VALUE) {
                const uint32_t head[] = {tick, base}; DWORD written = 0U;
                WriteFile(file, head, sizeof(head), &written, 0);
                WriteFile(file, car, 0xbb8U, &written, 0);
                last_tick = tick;
            }
        }
    }
    /* FUN_REAR_SPRITE_PIXELS: rear-object bank blits (scene slots 4..8), pre-blit half. */
    uint32_t rear_slot = 0xffffffffU, rear_framebuffer = 0U;
    if (g_fun_rear_sprite_pixels && g_scene_dump && g_race_coord && object &&
        g_pending_frame_sim_tick != 0xFFFFFFFFU && g_rear_sprite_rows < 96U) {
        const uint8_t* scene = g_race_coord + 0x843cU;
        for (uint32_t k = 4U; k <= 8U && rear_slot == 0xffffffffU; ++k)
            if (rd_u32(scene, 0x1aa6cU + k * 4U) == (uint32_t)(uintptr_t)object) rear_slot = k;
        if (rear_slot != 0xffffffffU) {
            rear_framebuffer = rd_u32(object, 0U);
            if (rear_framebuffer < 0x10000U || rear_framebuffer >= 0x7fff0000U ||
                rd_u32(object, 0x14U) != 640U)
                rear_framebuffer = 0U;
        }
        if (rear_framebuffer) {
            if (g_rear_sprite_file == INVALID_HANDLE_VALUE)
                g_rear_sprite_file = CreateFileA(QA_IO_DIR "\\fun_rear_sprite_pixels.bin", GENERIC_WRITE,
                                                 FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (g_rear_sprite_file != INVALID_HANDLE_VALUE) {
                const uint32_t head[] = {g_pending_frame_sim_tick, 640U, 220U, (uint32_t)flag,
                                         rear_slot, (uint32_t)(uintptr_t)object, 0U, 0U};
                DWORD written = 0U;
                WriteFile(g_rear_sprite_file, head, sizeof(head), &written, 0);
                WriteFile(g_rear_sprite_file, object, 0x80U, &written, 0);
                WriteFile(g_rear_sprite_file, (const void*)(uintptr_t)rear_framebuffer,
                          640U * 220U * 2U, &written, 0);
            }
            if (g_fun_sprite_visibility) {
                if (g_rear_sprite_vis_file == INVALID_HANDLE_VALUE)
                    g_rear_sprite_vis_file = CreateFileA(QA_IO_DIR "\\fun_rear_sprite_visibility.bin", GENERIC_WRITE,
                                                         FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
                if (g_rear_sprite_vis_file != INVALID_HANDLE_VALUE)
                    write_rear_sprite_visibility(g_rear_sprite_vis_file, object, buffer, counts,
                                                 g_pending_frame_sim_tick, flag);
            }
        }
    }
    /* FUN_IMPACT_SPRITE_PIXELS: impact and mine effect blits (scene slots 11..25), pre-blit half. */
    uint32_t impact_slot = 0xffffffffU, impact_framebuffer = 0U;
    if (g_fun_impact_sprite_pixels && g_scene_dump && g_race_coord && object &&
        g_pending_frame_sim_tick != 0xFFFFFFFFU && g_impact_sprite_rows < 96U) {
        const uint8_t* scene = g_race_coord + 0x843cU;
        for (uint32_t k = 11U; k <= 25U && impact_slot == 0xffffffffU; ++k)
            if (rd_u32(scene, 0x1aa6cU + k * 4U) == (uint32_t)(uintptr_t)object) impact_slot = k;
        if (impact_slot != 0xffffffffU) {
            impact_framebuffer = rd_u32(object, 0U);
            if (impact_framebuffer < 0x10000U || impact_framebuffer >= 0x7fff0000U ||
                rd_u32(object, 0x14U) != 640U)
                impact_framebuffer = 0U;
        }
        if (impact_framebuffer) {
            if (g_impact_sprite_file == INVALID_HANDLE_VALUE)
                g_impact_sprite_file = CreateFileA(QA_IO_DIR "\\fun_impact_sprite_pixels.bin", GENERIC_WRITE,
                                                   FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (g_impact_sprite_file != INVALID_HANDLE_VALUE) {
                const uint32_t head[] = {g_pending_frame_sim_tick, 640U, 220U, (uint32_t)flag,
                                         impact_slot, (uint32_t)(uintptr_t)object, 0U, 0U};
                DWORD written = 0U;
                WriteFile(g_impact_sprite_file, head, sizeof(head), &written, 0);
                WriteFile(g_impact_sprite_file, object, 0x80U, &written, 0);
                WriteFile(g_impact_sprite_file, (const void*)(uintptr_t)impact_framebuffer,
                          640U * 220U * 2U, &written, 0);
            }
            if (g_fun_sprite_visibility) {
                if (g_impact_sprite_vis_file == INVALID_HANDLE_VALUE)
                    g_impact_sprite_vis_file = CreateFileA(QA_IO_DIR "\\fun_impact_sprite_visibility.bin", GENERIC_WRITE,
                                                           FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
                if (g_impact_sprite_vis_file != INVALID_HANDLE_VALUE)
                    write_rear_sprite_visibility(g_impact_sprite_vis_file, object, buffer, counts,
                                                 g_pending_frame_sim_tick, flag);
            }
        }
    }
    static HANDLE pixel_file = INVALID_HANDLE_VALUE;
    static uint32_t pixel_rows = 0U;
    uint32_t framebuffer = 0U, pitch = 0U;
    if (((g_fun_sprite_pixels && g_scene_dump) || g_fun_fireball_pixels || g_fun_car_effect_pixels || g_fun_hit_effect_pixels || g_fun_nitro_pixels) && g_race_coord && object &&
        g_pending_frame_sim_tick != 0xFFFFFFFFU && pixel_rows < 96U) {
        const uint8_t* scene = g_race_coord + 0x843cU;
        const uint32_t tick = g_pending_frame_sim_tick;
        const uint32_t frame = rd_u8(object, 0x68U);
        const uint32_t desc = rd_u32(object, 0x3cU) + frame * 0x10U;
        uint8_t dims[4] = {0}; DWORD received = 0U;
        if (desc >= 0x10000U && desc < 0x7fff0000U)
            ReadProcessMemory((HANDLE)(uintptr_t)-1, (const void*)(uintptr_t)desc, dims, sizeof(dims), &received);
        const uint32_t w = (uint32_t)dims[0] | ((uint32_t)dims[1] << 8U);
        const uint32_t h = (uint32_t)dims[2] | ((uint32_t)dims[3] << 8U);
        /* Fingerprints are restricted to two captured fire-bank
         * frames; the resulting pixels are checked against the local fire bank. */
        const int fireball = !g_fun_car_effect_pixels && g_fun_fireball_pixels && received == sizeof(dims) &&
            ((tick == 600U && frame == 1U && w == 90U && h == 96U) ||
             (tick == 605U && frame == 2U && w == 70U && h == 68U));
        /* Identify the target's car-local sprite through its scene source,
         * without assuming an allocation address across runs. */
        int car_effect = 0;
        if (g_fun_car_effect_pixels && tick == 600U) {
            const uint32_t car = (uint32_t)(uintptr_t)(g_race_coord + OFF_COORD_CAR0 + 0xbb8U);
            const uint32_t count = rd_u32(scene, 0xdee0U);
            if (count <= 1000U) for (uint32_t i = 0; i < count; ++i) {
                const uint8_t* rec = scene + 0x1b84U + i * 28U;
                const uint32_t source = rd_u32(rec, 0U);
                if (source >= car + 0x30cU && source < car + 0x444U &&
                    rd_u32(rec, 0x14U) == (uint32_t)(uintptr_t)object) {
                    car_effect = 1;
                    break;
                }
            }
        }
        /* A captured target-attached impact entry points to its transformed
         * XYZ at slot+0x0c. Resolve the live sprite object from the queue. */
        int hit_effect = 0;
        if ((g_fun_hit_effect_pixels == 1U && (tick == 596U || tick == 600U ||
                                               tick == 605U || tick == 629U)) ||
            (g_fun_hit_effect_pixels == 2U && (tick == 529U || tick == 530U ||
                                               tick == 538U || tick == 545U))) {
            const uint8_t* manager = g_race_coord + 0x3a334U;
            const uint32_t count = rd_u32(manager, 0x13b0U);
            const uint32_t scene_count = rd_u32(scene, 0xdee0U);
            if (count <= 140U && scene_count <= 1000U) {
                for (uint32_t i = 0U; i < count && !hit_effect; ++i) {
                    const uint8_t* slot = manager + i * 36U;
                    const uint32_t id = rd_u32(slot, 0x18U) & 0xffffU;
                    const int attached = rd_u8(slot, 0x1fU) != 0xffU;
                    if (g_fun_hit_effect_pixels == 1U && (id != 16U || rd_u8(slot, 0x1fU) != 1U)) continue;
                    if (g_fun_hit_effect_pixels == 2U && id != 15U && id != 18U) continue;
                    for (uint32_t j = 0U; j < scene_count; ++j) {
                        const uint8_t* rec = scene + 0x1b84U + j * 28U;
                        if (rd_u32(rec, 0U) == (uint32_t)(uintptr_t)(slot + (attached ? 12U : 0U)) &&
                            rd_u32(rec, 0x14U) == (uint32_t)(uintptr_t)object) {
                            hit_effect = 1; break;
                        }
                    }
                }
            }
        }
        /* Flame blits: the sprite object selected by participant 0's car+0x300 index. */
        int nitro_flame = 0;
        if (g_fun_nitro_pixels && tick >= g_fun_nitro_trace_start && tick <= g_fun_nitro_trace_end) {
            const uint32_t sprite_index = rd_u32(g_race_coord + OFF_COORD_CAR0, 0x300U);
            if (sprite_index < 256U &&
                rd_u32(scene, 0x1aa6cU + sprite_index * 4U) == (uint32_t)(uintptr_t)object)
                nitro_flame = 1;
        }
        if (hit_effect || car_effect || nitro_flame || fireball || (!g_fun_hit_effect_pixels && !g_fun_car_effect_pixels && !g_fun_fireball_pixels && g_fun_sprite_pixels && g_scene_dump &&
            rd_u32(scene, 0x1aa6cU + (g_fun_sprite_pixels == 2U ? 1U : g_fun_sprite_pixels == 3U ? 2U : 3U) * 4U) == (uint32_t)(uintptr_t)object)) {
            framebuffer = rd_u32(object, 0U);
            pitch = rd_u32(object, 0x14U);
            if (framebuffer < 0x10000U || framebuffer >= 0x7fff0000U || pitch != 640U)
                framebuffer = 0U;
            if (framebuffer && pixel_file == INVALID_HANDLE_VALUE)
                pixel_file = CreateFileA(nitro_flame ? QA_IO_DIR "\\fun_nitro_pixels.bin" : hit_effect ? QA_IO_DIR "\\fun_hit_effect_pixels.bin" : car_effect ? QA_IO_DIR "\\fun_car_effect_pixels.bin" : fireball ? QA_IO_DIR "\\fun_fireball_pixels.bin" : QA_IO_DIR "\\fun_sprite_pixels.bin", GENERIC_WRITE,
                                         FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (framebuffer && pixel_file != INVALID_HANDLE_VALUE) {
                const uint32_t head[] = {g_pending_frame_sim_tick, pitch, 220U, (uint32_t)flag};
                DWORD written = 0U;
                WriteFile(pixel_file, head, sizeof(head), &written, 0);
                WriteFile(pixel_file, object, 0x80U, &written, 0);
                WriteFile(pixel_file, (const void*)(uintptr_t)framebuffer, pitch * 220U * 2U, &written, 0);
                if (g_fun_sprite_visibility) {
                    static HANDLE vis_file = INVALID_HANDLE_VALUE;
                    if (vis_file == INVALID_HANDLE_VALUE)
                        vis_file = CreateFileA(hit_effect ? QA_IO_DIR "\\fun_hit_effect_visibility.bin" : car_effect ? QA_IO_DIR "\\fun_car_effect_visibility.bin" : fireball ? QA_IO_DIR "\\fun_fireball_visibility.bin" : QA_IO_DIR "\\fun_sprite_visibility.bin", GENERIC_WRITE,
                                               FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
                    if (vis_file != INVALID_HANDLE_VALUE) {
                        const int32_t clip_top = rd_i32(object, 0x5cU);
                        const int32_t clip_bottom = rd_i32(object, 0x64U);
                        const uint32_t rows = clip_bottom >= clip_top && clip_bottom - clip_top <= 256
                            ? (uint32_t)(clip_bottom - clip_top) : 0U;
                        const uint32_t vh[] = {g_pending_frame_sim_tick, rows, (uint32_t)flag};
                        WriteFile(vis_file, vh, sizeof(vh), &written, 0);
                        for (uint32_t row = 0U; row < 256U; ++row) {
                            uint8_t spans[192U]; uint32_t address = 0U, count = 0U;
                            DWORD received = 0U, tmp = 0U;
                            memset(spans, 0, sizeof(spans));
                            if (row < rows) {
                                ReadProcessMemory((HANDLE)(uintptr_t)-1, &buffer[row], &address, 4U, &tmp);
                                ReadProcessMemory((HANDLE)(uintptr_t)-1, &counts[row], &count, 4U, &tmp);
                                if (address >= 0x10000U && address < 0x7fff0000U)
                                    ReadProcessMemory((HANDLE)(uintptr_t)-1, (const void*)(uintptr_t)address,
                                                      spans, sizeof(spans), &received);
                            }
                            WriteFile(vis_file, &count, sizeof(count), &written, 0);
                            WriteFile(vis_file, &received, sizeof(received), &written, 0);
                            WriteFile(vis_file, spans, sizeof(spans), &written, 0);
                        }
                    }
                }
            } else framebuffer = 0U;
        }
    }
    typedef void (__fastcall *sprite_blit_fn)(void*, uint32_t, int*, uint32_t*,
                                              int);
    ((sprite_blit_fn)(uintptr_t)TARGET_SPRITE_BLIT)(object, unused_edx, buffer,
                                                    counts, flag);
    if (rear_framebuffer && g_rear_sprite_file != INVALID_HANDLE_VALUE) {
        DWORD written = 0U;
        WriteFile(g_rear_sprite_file, (const void*)(uintptr_t)rear_framebuffer,
                  640U * 220U * 2U, &written, 0);
        ++g_rear_sprite_rows;
    }
    if (impact_framebuffer && g_impact_sprite_file != INVALID_HANDLE_VALUE) {
        DWORD written = 0U;
        WriteFile(g_impact_sprite_file, (const void*)(uintptr_t)impact_framebuffer,
                  640U * 220U * 2U, &written, 0);
        ++g_impact_sprite_rows;
    }
    if (framebuffer) {
        DWORD written = 0U;
        WriteFile(pixel_file, (const void*)(uintptr_t)framebuffer, pitch * 220U * 2U, &written, 0);
        ++pixel_rows;
    }
}

/* Bounded call sequence and framebuffer samples for the three r146 residuals. */
static void trace_swarmer_order(uint32_t code, uint32_t buffer, uint32_t object) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    static uint32_t rows = 0U;
    if (!g_fun_swarmer_order_trace ||
        (g_fun_swarmer_order_trace == 1U && g_pending_frame_sim_tick != 510U) ||
        (g_fun_swarmer_order_trace == 2U && g_pending_frame_sim_tick != 529U) || rows >= 256U ||
        buffer < 0x10000U || buffer >= 0x7fff0000U) return;
    if (file == INVALID_HANDLE_VALUE)
        file = CreateFileA(QA_IO_DIR "\\fun_swarmer_order.bin", GENERIC_WRITE,
            FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (file != INVALID_HANDLE_VALUE) {
        const uint16_t* pixels = (const uint16_t*)(uintptr_t)buffer;
        const uint32_t row[] = {g_pending_frame_sim_tick, code, buffer, object,
            g_fun_swarmer_order_trace == 2U ? pixels[104U * 640U + 350U] : pixels[82U * 640U + 268U],
            g_fun_swarmer_order_trace == 2U ? pixels[105U * 640U + 354U] : pixels[82U * 640U + 269U],
            g_fun_swarmer_order_trace == 2U ? pixels[106U * 640U + 358U] : pixels[82U * 640U + 270U]};
        DWORD written = 0U;
        if (WriteFile(file, row, sizeof(row), &written, 0) && written == sizeof(row)) ++rows;
    }
}

/* Distinguish the unsorted smoke pass from the depth-sorted type-2 path. */
static void __fastcall hook_swarmer_smoke_pass(void* ctx, uint32_t unused) {
    uint32_t buffer = ctx ? rd_u32(ctx, 0x2800U) : 0U;
    if (ctx && rd_u32(ctx, 0x2890U) == 640U)
        trace_swarmer_order(7U, buffer, (uint32_t)(uintptr_t)ctx);
    ((void (__fastcall *)(void*, uint32_t))(uintptr_t)0x00439eb0U)(ctx, unused);
    if (buffer) trace_swarmer_order(8U, buffer, (uint32_t)(uintptr_t)ctx);
}

static void __fastcall hook_swarmer_smoke_sorted(void* ctx, uint32_t unused) {
    uint32_t buffer = ctx ? rd_u32(ctx, 0x2800U) : 0U;
    if (ctx && rd_u32(ctx, 0x2890U) == 640U)
        trace_swarmer_order(9U, buffer, (uint32_t)(uintptr_t)ctx);
    ((void (__fastcall *)(void*, uint32_t))(uintptr_t)0x00439eb0U)(ctx, unused);
    if (buffer) trace_swarmer_order(10U, buffer, (uint32_t)(uintptr_t)ctx);
}

/* Read-only original type-0 projectile draw. Identity is resolved from the
 * scene's live object slot, not a process-specific allocation address. */
static void __fastcall hook_swarmer_mesh_draw(void* object, uint32_t unused,
                                               void* spans, void* counts,
                                               int layer, int flags) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    static HANDLE car_file = INVALID_HANDLE_VALUE;
    static HANDLE missile_file = INVALID_HANDLE_VALUE;
    static uint32_t rows = 0U, car_rows = 0U;
    uint32_t framebuffer = 0U, car_framebuffer = 0U;
    uint32_t missile_framebuffer = 0U;
    const uint32_t tick = g_pending_frame_sim_tick;
    if (g_fun_missile_mesh_pixels && g_race_coord && object && rows < 24U &&
        ((g_fun_missile_mesh_pixels == 4U && (tick == 504U || tick == 544U)) ||
         (g_fun_missile_mesh_pixels != 4U && (tick == 504U || tick == 510U)))) {
        const uint8_t* scene = g_race_coord + 0x843cU;
        const uint32_t slot = (g_fun_missile_mesh_pixels == 2U || g_fun_missile_mesh_pixels == 4U) ? 2U : g_fun_missile_mesh_pixels == 3U ? 4U : 3U;
        if (rd_u32(scene, 0x1a9a4U + slot * 4U) == (uint32_t)(uintptr_t)object &&
            rd_u32(object, 0x14U) == 640U) {
            missile_framebuffer = rd_u32(object, 0U);
            if (missile_framebuffer < 0x10000U || missile_framebuffer >= 0x7fff0000U)
                missile_framebuffer = 0U;
            if (missile_framebuffer && missile_file == INVALID_HANDLE_VALUE)
                missile_file = CreateFileA(g_fun_missile_mesh_pixels == 2U ?
                    QA_IO_DIR "\\fun_homing_mesh_pixels.bin" : g_fun_missile_mesh_pixels == 3U ?
                    QA_IO_DIR "\\fun_emp_missile_mesh_pixels.bin" : QA_IO_DIR "\\fun_missile_mesh_pixels.bin", GENERIC_WRITE,
                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (missile_framebuffer && missile_file != INVALID_HANDLE_VALUE) {
                const uint32_t head[] = {tick, 640U, 220U, (uint32_t)layer, (uint32_t)flags};
                DWORD written = 0U;
                WriteFile(missile_file, head, sizeof(head), &written, 0);
                WriteFile(missile_file, object, 0x2e8U, &written, 0);
                WriteFile(missile_file, (const void*)(uintptr_t)missile_framebuffer, 640U * 220U * 2U, &written, 0);
            } else missile_framebuffer = 0U;
        }
    }
    if (g_fun_swarmer_mesh_pixels && g_race_coord && object && rows < 24U &&
        (tick == 504U || tick == 510U)) {
        const uint8_t* scene = g_race_coord + 0x843cU;
        if (rd_u32(scene, 0x1a9a4U + 5U * 4U) == (uint32_t)(uintptr_t)object) {
            framebuffer = rd_u32(object, 0U);
            const uint32_t pitch = rd_u32(object, 0x14U);
            if (framebuffer < 0x10000U || framebuffer >= 0x7fff0000U || pitch != 640U)
                framebuffer = 0U;
            if (framebuffer && file == INVALID_HANDLE_VALUE)
                file = CreateFileA(QA_IO_DIR "\\fun_swarmer_mesh_pixels.bin", GENERIC_WRITE,
                                   FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (framebuffer && file != INVALID_HANDLE_VALUE) {
                const uint32_t head[] = {tick, pitch, 220U, (uint32_t)layer, (uint32_t)flags};
                DWORD written = 0U;
                WriteFile(file, head, sizeof(head), &written, 0);
                WriteFile(file, object, 0x2e8U, &written, 0);
                WriteFile(file, (const void*)(uintptr_t)framebuffer, pitch * 220U * 2U, &written, 0);
            } else framebuffer = 0U;
        }
    }
    if (g_fun_car_mesh_pixels && g_race_coord && object && car_rows < 4U &&
        ((g_fun_car_mesh_pixels == 1U && (tick == 504U || tick == 510U)) ||
         (g_fun_car_mesh_pixels == 2U && (tick == 529U || tick == 538U)) ||
         (g_fun_car_mesh_pixels == 3U && (tick == 545U || tick == 560U)))) {
        const uint8_t* scene = g_race_coord + 0x843cU;
        const uint32_t car_slot = g_fun_car_mesh_pixels >= 2U ? 1U : 0U;
        if (rd_u32(scene, 0x1a9a4U + car_slot * 4U) == (uint32_t)(uintptr_t)object) {
            car_framebuffer = rd_u32(object, 0U);
            if (car_framebuffer < 0x10000U || car_framebuffer >= 0x7fff0000U ||
                rd_u32(object, 0x14U) != 640U) car_framebuffer = 0U;
            if (car_framebuffer && car_file == INVALID_HANDLE_VALUE)
                car_file = CreateFileA(QA_IO_DIR "\\fun_car_mesh_pixels.bin", GENERIC_WRITE,
                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (car_framebuffer && car_file != INVALID_HANDLE_VALUE) {
                const uint32_t header[] = {tick, 640U, 220U, (uint32_t)layer, (uint32_t)flags};
                DWORD written = 0U;
                WriteFile(car_file, header, sizeof(header), &written, 0);
                WriteFile(car_file, object, 0x2e8U, &written, 0);
                WriteFile(car_file, (const void*)(uintptr_t)car_framebuffer,
                    640U * 220U * 2U, &written, 0);
            } else car_framebuffer = 0U;
        }
    }
    uint32_t order_buffer = 0U, order_code = 0U;
    if (g_fun_swarmer_order_trace && g_race_coord && object && rd_u32(object, 0x14U) == 640U) {
        const uint8_t* scene = g_race_coord + 0x843cU;
        if (rd_u32(scene, 0x1a9a4U + 5U * 4U) == (uint32_t)(uintptr_t)object) order_code = 3U;
        else if (rd_u32(scene, 0x1a9a4U) == (uint32_t)(uintptr_t)object) order_code = 5U;
        else if (g_fun_swarmer_order_trace == 2U &&
                 rd_u32(scene, 0x1a9a4U + 1U * 4U) == (uint32_t)(uintptr_t)object) order_code = 11U;
        if (order_code) { order_buffer = rd_u32(object, 0U); trace_swarmer_order(order_code, order_buffer, (uint32_t)(uintptr_t)object); }
    }
    typedef void (__fastcall *mesh_draw_fn)(void*, uint32_t, void*, void*, int, int);
    ((mesh_draw_fn)(uintptr_t)0x004137a0U)(object, unused, spans, counts, layer, flags);
    if (order_buffer) trace_swarmer_order(order_code + 1U, order_buffer, (uint32_t)(uintptr_t)object);
    if (missile_framebuffer) {
        DWORD written = 0U;
        WriteFile(missile_file, (const void*)(uintptr_t)missile_framebuffer, 640U * 220U * 2U, &written, 0);
        ++rows;
    }
    if (framebuffer) {
        DWORD written = 0U;
        WriteFile(file, (const void*)(uintptr_t)framebuffer, 640U * 220U * 2U, &written, 0);
        ++rows;
    }
    if (car_framebuffer) {
        DWORD written = 0U;
        WriteFile(car_file, (const void*)(uintptr_t)car_framebuffer,
            640U * 220U * 2U, &written, 0);
        ++car_rows;
    }
}

/* Capture the local original ground-shadow draw, bounded to the prepared
 * first Laser frame. The call-through preserves the original rendering. */
static void __fastcall hook_fun_shadow(void* object, uint32_t unused_edx,
                                       void* pixels, void* visibility, int flag) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    static uint32_t rows = 0U;
    static HANDLE swarmer_file = INVALID_HANDLE_VALUE;
    static uint32_t swarmer_rows = 0U;
    uint32_t framebuffer = 0U, pitch = 0U, swarmer_framebuffer = 0U;
    const uint32_t tick = g_pending_frame_sim_tick;
    if (g_fun_shadow_pixels && object && tick == 504U && rows < 8U) {
        framebuffer = rd_u32(object, 0x104U);
        pitch = rd_u32(object, 0x108U);
        if (framebuffer < 0x10000U || framebuffer >= 0x7fff0000U || pitch != 640U)
            framebuffer = 0U;
        if (framebuffer && file == INVALID_HANDLE_VALUE)
            file = CreateFileA(QA_IO_DIR "\\fun_shadow_pixels.bin", GENERIC_WRITE,
                FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (framebuffer && file != INVALID_HANDLE_VALUE) {
            const uint32_t header[] = {tick, pitch, 220U, (uint32_t)flag};
            DWORD written = 0U;
            WriteFile(file, header, sizeof(header), &written, 0);
            WriteFile(file, object, 0x2b0U, &written, 0);
            WriteFile(file, (const void*)(uintptr_t)framebuffer, pitch * 220U * 2U, &written, 0);
        } else framebuffer = 0U;
    }
    if (g_fun_swarmer_shadow_pixels && g_race_coord && object && swarmer_rows < 24U &&
        ((g_fun_swarmer_shadow_pixels == 1U && (tick == 504U || tick == 510U)) ||
         (g_fun_swarmer_shadow_pixels == 2U && (tick == 529U || tick == 538U)) ||
         (g_fun_swarmer_shadow_pixels == 3U && (tick == 504U || tick == 544U)))) {
        const uint8_t* scene = g_race_coord + 0x843cU;
        const uint32_t index = g_fun_swarmer_shadow_pixels == 2U ? 1U :
            g_fun_swarmer_shadow_pixels == 3U ? 2U : 5U;
        if (rd_u32(scene, 0x1a9a4U + index * 4U) == (uint32_t)(uintptr_t)object) {
            swarmer_framebuffer = rd_u32(object, 0x104U);
            if (swarmer_framebuffer < 0x10000U || swarmer_framebuffer >= 0x7fff0000U ||
                rd_u32(object, 0x108U) != 640U) swarmer_framebuffer = 0U;
            if (swarmer_framebuffer && swarmer_file == INVALID_HANDLE_VALUE)
                swarmer_file = CreateFileA(QA_IO_DIR "\\fun_swarmer_shadow_pixels.bin", GENERIC_WRITE,
                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (swarmer_framebuffer && swarmer_file != INVALID_HANDLE_VALUE) {
                const uint32_t header[] = {tick, 640U, 220U, (uint32_t)flag};
                DWORD written = 0U;
                WriteFile(swarmer_file, header, sizeof(header), &written, 0);
                WriteFile(swarmer_file, object, 0x2b0U, &written, 0);
                WriteFile(swarmer_file, (const void*)(uintptr_t)swarmer_framebuffer,
                    640U * 220U * 2U, &written, 0);
            } else swarmer_framebuffer = 0U;
        }
    }
    typedef void (__fastcall *shadow_fn)(void*, uint32_t, void*, void*, int);
    ((shadow_fn)(uintptr_t)0x00413a10U)(object, unused_edx, pixels, visibility, flag);
    if (framebuffer) {
        DWORD written = 0U;
        WriteFile(file, (const void*)(uintptr_t)framebuffer, pitch * 220U * 2U, &written, 0);
        ++rows;
    }
    if (swarmer_framebuffer) {
        DWORD written = 0U;
        WriteFile(swarmer_file, (const void*)(uintptr_t)swarmer_framebuffer,
            640U * 220U * 2U, &written, 0);
        ++swarmer_rows;
    }
}

/* Read-only call-through of the subtype-4 projectile draw. Rows record tick,
 * original call arguments, and the renderer context before draw (0x646 bytes).
 * The context includes process-local pointers and is kept in ignored qa-io. */
static void __fastcall hook_weapon_visual(void* ctx, uint32_t unused_edx,
                                          void* pixels, void* visibility, int flag) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    static uint32_t rows = 0U;
    const uint32_t tick = g_pending_frame_sim_tick;
    if (ctx && tick != 0xFFFFFFFFU && rows < 256U) {
        if (file == INVALID_HANDLE_VALUE)
            file = CreateFileA(QA_IO_DIR "\\fun_weapon_visual.bin", GENERIC_WRITE,
                               FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (file != INVALID_HANDLE_VALUE) {
            const uint32_t header[4] = {tick, (uint32_t)(uintptr_t)pixels,
                (uint32_t)(uintptr_t)visibility, (uint32_t)flag};
            DWORD written = 0U;
            WriteFile(file, header, sizeof(header), &written, 0);
            WriteFile(file, ctx, 0x646U, &written, 0);
            ++rows;
        }
    }
    /* Capture the already-sorted scene list, without altering game state. */
    if (g_fun_scene_order_trace && g_race_coord && ctx && tick != 0xFFFFFFFFU) {
        static HANDLE order_file = INVALID_HANDLE_VALUE;
        static uint32_t order_rows = 0U;
        static uint32_t nodes[256U][8U];
        const uint8_t* scene = g_race_coord + 0x843cU;
        if (order_rows < 64U && (const uint8_t*)ctx == scene + 0x1a5c4U) {
            uint32_t address = rd_u32(scene, 0x1ac04U), count = 0U;
            const uint32_t head = address;
            while (address >= 0x10000U && address < 0x7fff0000U && count < 256U) {
                DWORD received = 0U;
                memset(nodes[count], 0, sizeof(nodes[count]));
                nodes[count][0] = address;
                if (!ReadProcessMemory((HANDLE)(uintptr_t)-1, (const void*)(uintptr_t)address,
                                       &nodes[count][1], 28U, &received) || received != 28U) break;
                address = nodes[count][5]; /* node + 0x10 */
                ++count;
            }
            const uint32_t header[8] = {tick, (uint32_t)(uintptr_t)scene,
                (uint32_t)(uintptr_t)ctx, head, count, address,
                rd_u32(scene, 0x1a9a4U), rd_u32(scene, 0x1a9a8U)};
            DWORD written = 0U;
            if (order_file == INVALID_HANDLE_VALUE)
                order_file = CreateFileA(QA_IO_DIR "\\fun_scene_order.bin", GENERIC_WRITE,
                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (order_file != INVALID_HANDLE_VALUE) {
                WriteFile(order_file, header, sizeof(header), &written, 0);
                WriteFile(order_file, nodes, count * sizeof(nodes[0]), &written, 0);
                ++order_rows;
            }
        }
    }
    /* Opt-in bounded snapshots of the original call's row-pointer table and
     * span backing storage. ReadProcessMemory avoids dereferencing invalid
     * pointers; read failures are recorded and never change the game draw. */
    if (g_fun_weapon_visual_visibility && ctx && tick != 0xFFFFFFFFU) {
        static HANDLE vis_file = INVALID_HANDLE_VALUE;
        static uint32_t vis_rows = 0U;
        if (vis_rows < 64U) {
            static uint8_t pointer_table[0x304U], span_buffer[0x1000U];
            DWORD ntable = 0U, nspans = 0U, written = 0U;
            memset(pointer_table, 0, sizeof(pointer_table));
            memset(span_buffer, 0, sizeof(span_buffer));
            const BOOL table_ok = ReadProcessMemory((HANDLE)(uintptr_t)-1, pixels, pointer_table, sizeof(pointer_table), &ntable);
            const BOOL spans_ok = ReadProcessMemory((HANDLE)(uintptr_t)-1, visibility, span_buffer, sizeof(span_buffer), &nspans);
            const uint32_t header[8] = {tick, (uint32_t)(uintptr_t)pixels,
                (uint32_t)(uintptr_t)visibility, (uint32_t)flag, ntable, nspans,
                (uint32_t)table_ok, (uint32_t)spans_ok};
            if (vis_file == INVALID_HANDLE_VALUE)
                vis_file = CreateFileA(QA_IO_DIR "\\fun_weapon_visibility.bin", GENERIC_WRITE,
                                       FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (vis_file != INVALID_HANDLE_VALUE) {
                WriteFile(vis_file, header, sizeof(header), &written, 0);
                WriteFile(vis_file, pointer_table, sizeof(pointer_table), &written, 0);
                WriteFile(vis_file, span_buffer, sizeof(span_buffer), &written, 0);
                /* Each pointer is separately backed; capture up to 128 bytes
                 * per row and record failed or partial safe reads. */
                for (uint32_t row = 0; row < 0x304U / 4U; ++row) {
                    uint8_t row_data[128U];
                    uint32_t address = 0U;
                    DWORD count = 0U;
                    memset(row_data, 0, sizeof(row_data));
                    memcpy(&address, pointer_table + row * 4U, 4U);
                    if (table_ok && address >= 0x10000U && address < 0x7fff0000U)
                        ReadProcessMemory((HANDLE)(uintptr_t)-1, (const void*)(uintptr_t)address,
                                          row_data, sizeof(row_data), &count);
                    WriteFile(vis_file, &count, sizeof(count), &written, 0);
                    WriteFile(vis_file, row_data, sizeof(row_data), &written, 0);
                }
                ++vis_rows;
            }
        }
    }
    /* Optional exact before/after viewport buffers. Dimensions and pointer are
     * taken from the original renderer context, with strict bounds. */
    static HANDLE pixel_file = INVALID_HANDLE_VALUE;
    static uint32_t pixel_rows = 0U;
    uint32_t framebuffer = 0U, pitch = 0U, height = 0U;
    if (g_fun_weapon_visual_pixels && ctx && tick != 0xFFFFFFFFU && pixel_rows < 64U) {
        framebuffer = rd_u32(ctx, 0xb4U);
        pitch = rd_u32(ctx, 0x144U);
        height = rd_u32(ctx, 0x148U);
        if (framebuffer < 0x10000U || framebuffer >= 0x7fff0000U ||
            pitch == 0U || pitch > 1024U || height == 0U || height > 768U) framebuffer = 0U;
        if (framebuffer && pixel_file == INVALID_HANDLE_VALUE)
            pixel_file = CreateFileA(QA_IO_DIR "\\fun_weapon_visual_pixels.bin", GENERIC_WRITE,
                                     FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (framebuffer && pixel_file != INVALID_HANDLE_VALUE) {
            const uint32_t header[4] = {tick, pitch, height, (uint32_t)flag};
            DWORD written = 0U;
            WriteFile(pixel_file, header, sizeof(header), &written, 0);
            WriteFile(pixel_file, (const void*)(uintptr_t)framebuffer,
                      pitch * height * 2U, &written, 0);
        } else framebuffer = 0U;
    }
    typedef void (__fastcall *weapon_visual_fn)(void*, uint32_t, void*, void*, int);
    ((weapon_visual_fn)(uintptr_t)0x00437e70U)(ctx, unused_edx, pixels, visibility, flag);
    if (framebuffer) {
        DWORD written = 0U;
        WriteFile(pixel_file, (const void*)(uintptr_t)framebuffer,
                  pitch * height * 2U, &written, 0);
        ++pixel_rows;
    }
}

/* At FUN_00439eb0's only FUN_0043a090 call (0x439f25), append one record per
 * quad of a captured frame to smoke_quads.bin: tick, the 0x50-byte quad, its
 * four 0x28-byte projected vertices and the 0x18-byte first puff. */
static void __fastcall hook_smoke_quad(void* ctx, uint32_t unused_edx,
                                       const uint8_t* quad) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    const uint32_t tick = g_pending_frame_sim_tick;
    if (g_smoke_dump && tick != 0xFFFFFFFFU && quad) {
        if (file == INVALID_HANDLE_VALUE) {
            file = CreateFileA(QA_IO_DIR "\\smoke_quads.bin", GENERIC_WRITE,
                               FILE_SHARE_READ, 0, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, 0);
        }
        if (file != INVALID_HANDLE_VALUE) {
            DWORD bw = 0;
            WriteFile(file, &tick, 4U, &bw, 0);
            WriteFile(file, quad, 0x50U, &bw, 0);
            for (unsigned int i = 0; i < 4U; ++i) {
                WriteFile(file,
                          (const void*)(uintptr_t)rd_u32(quad, i * 4U),
                          0x28U, &bw, 0);
            }
            WriteFile(file,
                      (const void*)(uintptr_t)(rd_u32(quad, 0x2cU) - 0x13U),
                      0x18U, &bw, 0);
        }
    }
    /* At the two residual frames, record the same screen pixels immediately
     * before and after each original quad.  Keep this research trace opt-in via
     * SMOKE_DUMP, and never alter the rasterizer or its input. */
    uint16_t before[11];
    uint16_t after[11];
    int trace_pixels = 0;
    uint32_t pitch = 0U;
    uint32_t buffer = 0U;
    static const uint16_t xs[11] = {292,292,292,292,292,292,292,292,292,292,298};
    static const uint16_t ys[11] = {228,229,230,231,232,233,234,235,236,237,236};
    if ((tick == 240U || tick == 359U) && ctx && quad) {
        const uint8_t* c = (const uint8_t*)ctx;
        buffer = rd_u32(c, 0x2800U);
        pitch = rd_u32(c, 0x2890U);
        const uint32_t height = rd_u32(c, 0x2894U);
        const uint32_t width = rd_u32(c, 0x2898U);
        if (buffer >= 0x10000U && buffer < 0x7fff0000U &&
            width > 298U && height > 237U && pitch >= width && pitch <= 8192U) {
            const uint16_t* pixels = (const uint16_t*)(uintptr_t)buffer;
            for (unsigned int i = 0; i < 11U; ++i)
                before[i] = pixels[(uint32_t)ys[i] * pitch + xs[i]];
            trace_pixels = 1;
        }
    }
    /* Read-only bounded crop around the r138 Swarmer discrepancy. */
    static HANDLE swarmer_file = INVALID_HANDLE_VALUE;
    static uint32_t swarmer_rows = 0U;
    uint32_t swarmer_buffer = 0U, swarmer_pitch = 0U;
    if (g_fun_swarmer_smoke_pixels && ctx && quad && swarmer_rows < 128U &&
        (tick == 504U || tick == 510U)) {
        const uint8_t* c = (const uint8_t*)ctx;
        swarmer_buffer = rd_u32(c, 0x2800U);
        swarmer_pitch = rd_u32(c, 0x2890U);
        const uint32_t height = rd_u32(c, 0x2894U), width = rd_u32(c, 0x2898U);
        if (swarmer_buffer < 0x10000U || swarmer_buffer >= 0x7fff0000U ||
            width != 640U || height != 220U || swarmer_pitch != 640U) swarmer_buffer = 0U;
        if (swarmer_buffer && swarmer_file == INVALID_HANDLE_VALUE)
            swarmer_file = CreateFileA(QA_IO_DIR "\\fun_swarmer_smoke_pixels.bin", GENERIC_WRITE,
                FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (swarmer_buffer && swarmer_file != INVALID_HANDLE_VALUE) {
            DWORD written = 0U;
            const uint32_t header[] = {tick, swarmer_pitch, width, height};
            WriteFile(swarmer_file, header, sizeof(header), &written, 0);
            WriteFile(swarmer_file, quad, 0x50U, &written, 0);
            for (uint32_t y = 60U; y < 110U; ++y)
                WriteFile(swarmer_file, (const void*)(uintptr_t)(swarmer_buffer + (y * swarmer_pitch + 235U) * 2U),
                    80U * 2U, &written, 0);
        } else swarmer_buffer = 0U;
    }
    uint32_t order_buffer = 0U;
    if (g_fun_swarmer_order_trace && ctx && rd_u32(ctx, 0x2890U) == 640U &&
        rd_u32(ctx, 0x2898U) == 640U && rd_u32(ctx, 0x2894U) == 220U) {
        order_buffer = rd_u32(ctx, 0x2800U);
        trace_swarmer_order(1U, order_buffer, (uint32_t)(uintptr_t)quad);
    }
    typedef void (__fastcall *smoke_quad_fn)(void*, uint32_t, const uint8_t*);
    ((smoke_quad_fn)(uintptr_t)0x0043A090U)(ctx, unused_edx, quad);
    if (order_buffer) trace_swarmer_order(2U, order_buffer, (uint32_t)(uintptr_t)quad);
    if (swarmer_buffer) {
        DWORD written = 0U;
        for (uint32_t y = 60U; y < 110U; ++y)
            WriteFile(swarmer_file, (const void*)(uintptr_t)(swarmer_buffer + (y * swarmer_pitch + 235U) * 2U),
                80U * 2U, &written, 0);
        ++swarmer_rows;
    }

    if (trace_pixels) {
        const uint16_t* pixels = (const uint16_t*)(uintptr_t)buffer;
        for (unsigned int i = 0; i < 11U; ++i)
            after[i] = pixels[(uint32_t)ys[i] * pitch + xs[i]];
        static HANDLE trace = INVALID_HANDLE_VALUE;
        if (trace == INVALID_HANDLE_VALUE) {
            trace = CreateFileA(QA_IO_DIR "\\smoke_pixels.bin", GENERIC_WRITE,
                                FILE_SHARE_READ, 0, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, 0);
        }
        if (trace != INVALID_HANDLE_VALUE) {
            DWORD bw = 0;
            WriteFile(trace, &tick, sizeof(tick), &bw, 0);
            WriteFile(trace, before, sizeof(before), &bw, 0);
            WriteFile(trace, after, sizeof(after), &bw, 0);
        }
    }
}

/* Log queue requests, not sound output: the manager may be disabled or later
 * reject/steal the voice. Coordinates are logged as their raw float bits. */
static int32_t __fastcall hook_audio_enqueue(void* queue, uint32_t unused_edx,
                                            int32_t sound_id, uint32_t x_bits,
                                            uint32_t y_bits) {
    typedef int32_t (__fastcall *enqueue_fn)(void*, uint32_t, int32_t,
                                             uint32_t, uint32_t);
    const uint32_t caller = (uint32_t)(uintptr_t)__builtin_return_address(0) - 5U;
    const uint32_t rng_at_call = *(const uint32_t*)(uintptr_t)VA_GLOBAL_RNG_PTR;
    const int32_t result = ((enqueue_fn)(uintptr_t)TARGET_AUDIO_ENQUEUE)(
        queue, unused_edx, sound_id, x_bits, y_bits);
    if (g_frontend_audio_trace && !g_in_race) {
        char line[192];
        uint32_t file_time[2];
        GetSystemTimeAsFileTime(file_time);
        char* p = append_str(line, "ms=");
        p = append_u32(p, GetTickCount());
        p = append_str(p, " filetime_hi=");
        p = append_hex32(p, file_time[1]);
        p = append_str(p, " filetime_lo=");
        p = append_hex32(p, file_time[0]);
        p = append_str(p, " call=");
        p = append_hex32(p, caller);
        p = append_str(p, " id=");
        p = append_i32(p, sound_id);
        p = append_str(p, " result=");
        p = append_i32(p, result);
        p = append_str(p, " x=");
        p = append_hex32(p, x_bits);
        p = append_str(p, " y=");
        p = append_hex32(p, y_bits);
        *p++ = '\n';
        HANDLE f = CreateFileA(QA_IO_DIR "\\frontend_audio_events.txt", FILE_APPEND_DATA,
                               FILE_SHARE_READ, 0, OPEN_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, 0);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(f, line, (DWORD)(p - line), &written, 0);
            CloseHandle(f);
        }
    }
    if (g_audio_trace && g_in_race) {
        char line[192];
        char* p = append_str(line, "tick=");
        p = append_u32(p, g_sim_ticks);
        p = append_str(p, " call=");
        p = append_hex32(p, caller);
        p = append_str(p, " id=");
        p = append_i32(p, sound_id);
        p = append_str(p, " result=");
        p = append_i32(p, result);
        p = append_str(p, " x=");
        p = append_hex32(p, x_bits);
        p = append_str(p, " y=");
        p = append_hex32(p, y_bits);
        p = append_str(p, " rng=");
        p = append_hex32(p, rng_at_call);
        *p++ = '\n';
        HANDLE f = CreateFileA(QA_IO_DIR "\\audio_events.txt", FILE_APPEND_DATA,
                               FILE_SHARE_READ, 0, OPEN_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, 0);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(f, line, (DWORD)(p - line), &written, 0);
            CloseHandle(f);
        }
    }
    return result;
}

typedef void (__thiscall *fn_homing_step_t)(void*, int32_t);

static void oracle_append(HANDLE* stream, const char* path, const void* bytes, uint32_t size);

/* Read the actual inputs to RVA 0x11b40 in manager order. The historical
 * homing probe below substitutes synthetic targets and must never run in
 * an oracle session. End-of-tick poses cannot identify this call's inputs. */
static void oracle_shot_step(void* manager, int32_t slot) {
    const uint8_t* mgr = (const uint8_t*)manager;
    const uint32_t n = rd_u32(mgr, 0x60c8U);
    if (!g_in_race || g_call_seq > g_fun_oracle_end || slot < 0 || slot >= 500 || n > 8U) {
        ((fn_homing_step_t)(uintptr_t)0x00411b40U)(manager, slot);
        return;
    }
    const uint8_t* cars = (const uint8_t*)(uintptr_t)rd_u32(mgr, 0x60c4U);
    const uint8_t* record = mgr + 0x2f8U + (uint32_t)slot * 48U;
    uint32_t row[68] = {g_call_seq, (uint32_t)slot, rd_u32(mgr, 0x60b8U), n};
    memcpy(row + 4U, record, 48U);
    for (uint32_t i = 0; i < n; ++i) {
        const uint8_t* car = cars + i * 0xbb8U;
        memcpy(row + 28U + 5U * i, car + 0x6f8U, 16U);
        row[32U + 5U * i] = car[0x795U];
    }
    ((fn_homing_step_t)(uintptr_t)0x00411b40U)(manager, slot);
    memcpy(row + 16U, record, 48U);
    static HANDLE file = INVALID_HANDLE_VALUE;
    oracle_append(&file, QA_IO_DIR "\\fun_oracle_motion.bin", row, sizeof(row));
}

// Research-only: substitute a private participant array during the original
// guidance call, then restore the manager. No actual participant is added.
static void __fastcall hook_homing_probe(void* manager, uint32_t unused, int32_t index) {
    (void)unused;
    uint8_t* mgr = (uint8_t*)manager;
    const uint32_t tick = g_race_coord ? rd_u32(g_race_coord, OFF_COORD_TICK) : 0U;
    if (g_fun_oracle_end) {
        oracle_shot_step(manager, index);
        return;
    }
    if (!g_fun_homing_target_probe || index != 0 || !g_race_coord ||
        tick < 504U || tick > 510U || mgr[0x2f8U + 40U] != 1U) {
        ((fn_homing_step_t)(uintptr_t)0x00411b40U)(manager, index);
        return;
    }
    uint8_t* shot = mgr + 0x2f8U;
    static uint8_t cars[4U * 0xbb8U];
    double positions[6] = {5.1, -1.2, 5.8, -1.8, 5.48, -3.0};
    if (g_fun_homing_xy_valid) {
        for (uint32_t i = 0; i < 6U; ++i) positions[i] = (double)g_fun_homing_xy_um[i] / 1000000.0;
    }
    memset(cars, 0, sizeof(cars));
    memcpy(cars, g_race_coord + OFF_COORD_CAR0, 0xbb8U);
    // Target 2 is the nearer forward car; target 3 is behind the projectile.
    for (uint32_t i = 0; i < 3U; ++i) {
        memcpy(cars + (i + 1U) * 0xbb8U + 0x6f8U, &positions[i * 2U], sizeof(double));
        memcpy(cars + (i + 1U) * 0xbb8U + 0x700U, &positions[i * 2U + 1U], sizeof(double));
    }
    cars[0xbb8U + 0x795U] = cars[2U * 0xbb8U + 0x795U] = cars[3U * 0xbb8U + 0x795U] = 1U;
    const uint32_t saved_cars = rd_u32(mgr, 0x60c4U);
    const uint32_t saved_count = rd_u32(mgr, 0x60c8U);
    uint32_t row[15];
    row[0] = tick;
    for (uint32_t i = 0; i < 7U; ++i) row[1U + i] = rd_u32(shot, i * 4U);
    *(uint32_t*)(mgr + 0x60c4U) = (uint32_t)(uintptr_t)cars;
    *(uint32_t*)(mgr + 0x60c8U) = 4U;
    ((fn_homing_step_t)(uintptr_t)0x00411b40U)(manager, index);
    *(uint32_t*)(mgr + 0x60c4U) = saved_cars;
    *(uint32_t*)(mgr + 0x60c8U) = saved_count;
    for (uint32_t i = 0; i < 7U; ++i) row[8U + i] = rd_u32(shot, i * 4U);
    static HANDLE trace = INVALID_HANDLE_VALUE;
    if (trace == INVALID_HANDLE_VALUE)
        trace = CreateFileA(QA_IO_DIR "\\fun_homing_target.bin", GENERIC_WRITE,
                            FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (trace != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(trace, row, sizeof(row), &written, 0);
    }
}

typedef void (__thiscall *fn_projectile_edges_t)(void*, void*, int32_t, void*, int32_t);

static void __fastcall hook_projectile_edges(void* manager, uint32_t unused,
                                              void* faces, int32_t count,
                                              void* vertices, int32_t index) {
    (void)unused;
    uint32_t tick = g_race_coord ? rd_u32(g_race_coord, OFF_COORD_TICK) : 0U;
    uint32_t before = 0U, after = 0U;
    uint32_t pre_motion[6] = {0U, 0U, 0U, 0U, 0U, 0U};
    int32_t life_before = 0;
    if (index >= 0 && index < 500) {
        const uint8_t* rec = (const uint8_t*)manager + 0x2f8U + (uint32_t)index * 48U;
        before = rd_u32(rec, 44U);
        life_before = (int16_t)(uint16_t)(rec[46] | (rec[47] << 8));
        if (g_fun_trace && ((tick >= 559U && tick <= 561U) ||
            (g_fun_cluster_edge_trace && tick >= 612U && tick <= 720U))) {
            for (uint32_t i = 0; i < 6U; ++i) pre_motion[i] = rd_u32(rec, i * 4U);
        }
    }
    /* MCR-13 D-27 probe: the slot's stored ground (+0x314 = rec+0x1c), the
     * spawn-written +0x318 word (rec+0x20) and the slot position, read at the
     * call site before FUN_00412ad0 runs. Rows (36 bytes, u32): tick, slot,
     * count, ground bits, +0x318, lifetime before, x, y, z bits. The shim changes
     * no state. */
    if (g_fun_d27_probe && g_fun_trace && index >= 0 && index < 500 &&
        tick >= (g_fun_proj_state_from ? g_fun_proj_state_from
                                       : (g_fun_pose_tick ? g_fun_pose_tick : 499U)) &&
        tick <= g_fun_proj_state_end && g_fun_d27_rows < 8000U) {
        const uint8_t* rec = (const uint8_t*)manager + 0x2f8U + (uint32_t)index * 48U;
        const uint32_t row[9] = {tick, (uint32_t)index, (uint32_t)count,
                                 rd_u32(rec, 0x1cU), rd_u32(rec, 0x20U),
                                 (uint32_t)life_before, rd_u32(rec, 0U),
                                 rd_u32(rec, 4U), rd_u32(rec, 8U)};
        static HANDLE d27_file = INVALID_HANDLE_VALUE;
        if (d27_file == INVALID_HANDLE_VALUE)
            d27_file = CreateFileA(QA_IO_DIR "\\fun_d27_edge.bin", GENERIC_WRITE,
                                   FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (d27_file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(d27_file, row, sizeof(row), &written, 0);
            ++g_fun_d27_rows;
        }
    }
    /* Capture the existing candidate records, not a claim about which edge
     * the routine will choose. The pointer list is the original call input. */
    if (g_fun_trace && tick == 560U && index == 0 && faces && count > 0 && count <= 32) {
        static int candidates_written = 0;
        if (!candidates_written) {
            const uint32_t* candidates = (const uint32_t*)faces;
            int valid = 1;
            for (int32_t i = 0; i < count; ++i) if (!candidates[i]) valid = 0;
            if (valid) {
                HANDLE f = CreateFileA(QA_IO_DIR "\\fun_edge_candidates.bin", GENERIC_WRITE,
                                       FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
                if (f != INVALID_HANDLE_VALUE) {
                    const uint32_t header[2] = {tick, (uint32_t)count};
                    DWORD written = 0;
                    WriteFile(f, header, sizeof(header), &written, 0);
                    for (int32_t i = 0; i < count; ++i)
                        WriteFile(f, (const void*)(uintptr_t)candidates[i], 28U, &written, 0);
                    CloseHandle(f);
                    candidates_written = 1;
                }
            }
        }
    }
    /* Optional one-round diagnostic. Preserve the original candidate order
     * and only the triangle and vertex bytes consumed by RVA 0x12ad0.
     * No host pointers or scratch addresses form part of the identity. */
    if (g_fun_oracle_end && g_fun_face_trace && g_in_race && g_call_seq <= g_fun_oracle_end) {
        static HANDLE file = INVALID_HANDLE_VALUE;
        const char* path = QA_IO_DIR "\\fun_oracle_edges.bin";
        const uint32_t header[] = {g_call_seq, (uint32_t)index, (uint32_t)count,
                                   rd_u32((const uint8_t*)manager, 0x60bcU)};
        oracle_append(&file, path, header, sizeof(header));
        if (count < 0 || count > 4096 || (count && (!faces || !vertices))) {
            write_log_line("ERROR Fun oracle invalid terrain candidate count");
        } else {
            for (int32_t i = 0; i < count; ++i) {
                const uint8_t* face = ((const uint8_t* const*)faces)[i];
                if (!face) {
                    write_log_line("ERROR Fun oracle missing terrain face");
                    break;
                }
                uint8_t data[64] = {0};
                memcpy(data, face, 28U);
                for (uint32_t j = 0; j < 3U; ++j) {
                    const uint32_t vertex = (uint32_t)face[j*2U] | ((uint32_t)face[j*2U+1U] << 8U);
                    if (vertex > 32767U) {
                        write_log_line("ERROR Fun oracle invalid terrain vertex");
                        break;
                    }
                    memcpy(data + 28U + j*12U, (const uint8_t*)vertices + vertex*12U, 12U);
                }
                oracle_append(&file, path, data, sizeof(data));
            }
        }
    }
    ((fn_projectile_edges_t)(uintptr_t)0x00412ad0U)(manager, faces, count, vertices, index);
    /* MCR-13 edge-call rows inside the FUN_PROJ_STATE_TRACE window: tick,
     * slot, candidate count, lifetime before and after the original call,
     * then the post-call XYZ. The routine itself is not altered. */
    if (g_fun_proj_state_end && g_fun_trace && index >= 0 && index < 500 &&
        tick >= (g_fun_proj_state_from ? g_fun_proj_state_from
                                       : (g_fun_pose_tick ? g_fun_pose_tick : 499U)) &&
        tick <= g_fun_proj_state_end && g_fun_proj_edge_rows < 8000U) {
        const uint8_t* rec = (const uint8_t*)manager + 0x2f8U + (uint32_t)index * 48U;
        const int32_t life_after = (int16_t)(uint16_t)(rec[46] | (rec[47] << 8));
        const uint32_t row[8] = {tick, (uint32_t)index, (uint32_t)count,
                                 (uint32_t)life_before, (uint32_t)life_after,
                                 rd_u32(rec, 0U), rd_u32(rec, 4U), rd_u32(rec, 8U)};
        static HANDLE edge_file = INVALID_HANDLE_VALUE;
        if (edge_file == INVALID_HANDLE_VALUE)
            edge_file = CreateFileA(QA_IO_DIR "\\fun_proj_edge_calls.bin", GENERIC_WRITE,
                                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (edge_file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(edge_file, row, sizeof(row), &written, 0);
            ++g_fun_proj_edge_rows;
        }
    }
    if (g_fun_cluster_edge_trace && g_fun_trace && tick >= 612U && tick <= 720U &&
        index >= 0 && index < 500) {
        const uint8_t* rec = (const uint8_t*)manager + 0x2f8U + (uint32_t)index * 48U;
        if (rd_u32(rec, 12U) != pre_motion[3] || rd_u32(rec, 16U) != pre_motion[4] ||
            rd_u32(rec, 20U) != pre_motion[5]) {
            uint32_t row[15] = {tick, (uint32_t)index, (uint32_t)count};
            for (uint32_t i = 0; i < 6U; ++i) {
                row[3U + i] = pre_motion[i];
                row[9U + i] = rd_u32(rec, i * 4U);
            }
            static HANDLE f = INVALID_HANDLE_VALUE;
            if (f == INVALID_HANDLE_VALUE)
                f = CreateFileA(QA_IO_DIR "\\fun_cluster_edges.bin", GENERIC_WRITE,
                                FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (f != INVALID_HANDLE_VALUE) { DWORD written = 0; WriteFile(f, row, sizeof(row), &written, 0); }
        }
    }
    if (g_fun_trace && tick >= 559U && tick <= 561U && index >= 0 && index < 500) {
        const uint8_t* rec = (const uint8_t*)manager + 0x2f8U + (uint32_t)index * 48U;
        uint32_t row[15] = {tick, (uint32_t)index, (uint32_t)count};
        for (uint32_t i = 0; i < 6U; ++i) {
            row[3U + i] = pre_motion[i];
            row[9U + i] = rd_u32(rec, i * 4U);
        }
        static HANDLE motion_file = INVALID_HANDLE_VALUE;
        if (motion_file == INVALID_HANDLE_VALUE)
            motion_file = CreateFileA(QA_IO_DIR "\\fun_edge_motion.bin", GENERIC_WRITE,
                                      FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (motion_file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(motion_file, row, sizeof(row), &written, 0);
        }
    }
    if (g_fun_trace && ((tick >= 540U && tick <= 550U) ||
                        (tick >= 565U && tick <= 575U)) &&
        index >= 0 && index < 500) {
        const uint8_t* rec = (const uint8_t*)manager + 0x2f8U + (uint32_t)index * 48U;
        after = rd_u32(rec, 44U);
        const uint32_t row[] = {tick, (uint32_t)index, (uint32_t)count, before, after,
                                rd_u32(rec, 0U), rd_u32(rec, 4U), rd_u32(rec, 8U)};
        static HANDLE f = INVALID_HANDLE_VALUE;
        if (f == INVALID_HANDLE_VALUE)
            f = CreateFileA(QA_IO_DIR "\\fun_edges.bin", GENERIC_WRITE, FILE_SHARE_READ,
                            0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (f != INVALID_HANDLE_VALUE) { DWORD written = 0; WriteFile(f, row, sizeof(row), &written, 0); }
    }
}

/* MCR-13 ground-routine call-through at 0x4118c5 (FUN_00412190, ret 0x10). It
 * logs the slot's lifetime and stored ground height before and after the
 * original call, so a removal can be attributed to the ground or edge routine.
 * Rows: tick, slot, count, lifetime before, lifetime after, stored ground before
 * (float bits), stored ground after (float bits), slot Z after (float bits). */
typedef void (__thiscall *fn_projectile_ground_t)(void*, void*, int32_t, void*, int32_t);

static void __fastcall hook_projectile_ground(void* manager, uint32_t unused,
                                               void* faces, int32_t count,
                                               void* vertices, int32_t index) {
    (void)unused;
    uint32_t tick = g_race_coord ? rd_u32(g_race_coord, OFF_COORD_TICK) : 0U;
    const int in_window = g_fun_proj_state_end && g_fun_trace && index >= 0 && index < 500 &&
        tick >= (g_fun_proj_state_from ? g_fun_proj_state_from
                                       : (g_fun_pose_tick ? g_fun_pose_tick : 499U)) &&
        tick <= g_fun_proj_state_end && g_fun_proj_ground_rows < 8000U;
    const uint8_t* rec = (const uint8_t*)manager + 0x2f8U + (uint32_t)(index >= 0 && index < 500 ? index : 0) * 48U;
    const int32_t life_before = (int16_t)(uint16_t)(rec[46] | (rec[47] << 8));
    const uint32_t ground_before = in_window ? rd_u32(rec, 0x1cU) : 0U;
    g_fun_face_index = (index >= 0 && index < 500) ? (uint32_t)index : 0U;
    g_fun_face_in_window = in_window && g_fun_face_trace;
    ((fn_projectile_ground_t)(uintptr_t)0x00412190U)(manager, faces, count, vertices, index);
    g_fun_face_in_window = 0;
    if (in_window) {
        const int32_t life_after = (int16_t)(uint16_t)(rec[46] | (rec[47] << 8));
        const uint32_t row[8] = {tick, (uint32_t)index, (uint32_t)count,
                                 (uint32_t)life_before, (uint32_t)life_after,
                                 ground_before, rd_u32(rec, 0x1cU), rd_u32(rec, 8U)};
        static HANDLE ground_file = INVALID_HANDLE_VALUE;
        if (ground_file == INVALID_HANDLE_VALUE)
            ground_file = CreateFileA(QA_IO_DIR "\\fun_proj_ground_calls.bin", GENERIC_WRITE,
                                      FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (ground_file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(ground_file, row, sizeof(row), &written, 0);
            ++g_fun_proj_ground_rows;
        }
    }
}

/* MCR-13 D2 probe: call-through at 0x41225f, the containing-face height call
 * inside FUN_00412190 (callee FUN_00412430, thiscall-style with three stack
 * arguments, returns the height in ST0). The slot index is the third stack
 * argument (edi at the call site). FUN_00412190 compares the slot float
 * base+0x300+48*face against the slot ground (slot+0x314) at 0x4123b9. The hook
 * records that float before and after the call, the height returned, and the
 * slot ground before the call. Rows (32 bytes): tick, slot index, repeated slot,
 * face float before (bits), returned height (bits), slot ground before (bits),
 * face float after (bits), reserved. The ground call-through rows give the slot
 * ground after the routine. */
typedef float (__fastcall *fn_face_height_t)(void*, uint32_t, void*, void*, int32_t);

static float __fastcall hook_face_height(void* manager, uint32_t unused, void* a1, void* a2,
                                         int32_t face) {
    const uint8_t* mgr = (const uint8_t*)manager;
    const int record = g_fun_face_in_window && g_fun_face_rows < 8000U && face >= 0 && face < 4096;
    const uint8_t* rec = mgr + 0x2f8U + g_fun_face_index * 48U;
    const uint32_t table_before = record ? rd_u32(mgr, 0x300U + (uint32_t)face * 48U) : 0U;
    const uint32_t ground_before = record ? rd_u32(rec, 0x1cU) : 0U;
    const float height = ((fn_face_height_t)(uintptr_t)0x00412430U)(manager, unused, a1, a2, face);
    if (record) {
        const uint32_t tick = g_race_coord ? rd_u32(g_race_coord, OFF_COORD_TICK) : 0U;
        uint32_t height_bits = 0U;
        memcpy(&height_bits, &height, sizeof(height_bits));
        const uint32_t row[8] = {tick, g_fun_face_index, (uint32_t)face, table_before,
                                 height_bits, ground_before,
                                 rd_u32(mgr, 0x300U + (uint32_t)face * 48U), 0U};
        if (g_fun_oracle_end && g_in_race && g_call_seq <= g_fun_oracle_end && a1) {
            /* EBP at 0x412258 is the face. EDI at 0x412256 is the slot
             * index, so the historical third word cannot identify a face. */
            static HANDLE chosen = INVALID_HANDLE_VALUE;
            uint32_t candidate[6] = {g_call_seq, g_fun_face_index, height_bits, rd_u32(rec, 8U), 0U, 0U};
            memcpy(candidate + 4U, a1, 6U);
            oracle_append(&chosen, QA_IO_DIR "\\fun_oracle_faces.bin", candidate, sizeof(candidate));
        }
        static HANDLE face_file = INVALID_HANDLE_VALUE;
        if (face_file == INVALID_HANDLE_VALUE)
            face_file = CreateFileA(QA_IO_DIR "\\fun_proj_face_calls.bin", GENERIC_WRITE,
                                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (face_file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(face_file, row, sizeof(row), &written, 0);
            ++g_fun_face_rows;
        }
    }
    return height;
}

/* MCR-13 course-resource override (research only, FUN_COURSE_RESOURCE=N). Call-site
 * hook at the three calls to the course loader FUN_0041dd00 (0x4220d6, 0x4223ba,
 * 0x422b43). The loader reads the course resource id from coordinator+0x414b0 on
 * entry; the menu paths write it from the selected track record (0x42207a and
 * neighbours). The hook writes the configured id just before each loader call, so
 * the original loads resource N from the unmodified read-only DAT. Fun track
 * selection is unchanged (stage 0 is resource 41). Each applied override is logged
 * with the previous id, and the run's COURSE_ID telemetry shows the loaded id. */
typedef void (__fastcall *fn_course_load_t)(void*, uint32_t);

static void __fastcall hook_course_load(void* coord, uint32_t unused) {
    if (coord != 0 && g_fun_course_resource != 0U) {
        const uint32_t previous = rd_u32((const uint8_t*)coord, OFF_COORD_COURSE_ID);
        const uint32_t value = g_fun_course_resource;
        memcpy((uint8_t*)coord + OFF_COORD_COURSE_ID, &value, sizeof(value));
        if (g_fun_course_rows < 16U) {
            char msg[128];
            char* p = msg;
            p = append_str(p, "INFO FUN_COURSE_RESOURCE loader call: previous=");
            p = append_u32(p, previous);
            p = append_str(p, " set=");
            p = append_u32(p, value);
            *p = '\0';
            write_log_line(msg);
            ++g_fun_course_rows;
        }
    }
    ((fn_course_load_t)(uintptr_t)0x0041DD00U)(coord, unused);
}

/* MCR-13 collision probe (research only, FUN_COLLISION_TRACE=1). Call-through at
 * 0x4202bd, the call to the car-to-car routine FUN_0040d9b0 made by FUN_004201b0
 * for an ordered pair: `first` (car i) is in ECX and `second` (car j) is the stack
 * argument. For pairs whose centres are closer than 3.0 units (up to 1200 rows),
 * the hook copies 0x418 bytes of each car from +0x6f8 before and after the original
 * call. Row layout: 16-byte header (tick, car i, car j, reserved), then car i
 * before, car j before, car i after, car j after. The original call and its
 * result are unchanged. Offsets inside a block are car offset minus 0x6f8. */
#define COLLISION_BODY_BASE 0x006F8U
#define COLLISION_BODY_LEN  0x00418U
#define COLLISION_CAR_STRIDE 0x00BB8U
typedef void (__fastcall *fn_vehicle_collision_t)(void*, uint32_t, void*);

static void __fastcall hook_vehicle_collision(void* first, uint32_t unused, void* second) {
    const uint8_t* a = (const uint8_t*)first;
    const uint8_t* b = (const uint8_t*)second;
    const uint8_t* cars = g_race_coord ? g_race_coord + OFF_COORD_CAR0 : 0;
    int record = 0;
    uint32_t tick = 0U;
    uint32_t index_i = 0U;
    uint32_t index_j = 0U;
    /* Static buffers: a 4 KB stack frame would need __chkstk, which the
     * freestanding DLL does not link. The hook is not reentrant. */
    static uint8_t before_i[COLLISION_BODY_LEN];
    static uint8_t before_j[COLLISION_BODY_LEN];
    static uint8_t after_i[COLLISION_BODY_LEN];
    static uint8_t after_j[COLLISION_BODY_LEN];
    /* A three-driver Fun run has three ordered calls per step including
     * initialization. Keep the old radius and bound for historical probes.
     * Oracle windows are bounded by FUN_ORACLE_END (0..4000) and cover
     * all pairs. Any short or additional row invalidates that projection. */
    /* Explicit opt-in for the full Versus pair pass. COMMAND_TRACE with
     * FUN_COLLISION_TRACE=1 retains the original 1,200-row prefix. */
    const int dense = g_fun_oracle_end && (!g_command_trace || g_fun_collision_trace == 2U);
    if (g_fun_collision_trace && (dense ? (g_in_race && g_call_seq <= g_fun_oracle_end)
                                       : g_fun_collision_rows < 1200U) &&
        cars && a >= cars && b >= cars) {
        index_i = (uint32_t)((a - cars) / COLLISION_CAR_STRIDE);
        index_j = (uint32_t)((b - cars) / COLLISION_CAR_STRIDE);
        const double dx = rd_f64(a, OFF_CAR_POS_X) - rd_f64(b, OFF_CAR_POS_X);
        const double dy = rd_f64(a, OFF_CAR_POS_Y) - rd_f64(b, OFF_CAR_POS_Y);
        record = dense || (dx * dx + dy * dy) < 9.0;
        tick = rd_u32(g_race_coord, OFF_COORD_TICK);
    }
    if (record) {
        memcpy(before_i, a + COLLISION_BODY_BASE, COLLISION_BODY_LEN);
        memcpy(before_j, b + COLLISION_BODY_BASE, COLLISION_BODY_LEN);
    }
    ((fn_vehicle_collision_t)(uintptr_t)0x0040D9B0U)(first, unused, second);
    if (record) {
        memcpy(after_i, a + COLLISION_BODY_BASE, COLLISION_BODY_LEN);
        memcpy(after_j, b + COLLISION_BODY_BASE, COLLISION_BODY_LEN);
        const uint32_t header[4] = {tick, index_i, index_j, 0U};
        static HANDLE collision_file = INVALID_HANDLE_VALUE;
        if (collision_file == INVALID_HANDLE_VALUE)
            collision_file = CreateFileA(QA_IO_DIR "\\fun_collision_calls.bin", GENERIC_WRITE,
                                         FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (collision_file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(collision_file, header, sizeof(header), &written, 0);
            WriteFile(collision_file, before_i, sizeof(before_i), &written, 0);
            WriteFile(collision_file, before_j, sizeof(before_j), &written, 0);
            WriteFile(collision_file, after_i, sizeof(after_i), &written, 0);
            WriteFile(collision_file, after_j, sizeof(after_j), &written, 0);
            ++g_fun_collision_rows;
        }
    }
}

typedef uint8_t (__fastcall *fn_contact_pred_t)(void*, uint32_t, const void*, const void*, void*);

/* MCR-13 D-29 probe: wraps FUN_0040a680 at its call site (0x4118f8). The
 * predicate is pure (it writes only the output point), so the car fields are
 * read before the original call; the shim changes no game state. */
static uint8_t __fastcall hook_fun_contact_pred(void* car, uint32_t unused,
                                                const void* prev, const void* cur, void* out) {
    (void)unused;
    const uint8_t* c = (const uint8_t*)car;
    const uint8_t* coord = g_race_coord;
    const uint32_t tick = coord ? rd_u32(coord, OFF_COORD_TICK) : 0U;
    const uint32_t base = coord ? (uint32_t)(uintptr_t)(coord + OFF_COORD_CAR0) : 0U;
    uint32_t row[28];
    if (!g_fun_oracle_end && g_fun_contact_probe && g_fun_trace && g_fun_contact_rows < 4000U && c) {
        row[0] = tick;
        row[1] = base ? (uint32_t)(((uint32_t)(uintptr_t)car - base) / 0xbb8U) : 0xffffffffU;
        row[2] = 0U;  /* result, filled after the call */
        row[3] = c[0x795U];
        for (uint32_t i = 0; i < 3U; ++i) {
            row[4U + i] = rd_u32((const uint8_t*)prev, i * 4U);
            row[7U + i] = rd_u32((const uint8_t*)cur, i * 4U);
        }
        row[10] = rd_u32(c, 0x6f8U); row[11] = rd_u32(c, 0x6fcU);
        row[12] = rd_u32(c, 0x700U); row[13] = rd_u32(c, 0x704U);
        row[14] = rd_u32(c, 0x708U); row[15] = rd_u32(c, 0x70cU);
        row[16] = rd_u32(c, 0x750U); row[17] = rd_u32(c, 0x754U);
        row[18] = rd_u32(c, 0x758U); row[19] = rd_u32(c, 0x75cU);
        row[20] = rd_u32(c, 0x798U); row[21] = rd_u32(c, 0x79cU); row[22] = rd_u32(c, 0x7a0U);
        row[23] = rd_u32(c, 0x7e0U); row[24] = rd_u32(c, 0x7e4U); row[25] = rd_u32(c, 0x7e8U);
        row[26] = rd_u32(c, 0x908U);
        row[27] = 0U;
    }
    const uint8_t result = ((fn_contact_pred_t)(uintptr_t)0x0040A680U)(car, 0U, prev, cur, out);
    /* RVA 0x118e9 passes the current record, before owner immunity and
     * the hit mask are checked. Keep every predicate in manager order. */
    if (g_fun_oracle_end && g_fun_contact_probe && g_in_race && coord && c && cur &&
        g_call_seq <= g_fun_oracle_end) {
        static HANDLE stream = INVALID_HANDLE_VALUE;
        const uint8_t* shot = (const uint8_t*)cur;
        const uint32_t slot = ((uint32_t)(uintptr_t)shot -
                              (uint32_t)(uintptr_t)(coord + 0x2dd4cU + 0x2f8U)) / 48U;
        const uint32_t player = ((uint32_t)(uintptr_t)car - base) / 0xbb8U;
        const uint32_t event[] = {g_call_seq, slot, player, result, shot[41], shot[40], shot[42], shot[45]};
        oracle_append(&stream, QA_IO_DIR "\\fun_oracle_contacts.bin", event, sizeof(event));
    }
    if (!g_fun_oracle_end && g_fun_contact_probe && g_fun_trace && g_fun_contact_rows < 4000U && c) {
        static HANDLE contact_file = INVALID_HANDLE_VALUE;
        row[2] = result;
        if (contact_file == INVALID_HANDLE_VALUE)
            contact_file = CreateFileA(QA_IO_DIR "\\fun_contact_pred.bin", GENERIC_WRITE,
                                       FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (contact_file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(contact_file, row, sizeof(row), &written, 0);
            if (result && out) {
                static HANDLE point_file = INVALID_HANDLE_VALUE;
                if (point_file == INVALID_HANDLE_VALUE)
                    point_file = CreateFileA(QA_IO_DIR "\\fun_contact_points.bin", GENERIC_WRITE,
                                             FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
                if (point_file != INVALID_HANDLE_VALUE) {
                    WriteFile(point_file, row, sizeof(row), &written, 0);
                    WriteFile(point_file, out, 12U, &written, 0);
                }
            }
            ++g_fun_contact_rows;
        }
    }
    return result;
}

typedef void (__thiscall *fn_rear_dispatch_t)(void*, void*, uint32_t);
typedef void (__thiscall *fn_rear_bounds_t)(void*, void*);

/* Capture FUN_004083f0's original four-anchor bounds at the rear pass. */
static void __fastcall hook_rear_bounds(void* car, uint32_t unused, void* bounds) {
    (void)unused;
    ((fn_rear_bounds_t)(uintptr_t)0x004083F0U)(car, bounds);
    if (g_fun_rear_order_trace && g_fun_trace && g_race_coord && bounds &&
        g_fun_rear_bounds_rows < 4000U) {
        const uint8_t* coord = g_race_coord;
        const uint8_t* cars = coord + OFF_COORD_CAR0;
        const uint8_t* vehicle = (const uint8_t*)car;
        const uint8_t* box = (const uint8_t*)bounds;
        const uint8_t* manager = coord + 0x3b70cU;
        if (vehicle >= cars && vehicle < cars + 8U * COLLISION_CAR_STRIDE &&
            ((size_t)(vehicle - cars) % COLLISION_CAR_STRIDE) == 0U) {
            const uint32_t row[8] = {rd_u32(coord, OFF_COORD_TICK),
                (uint32_t)((vehicle - cars) / COLLISION_CAR_STRIDE),
                rd_u32(box, 0U), rd_u32(box, 4U), rd_u32(box, 8U), rd_u32(box, 12U),
                rd_u32(manager, 0x57b8U), rd_u32(manager, 0x57bcU)};
            static HANDLE file = INVALID_HANDLE_VALUE;
            if (file == INVALID_HANDLE_VALUE)
                file = CreateFileA(QA_IO_DIR "\\fun_rear_bounds.bin", GENERIC_WRITE,
                                   FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (file != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                WriteFile(file, row, sizeof(row), &written, 0);
                ++g_fun_rear_bounds_rows;
            }
        }
    }
}

/* Read-only wrapper at FUN_0040f900's dispatch call; the original dispatcher
 * always runs with the same arguments, in its original order. */
static void __fastcall hook_rear_dispatch(void* manager, uint32_t unused,
                                          void* object, uint32_t victim) {
    (void)unused;
    const uint8_t* base = (const uint8_t*)manager + 0x348U;
    const uint8_t* obj = (const uint8_t*)object;
    if (g_fun_rear_order_trace && g_fun_trace && g_race_coord && obj >= base &&
        obj < base + 600U * 32U && ((size_t)(obj - base) % 32U) == 0U &&
        g_fun_rear_order_rows < 4000U) {
        const uint32_t row[8] = {rd_u32(g_race_coord, OFF_COORD_TICK),
            (uint32_t)((obj - base) / 32U), victim, (uint32_t)*(const uint16_t*)(obj + 0xcU),
            rd_u32(obj, 0U), rd_u32(obj, 4U), rd_u32(obj, 8U), rd_u32(obj, 0x10U)};
        static HANDLE file = INVALID_HANDLE_VALUE;
        if (file == INVALID_HANDLE_VALUE) {
            file = CreateFileA(QA_IO_DIR "\\fun_rear_dispatch.bin", GENERIC_WRITE,
                               FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            /* Original manager bucket scale and broadphase expansion. */
            HANDLE meta = CreateFileA(QA_IO_DIR "\\fun_rear_order_meta.bin", GENERIC_WRITE,
                                      FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (meta != INVALID_HANDLE_VALUE) {
                const uint32_t values[2] = {rd_u32((const uint8_t*)manager, 0x57b8U),
                                            rd_u32((const uint8_t*)manager, 0x57bcU)};
                DWORD written = 0;
                WriteFile(meta, values, sizeof(values), &written, 0);
                CloseHandle(meta);
            }
        }
        if (file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(file, row, sizeof(row), &written, 0);
            ++g_fun_rear_order_rows;
        }
    }
    ((fn_rear_dispatch_t)(uintptr_t)0x0040FCD0U)(manager, object, victim);
}

/* Snapshot after the original movement routine writes its emitter history,
 * before the subsequent anchor update and coordinator contact pass. */
static void __fastcall hook_car_effect_after_movement(void* car, uint32_t unused) {
    (void)unused;
    if (g_fun_car_effect_state && g_in_race && g_race_coord &&
        rd_u32(g_race_coord, OFF_COORD_PARTICIPANTS) >= 2U &&
        car == g_race_coord + OFF_COORD_CAR0 + 0xbb8U) {
        const uint32_t tick = rd_u32(g_race_coord, OFF_COORD_TICK);
        if (tick >= 510U && tick <= 630U) {
            static HANDLE file = INVALID_HANDLE_VALUE;
            if (file == INVALID_HANDLE_VALUE)
                file = CreateFileA(QA_IO_DIR "\\fun_car_effect_movement_state.bin", GENERIC_WRITE,
                                   FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (file != INVALID_HANDLE_VALUE) {
                DWORD written = 0U;
                WriteFile(file, &tick, sizeof(tick), &written, 0);
                WriteFile(file, car, 0xbb8U, &written, 0);
            }
        }
    }
    ((void (__thiscall *)(void*))(uintptr_t)0x00408230U)(car);
}

typedef struct HookSite {
    const char* name;
    uint32_t    call_va;
    uint32_t    expected_target;
    void*       hook_fn;
} HookSite;

#ifdef MCR_QA_CIRCUIT_LEDGER
static uint32_t oracle_bad;
static void oracle_append(HANDLE*, const char*, const void*, uint32_t);
#include "qa_circuit_ledger.h"
#endif

static const HookSite g_hook_sites[] = {
#ifdef MCR_QA_CIRCUIT_LEDGER
#ifdef MCR_QA_CIRCUIT_ENDING
    { "circuit_film", 0x0041A18BU, CIRCUIT_FILM_VA, (void*)observe_circuit_film },
    { "circuit_local_film", 0x0041A1CCU, CIRCUIT_FILM_VA, (void*)observe_circuit_film },
    { "circuit_menu", 0x004501B7U, CIRCUIT_MENU_VA, (void*)observe_circuit_menu },
#endif
    { "circuit_rating", 0x00437039U, CIRCUIT_RATING_VA, (void*)observe_circuit_rating },
    { "circuit_launch", 0x00419a66U, CIRCUIT_LAUNCH_VA, (void*)observe_circuit_launch },
    { "circuit_rows", 0x0041b059U, CIRCUIT_ROWS_VA, (void*)observe_circuit_rows },
    { "circuit_panel", 0x00419e47U, CIRCUIT_PANEL_VA, (void*)observe_circuit_panel },
#endif
    { "cosmetic_full_405267", 0x00405267U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_405283", 0x00405283U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_409b50", 0x00409B50U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_40b770", 0x0040B770U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_40bfda", 0x0040BFDAU, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_40f839", 0x0040F839U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_41048e", 0x0041048EU, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_4104c5", 0x004104C5U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_4104dc", 0x004104DCU, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_4104f9", 0x004104F9U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_410583", 0x00410583U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_4105a5", 0x004105A5U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_4105c7", 0x004105C7U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_412691", 0x00412691U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_412915", 0x00412915U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_420d0c", 0x00420D0CU, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_439919", 0x00439919U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "cosmetic_full_439962", 0x00439962U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_full },
    { "car_effect_after_movement", 0x00408534U, 0x00408230U, (void*)hook_car_effect_after_movement },
    { "rear_bounds", 0x0040F92CU, 0x004083F0U, (void*)hook_rear_bounds },
    { "rear_dispatch", 0x0040FA12U, 0x0040FCD0U, (void*)hook_rear_dispatch },
    { "cosmetic_low_health", 0x0040B770U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_draw },
    { "cosmetic_rear_frame", 0x0040F839U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_draw },
    { "cosmetic_vehicle_impact", 0x00412691U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_draw },
    { "cosmetic_terrain_impact", 0x00412915U, 0x0044FCB0U, (void*)hook_fun_cosmetic_rng_draw },
    { "fun_candidate_builder", 0x00422D6EU, 0x0044D300U, (void*)hook_fun_candidate_builder },
    { "oracle_rng_432e8d", 0x00432E8DU, 0x0044EBF0U, (void*)hook_fun_rng_seed },
    { "oracle_rng_433c64", 0x00433C64U, 0x0044EBF0U, (void*)hook_fun_rng_seed },
    { "oracle_rng_419254", 0x00419254U, 0x0044EC20U, (void*)hook_fun_rng_draw },
    { "oracle_rng_41986a", 0x0041986AU, 0x0044EC20U, (void*)hook_fun_rng_draw },
    { "oracle_rng_41a48d", 0x0041A48DU, 0x0044EC20U, (void*)hook_fun_rng_draw },
    { "oracle_rng_41b797", 0x0041B797U, 0x0041C120U, (void*)hook_fun_rng_draw },
    { "oracle_rng_41b867", 0x0041B867U, 0x0041C120U, (void*)hook_fun_rng_draw },
    { "oracle_rng_41b978", 0x0041B978U, 0x0041C120U, (void*)hook_fun_rng_draw },
    { "oracle_rng_41bb62", 0x0041BB62U, 0x0041C120U, (void*)hook_fun_rng_draw },
    { "oracle_rng_41bc52", 0x0041BC52U, 0x0041C120U, (void*)hook_fun_rng_draw },
    { "fun_rng_seed", 0x004191A7U, 0x0044EBF0U, (void*)hook_fun_rng_seed },
    { "fun_rng_flag", 0x0042308DU, 0x0044EC20U, (void*)hook_fun_rng_draw },
    { "fun_rng_initial0", 0x00421B78U, 0x0044EC20U, (void*)hook_fun_rng_draw },
    { "fun_rng_initial1", 0x00421B99U, 0x0044EC20U, (void*)hook_fun_rng_draw },
    { "fun_rng_initial2", 0x00421BB6U, 0x0044EC20U, (void*)hook_fun_rng_draw },
    { "fun_rng_initial3", 0x00421BD3U, 0x0044EC20U, (void*)hook_fun_rng_draw },
    { "fun_rng_item0", 0x00422E56U, 0x0044EC20U, (void*)hook_fun_rng_draw },
    { "fun_rng_item1", 0x00422E77U, 0x0044EC20U, (void*)hook_fun_rng_draw },
    { "fun_rng_item2", 0x00422E94U, 0x0044EC20U, (void*)hook_fun_rng_draw },
    { "fun_rng_item3", 0x00422EB1U, 0x0044EC20U, (void*)hook_fun_rng_draw },
    { "fun_edges", 0x004118A2U, 0x00412AD0U, (void*)hook_projectile_edges },
    { "fun_contact_pred", 0x004118F8U, 0x0040A680U, (void*)hook_fun_contact_pred },
    { "vehicle_collision", 0x004202BDU, 0x0040D9B0U, (void*)hook_vehicle_collision },
    { "fun_ground", 0x004118C5U, 0x00412190U, (void*)hook_projectile_ground },
    { "fun_face_height", 0x0041225FU, 0x00412430U, (void*)hook_face_height },
    { "course_load_4220d6", 0x004220D6U, 0x0041DD00U, (void*)hook_course_load },
    { "course_load_4223ba", 0x004223BAU, 0x0041DD00U, (void*)hook_course_load },
    { "course_load_422b43", 0x00422B43U, 0x0041DD00U, (void*)hook_course_load },
    { "fun_homing", 0x004117FFU, 0x00411B40U, (void*)hook_homing_probe },
    { "audio_409da7", 0x00409DA7U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40b12e", 0x0040B12EU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40b21d", 0x0040B21DU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40b2d5", 0x0040B2D5U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40b43a", 0x0040B43AU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40cca2", 0x0040CCA2U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40cd58", 0x0040CD58U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40d3d5", 0x0040D3D5U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40e43e", 0x0040E43EU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40e651", 0x0040E651U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40ebed", 0x0040EBEDU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40ef4c", 0x0040EF4CU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40f8f0", 0x0040F8F0U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40fedc", 0x0040FEDCU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_40ff7f", 0x0040FF7FU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_4100f5", 0x004100F5U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_4101ef", 0x004101EFU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_4117ab", 0x004117ABU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_4126d4", 0x004126D4U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_412960", 0x00412960U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_41d646", 0x0041D646U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_41d863", 0x0041D863U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_420905", 0x00420905U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_42097e", 0x0042097EU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_420ce6", 0x00420CE6U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_420d66", 0x00420D66U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_420dec", 0x00420DECU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_420e19", 0x00420E19U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_421032", 0x00421032U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_4210a9", 0x004210A9U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_4213c1", 0x004213C1U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_423047", 0x00423047U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_436e3f", 0x00436E3FU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_4473f5", 0x004473F5U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_447a0a", 0x00447A0AU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_449755", 0x00449755U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_44b2f1", 0x0044B2F1U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_44b4a0", 0x0044B4A0U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_44b599", 0x0044B599U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_44b6c9", 0x0044B6C9U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_44b7ca", 0x0044B7CAU, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "audio_44b8d6", 0x0044B8D6U, TARGET_AUDIO_ENQUEUE, (void*)hook_audio_enqueue },
    { "decision", 0x00420250U, 0x00403870U, (void*)observe_decision },
    { "decision_hold", 0x00403899U, 0x0040d2b0U, (void*)observe_latch },
    { "decision_new", 0x00403dddU, 0x0040d2b0U, (void*)observe_latch },
    { "human_latch", 0x004480c8U, 0x0040d2b0U, (void*)observe_latch },
    { "frozen_latch", 0x004201fdU, 0x0040d2b0U, (void*)observe_latch },
    { "init_step",  0x0041F103U, TARGET_LOOP_STEP,    (void*)hook_init_step },
    { "clk_init0",  0x0041F121U, TARGET_GET_CLOCK_MS, (void*)hook_clk_init },
    { "clk_init1",  0x0041F134U, TARGET_GET_CLOCK_MS, (void*)hook_clk_virtual },
    { "clk_loop",   0x0041F13DU, TARGET_GET_CLOCK_MS, (void*)hook_clk_loop },
    { "inp_poll",   0x0041F17DU, TARGET_INPUT_POLL,   (void*)hook_input_poll },
    { "clk_paus0",  0x0041F189U, TARGET_GET_CLOCK_MS, (void*)hook_clk_virtual },
    { "msg_pump",   0x0041F190U, TARGET_MSG_PUMP,     (void*)hook_msg_pump },
    { "clk_paus1",  0x0041F1A2U, TARGET_GET_CLOCK_MS, (void*)hook_clk_virtual },
    { "clk_dlg0",   0x0041F1C8U, TARGET_GET_CLOCK_MS, (void*)hook_clk_virtual },
    { "clk_dlg1",   0x0041F1E3U, TARGET_GET_CLOCK_MS, (void*)hook_clk_virtual },
    { "clk_sleep",  0x0041F20AU, TARGET_GET_CLOCK_MS, (void*)hook_clk_loop },
    { "loop_step",  0x0041F234U, TARGET_LOOP_STEP,    (void*)hook_loop_step },
    { "loop_rend",  0x0041F24FU, TARGET_LOOP_RENDER,  (void*)hook_loop_render },
    { "clk_fps",    0x0041F331U, TARGET_GET_CLOCK_MS, (void*)hook_clk_virtual },
    { "scn_unlk",   0x004218C8U, TARGET_SCENE_UNLOCK, (void*)hook_scene_unlock },
    { "hud_unlk",   0x0043D45EU, TARGET_HUD_UNLOCK,   (void*)hook_hud_unlock },
    { "line_run",   0x00424400U, TARGET_LINE_RUN,     (void*)hook_line_run },
    { "line_dda",   0x00437794U, TARGET_LINE_DDA,     (void*)hook_line_dda },
    { "mesh_face",  0x00413DFCU, TARGET_FACE_PREP,   (void*)hook_face_prepare },
    { "face_sort",  0x00413E06U, TARGET_FACE_SORT,    (void*)hook_face_sort },
    { "flat_face",  0x00413E2BU, TARGET_FLAT_FACE,    (void*)hook_flat_face },
    { "sprite_blit0", 0x00423F66U, TARGET_SPRITE_BLIT, (void*)hook_sprite_blit },
    { "sprite_blit1", 0x004241ABU, TARGET_SPRITE_BLIT, (void*)hook_sprite_blit },
    { "swarmer_mesh", 0x004242C8U, 0x004137A0U, (void*)hook_swarmer_mesh_draw },
    { "fun_shadow", 0x00423EB5U, 0x00413A10U, (void*)hook_fun_shadow },
    { "weapon_visual", 0x004244CEU, 0x00437E70U, (void*)hook_weapon_visual },
    { "smoke_quad", 0x00439F25U, 0x0043A090U, (void*)hook_smoke_quad },
    { "smoke_pass", 0x004240F6U, 0x00439EB0U, (void*)hook_swarmer_smoke_pass },
    { "smoke_sorted", 0x004243C4U, 0x00439EB0U, (void*)hook_swarmer_smoke_sorted },
    /* MCR-10 c4-bounce sf capture: the minimal all-proven trampoline at
     * the lateral-block cos call. */
    { "lat_cos",    0x00408E43U, TARGET_TRIG_COS,      (void*)hook_lat_cos_minimal },
};

static int install_hooks_fail_closed(void) {
    if (g_hooks_installed) return 1;
    const unsigned int count = (unsigned int)(sizeof(g_hook_sites) / sizeof(g_hook_sites[0]));

    /* Pass 1: fail-closed verification of every 5-byte call rel32 signature. */
    for (unsigned int i = 0; i < count; ++i) {
        const HookSite* s = &g_hook_sites[i];
#ifdef MCR_QA_CIRCUIT_LEDGER
        if (!g_circuit_ledger && is_circuit_hook(s)) continue;
#endif
        if ((s->hook_fn == (void*)hook_swarmer_smoke_pass || s->hook_fn == (void*)hook_swarmer_smoke_sorted) && !g_fun_swarmer_order_trace) continue;
        if (s->hook_fn == (void*)hook_car_effect_after_movement && !g_fun_car_effect_state) continue;
        if (s->hook_fn == (void*)hook_rear_bounds && !g_fun_rear_order_trace) continue;
        if (s->hook_fn == (void*)hook_rear_dispatch && !g_fun_rear_order_trace) continue;
        if (s->hook_fn == (void*)hook_audio_enqueue && !g_audio_trace && !g_frontend_audio_trace) continue;
        if (s->hook_fn == (void*)hook_smoke_quad && !g_smoke_dump && !g_fun_swarmer_smoke_pixels && !g_fun_swarmer_order_trace) continue;
        if (s->hook_fn == (void*)hook_fun_shadow && !g_fun_shadow_pixels && !g_fun_swarmer_shadow_pixels) continue;
        if (s->hook_fn == (void*)hook_swarmer_mesh_draw && !g_fun_swarmer_mesh_pixels && !g_fun_missile_mesh_pixels && !g_fun_car_mesh_pixels && !g_fun_swarmer_order_trace) continue;
        if (s->hook_fn == (void*)hook_weapon_visual && !g_fun_weapon_visual_trace) continue;
        if (s->hook_fn == (void*)hook_projectile_edges && !g_fun_trace) continue;
        if (s->hook_fn == (void*)hook_projectile_ground && (!g_fun_trace || !g_fun_proj_state_end)) continue;
        if (s->hook_fn == (void*)hook_homing_probe && !g_fun_homing_target_probe && (!g_fun_oracle_end || g_command_trace)) continue;
        if (s->hook_fn == (void*)hook_face_height && !g_fun_face_trace) continue;
        if (s->hook_fn == (void*)hook_course_load && g_fun_course_resource == 0U) continue;
        if (s->hook_fn == (void*)hook_vehicle_collision && !g_fun_collision_trace) continue;
        if ((!g_command_trace || !g_fun_oracle_end) &&
            (s->hook_fn == (void*)observe_decision || s->hook_fn == (void*)observe_latch)) continue;
        if (!g_fun_oracle_end && (s->hook_fn == (void*)hook_fun_rng_seed ||
             s->hook_fn == (void*)hook_fun_rng_draw) && s->call_va != 0x4191a7U &&
             (s->call_va < 0x421b78U || s->call_va > 0x42308dU)) continue;
        if ((s->hook_fn == (void*)hook_fun_rng_seed ||
             s->hook_fn == (void*)hook_fun_rng_draw) && !g_fun_rng_trace) continue;
        if (s->hook_fn == (void*)hook_fun_cosmetic_rng_draw && (!g_fun_cosmetic_rng_trace || g_fun_cosmetic_rng_full)) continue;
        if (s->hook_fn == (void*)hook_fun_cosmetic_rng_full && !g_fun_cosmetic_rng_full) continue;
        if (s->hook_fn == (void*)hook_fun_candidate_builder && !g_fun_candidate_trace) continue;
        if (s->hook_fn == (void*)hook_fun_contact_pred && !g_fun_contact_probe) continue;
        const uint8_t* insn = (const uint8_t*)(uintptr_t)s->call_va;
        if (insn[0] != 0xE8U) {
            char msg[128];
            char* p = append_str(msg, "ERROR sig_opcode ");
            p = append_str(p, s->name);
            p = append_str(p, " va=");
            p = append_hex32(p, s->call_va);
            *p = '\0';
            write_log_line(msg);
            return 0;
        }
        int32_t rel = 0;
        memcpy(&rel, insn + 1, sizeof(rel));
        uint32_t actual_target = s->call_va + 5U + (uint32_t)rel;
        if (actual_target != s->expected_target) {
            char msg[128];
            char* p = append_str(msg, "ERROR sig_target ");
            p = append_str(p, s->name);
            p = append_str(p, " got=");
            p = append_hex32(p, actual_target);
            *p = '\0';
            write_log_line(msg);
            return 0;
        }
    }

    /* Pass 2: atomic per-site rel32 redirect. */
    for (unsigned int i = 0; i < count; ++i) {
        const HookSite* s = &g_hook_sites[i];
#ifdef MCR_QA_CIRCUIT_LEDGER
        if (!g_circuit_ledger && is_circuit_hook(s)) continue;
#endif
        if ((s->hook_fn == (void*)hook_swarmer_smoke_pass || s->hook_fn == (void*)hook_swarmer_smoke_sorted) && !g_fun_swarmer_order_trace) continue;
        if (s->hook_fn == (void*)hook_car_effect_after_movement && !g_fun_car_effect_state) continue;
        if (s->hook_fn == (void*)hook_rear_bounds && !g_fun_rear_order_trace) continue;
        if (s->hook_fn == (void*)hook_rear_dispatch && !g_fun_rear_order_trace) continue;
        if (s->hook_fn == (void*)hook_audio_enqueue && !g_audio_trace && !g_frontend_audio_trace) continue;
        if (s->hook_fn == (void*)hook_smoke_quad && !g_smoke_dump && !g_fun_swarmer_smoke_pixels && !g_fun_swarmer_order_trace) continue;
        if (s->hook_fn == (void*)hook_fun_shadow && !g_fun_shadow_pixels && !g_fun_swarmer_shadow_pixels) continue;
        if (s->hook_fn == (void*)hook_swarmer_mesh_draw && !g_fun_swarmer_mesh_pixels && !g_fun_missile_mesh_pixels && !g_fun_car_mesh_pixels && !g_fun_swarmer_order_trace) continue;
        if (s->hook_fn == (void*)hook_weapon_visual && !g_fun_weapon_visual_trace) continue;
        if (s->hook_fn == (void*)hook_projectile_edges && !g_fun_trace) continue;
        if (s->hook_fn == (void*)hook_projectile_ground && (!g_fun_trace || !g_fun_proj_state_end)) continue;
        if (s->hook_fn == (void*)hook_homing_probe && !g_fun_homing_target_probe && (!g_fun_oracle_end || g_command_trace)) continue;
        if (s->hook_fn == (void*)hook_face_height && !g_fun_face_trace) continue;
        if (s->hook_fn == (void*)hook_course_load && g_fun_course_resource == 0U) continue;
        if (s->hook_fn == (void*)hook_vehicle_collision && !g_fun_collision_trace) continue;
        if ((!g_command_trace || !g_fun_oracle_end) &&
            (s->hook_fn == (void*)observe_decision || s->hook_fn == (void*)observe_latch)) continue;
        if (!g_fun_oracle_end && (s->hook_fn == (void*)hook_fun_rng_seed ||
             s->hook_fn == (void*)hook_fun_rng_draw) && s->call_va != 0x4191a7U &&
             (s->call_va < 0x421b78U || s->call_va > 0x42308dU)) continue;
        if ((s->hook_fn == (void*)hook_fun_rng_seed ||
             s->hook_fn == (void*)hook_fun_rng_draw) && !g_fun_rng_trace) continue;
        if (s->hook_fn == (void*)hook_fun_cosmetic_rng_draw && (!g_fun_cosmetic_rng_trace || g_fun_cosmetic_rng_full)) continue;
        if (s->hook_fn == (void*)hook_fun_cosmetic_rng_full && !g_fun_cosmetic_rng_full) continue;
        if (s->hook_fn == (void*)hook_fun_candidate_builder && !g_fun_candidate_trace) continue;
        if (s->hook_fn == (void*)hook_fun_contact_pred && !g_fun_contact_probe) continue;
        uint8_t* insn = (uint8_t*)(uintptr_t)s->call_va;
        DWORD old_prot = 0;
        if (!VirtualProtect((LPVOID)insn, 5U, PAGE_EXECUTE_READWRITE, &old_prot)) {
            write_log_line("ERROR VirtualProtect failed");
            return 0;
        }
        int32_t new_rel = (int32_t)((uintptr_t)s->hook_fn - (uintptr_t)(s->call_va + 5U));
        memcpy(insn + 1, &new_rel, sizeof(new_rel));
        DWORD dummy = 0;
        VirtualProtect((LPVOID)insn, 5U, old_prot, &dummy);
    }

    g_hooks_installed = 1;
    write_log_line("INFO installed verified QA hooks on canonical AsphaltDuell.exe");
    return 1;
}

static void append_telemetry_record(const uint8_t* coord, uint32_t sim_tick_val, int frozen_flag, uint8_t mask) {
    QaTelemetryRecord rec;
    memset(&rec, 0, sizeof(rec));
    /* MCR-10 c4-bounce sf trace: flush pending mid-function capture rows
     * through the proven per-frame file path. */
    flush_hook_capture_rows();
    rec.magic = QA_TELEM_MAGIC;
    rec.version = QA_TELEM_VERSION;
    rec.game_tick = rd_u32(coord, OFF_COORD_TICK);
    rec.virtual_ms = g_virt_ms;
    rec.race_type = rd_i32(coord, OFF_COORD_RACE_TYPE);
    rec.countdown_stage = rd_i32(coord, OFF_COORD_COUNTDOWN);
    rec.course_id = rd_u32(coord, OFF_COORD_COURSE_ID);
    rec.participant_count = rd_u32(coord, OFF_COORD_PARTICIPANTS);
    rec.rng_state = *(const uint32_t*)(uintptr_t)VA_GLOBAL_RNG_PTR;

    const uint8_t* car = coord + OFF_COORD_CAR0;
    rec.ground_face_idx = rd_i32(car, OFF_CAR_GROUND_FACE_IDX);
    rec.recovery_timer = rd_i32(car, OFF_CAR_RECOVERY_TIMER);
    rec.inv_hz = rd_i32(car, OFF_CAR_INV_HZ);
    rec.pos_x = rd_f64(car, OFF_CAR_POS_X);
    rec.pos_y = rd_f64(car, OFF_CAR_POS_Y);
    rec.pos_z = rd_f64(car, OFF_CAR_POS_Z);
    rec.vel_x = rd_f64(car, OFF_CAR_VEL_X);
    rec.vel_y = rd_f64(car, OFF_CAR_VEL_Y);
    rec.vel_z = rd_f64(car, OFF_CAR_VEL_Z);
    rec.planar_vx = rd_f64(car, OFF_CAR_PLANAR_VX);
    rec.planar_vy = rd_f64(car, OFF_CAR_PLANAR_VY);
    rec.fwd_x = rd_f64(car, OFF_CAR_FWD_X);
    rec.fwd_y = rd_f64(car, OFF_CAR_FWD_Y);
    rec.fwd_z = rd_f64(car, OFF_CAR_FWD_Z);
    rec.yaw = rd_f64(car, OFF_CAR_YAW);
    rec.pitch = rd_f64(car, OFF_CAR_PITCH);
    rec.roll = rd_f64(car, OFF_CAR_ROLL);
    rec.ground_z = rd_f64(car, OFF_CAR_GROUND_Z);
    rec.speed_f64 = rd_f64(car, OFF_CAR_SPEED);
    rec.speed = (float)rec.speed_f64;
    rec.visual_steer = rd_f32(car, OFF_CAR_VISUAL_STEER);
    rec.wheel_spin = rd_f32(car, OFF_CAR_WHEEL_SPIN);
    rec.steer_smoothed = rd_f32(car, OFF_CAR_STEER_SMOOTHED);
    rec.throttle_smoothed = rd_f32(car, OFF_CAR_THROT_SMOOTHED);
    rec.steer_target = rd_f32(car, OFF_CAR_STEER_TARGET);
    rec.throttle_target = rd_f32(car, OFF_CAR_THROT_TARGET);
    rec.camera_center = rd_f32(car, OFF_CAR_CAMERA_CENTER);
    rec.half_extent = rd_f32(car, OFF_CAR_HALF_EXTENT);
    rec.driver_buttons = rd_i32(car, OFF_CAR_DRIVER_BUTTONS);
    rec.driver_steer_i8 = (int8_t)g_last_driver_steer_i8;
    rec.driver_throt_i8 = (int8_t)g_last_driver_throt_i8;
    rec.surface_layer = (int8_t)rd_i32(car, OFF_CAR_SURFACE_LAYER);
    rec.sliding = rd_i8(car, OFF_CAR_SLIDING);
    rec.grip_state = rd_u8(car, OFF_CAR_GRIP_STATE);
    rec.grip_prev = rd_u8(car, OFF_CAR_GRIP_PREV);
    for (int i = 0; i < 4; ++i) {
        rec.skid_phases[i] = rd_u8(car, OFF_CAR_SKID_PHASES + (uint32_t)i);
    }
    rec.input_mask = mask;
    const uint8_t* engine_root = read_ptr(VA_GLOBAL_ENGINE_PTR);
    if (engine_root) {
        rec.camera_x = rd_i32(engine_root, OFF_ENGINE_DDRAW_MGR + OFF_DDRAW_CAM_X);
        rec.camera_y = rd_i32(engine_root, OFF_ENGINE_DDRAW_MGR + OFF_DDRAW_CAM_Y);
    }
    rec.sim_tick_index = sim_tick_val;
    rec.call_seq = g_call_seq;
    rec.current_health = rd_i32(car, OFF_CAR_HEALTH);
    rec.driver_race_ticks = rd_i32(car, OFF_CAR_RACE_TICKS);
    {
        int32_t laps = rd_i32(car, OFF_CAR_COMPLETED_LAPS);
        int32_t layer = rd_i32(car, OFF_CAR_FACE_ID);
        int32_t btimer = rd_i32(car, OFF_CAR_BOOSTER_TIMER);
        int32_t mhealth = rd_i32(car, OFF_CAR_MAX_HEALTH);
        int32_t otimer = rd_i32(car, OFF_CAR_OIL_SPIN_TIMER);
        rec.completed_laps = (uint8_t)(laps < 0 ? 0 : (laps > 255 ? 255 : laps));
        rec.oil_spin_active = rd_u8(car, OFF_CAR_OIL_SPIN_ACTIVE);
        rec.crossed_start = rd_u8(car, OFF_CAR_CROSSED_START);
        rec.current_layer = (int8_t)(layer < -128 ? -128 : (layer > 127 ? 127 : layer));
        rec.booster_timer = (int16_t)(btimer < -32768 ? -32768 : (btimer > 32767 ? 32767 : btimer));
        rec.max_health = (int16_t)(mhealth < -32768 ? -32768 : (mhealth > 32767 ? 32767 : mhealth));
        rec.oil_spin_timer = (int16_t)(otimer < -32768 ? -32768 : (otimer > 32767 ? 32767 : otimer));
        /* Driver lap total copy +0xac8 (reserved0). The former coordinator
         * lap total (+0x41420) slot now carries the green/red arrow booster
         * push counter +0xa54 (see qa_telemetry.h). */
        {
            const int32_t car_laps = rd_i32(car, OFF_CAR_LAP_TOTAL);
            const int32_t push_ticks = rd_i32(car, OFF_CAR_BOOST_PUSH_TICKS);
            rec.reserved0 = (uint8_t)(car_laps < 0 ? 0 : (car_laps > 255 ? 255 : car_laps));
            rec.push_ticks = (int16_t)(push_ticks < -32768 ? -32768 : (push_ticks > 32767 ? 32767 : push_ticks));
        }
    }

    /* v2 diagnostic channels (qa_telemetry.h): the exact per-tick movement
     * inputs FUN_00408590 reads. */
    rec.slope_magnitude = rd_f32(car, OFF_CAR_SLOPE_MAG);
    rec.slope_azimuth = rd_f32(car, OFF_CAR_SLOPE_AZ);
    rec.gravity_factor = rd_f32(car, OFF_CAR_GRAVITY_F);
    rec.mass_factor = rd_f32(car, OFF_CAR_MASS_F);
    rec.base_accel_f = rd_f32(car, OFF_CAR_BASE_ACCEL);
    rec.lat_threshold = rd_f64(car, OFF_CAR_LAT_THRESHOLD);
    rec.lat_threshold_f = (float)rec.lat_threshold;
    rec.drag = rd_f64(car, OFF_CAR_K_DRAG);
    rec.k_drag_f = (float)rec.drag;
    rec.rolling = rd_f64(car, OFF_CAR_K_ROLL);
    rec.k_roll_f = (float)rec.rolling;
    rec.drive_power = rd_f64(car, OFF_CAR_TOP_SPEED2);
    rec.top_speed_f = (float)rec.drive_power;
    rec.steer_sens_f = rd_f32(car, OFF_CAR_STEER_SENS);
    rec.nominal_f = rd_f32(car, OFF_CAR_NOMINAL);
    rec.dt_scale_f = rd_f32(car, OFF_CAR_DT_SCALE);
    rec.mini_push_amp = rd_f32(car, OFF_CAR_MINI_PUSH_AMP);
    rec.slip_ratio_f = rd_f32(car, OFF_CAR_SLIP_RATIO);
    rec.lat_accel_f = rd_f32(car, OFF_CAR_LAT_ACCEL);
    rec.wall_drag_timer = rd_f32(car, OFF_CAR_WALL_DRAG_TIMER);
    rec.surface_index = rd_i32(car, OFF_CAR_SURFACE_INDEX);
    rec.mini_push_counter = rd_i32(car, OFF_CAR_BOOSTER_TIMER);
    rec.skid_mode = rd_i32(car, OFF_CAR_SKID_MODE);
    rec.skid_counter = rd_i32(car, OFF_CAR_SKID_COUNTER);
    rec.oracle_magic = 0x3143524FU;
    rec.hazard_cooldown = rd_i32(car, 0x7a8U);
    rec.smoke_ticks = rd_i32(car, 0xa08U);
    rec.barrier_cooldown = rd_i32(car, 0xab8U);
    rec.respawn_timer = rd_i32(car, 0x90cU);
    rec.finish_lock = rd_u8(car, 0xad3U);
    rec.glue_active = rd_u8(car, 0x7a6U);
    rec.health_limit = rd_i32(car, OFF_CAR_MAX_HEALTH);
    rec.push_remaining = rd_i32(car, OFF_CAR_BOOST_PUSH_TICKS);
    rec.spin_remaining = rd_i32(car, OFF_CAR_OIL_SPIN_TIMER);
    rec.face_id = rd_i32(car, OFF_CAR_FACE_ID);
    if (rec.race_type == 1 && rec.oracle_magic) {
        rec.route_magic = 0x31455452U; /* RTE1 */
        rec.signed_lap = rd_i32(car, 0xac4U);
        rec.checkpoint = rd_i32(car, 0xad4U);
        rec.required = rd_i32(car, 0xad8U);
        rec.lap_ticks = rd_i32(car, 0xadcU);
        rec.crossing_flag = rd_u8(car, 0xad0U);
        /* FUN_0040c9f0 stores the selected record at 0x40cb8e and
         * tests these exact fields at 0x40cbcb and 0x40cdd3. */
        const uint8_t* segment = (const uint8_t*)(uintptr_t)rd_u32(car, 0xaf8U);
        rec.segment_index = segment ? (int16_t)rd_u32(segment, 0x24U) : -1;
        rec.segment_kind = segment ? rd_u8(segment, 0x26U) : 0;
    }

    uint16_t flags = 0U;
    if (frozen_flag) flags |= QA_FLAG_COUNTDOWN_FROZEN;
    if (rd_u8(car, OFF_CAR_ON_GROUND) != 0U) flags |= QA_FLAG_ON_GROUND;
    if (rd_u8(car, OFF_CAR_ACTIVE) != 0U) flags |= QA_FLAG_ACTIVE_CAR;
    if (g_captured_this_step) flags |= QA_FLAG_FRAME_CAPTURED;
    if (g_mode == QA_MODE_INTERACTIVE) flags |= QA_FLAG_INTERACTIVE;
    if (rec.sliding != 0) flags |= QA_FLAG_SLIDING;
    if (rec.countdown_stage >= 0 && rec.countdown_stage <= 2 &&
        rd_u8(car, OFF_CAR_CROSSED_START) != 0U &&
        rd_u8(car, OFF_CAR_ACTIVE) == 0U) {
        flags |= QA_FLAG_FALSE_START;
    }
    rec.flags = flags;

    g_last_record = rec;
    g_has_last_record = 1;

    if (g_telem_handle != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(g_telem_handle, &rec, (DWORD)sizeof(rec), &written, 0);
    }
}

static void write_rgb565_ppm(uint32_t sim_tick, const uint16_t* pixels, uint32_t stride_words) {
    const uint32_t width = 640U;
    const uint32_t height = 460U;
    if (!pixels || stride_words < width || stride_words > 4096U) return;

    char path[128];
    char* fp = append_str(path, QA_FRAMES_DIR "\\frame_");
    fp = append_u32_pad6(fp, sim_tick);
    fp = append_str(fp, ".ppm");
    *fp = '\0';

    const char* hdr = "P6\n640 460\n255\n";
    unsigned int hlen = c_strlen(hdr);
    memcpy(g_ppm_buf, hdr, hlen);
    uint8_t* dst = g_ppm_buf + hlen;

    for (uint32_t y = 0; y < height; ++y) {
        const uint16_t* row = pixels + y * stride_words;
        for (uint32_t x = 0; x < width; ++x) {
            uint16_t p = row[x];
            uint32_t r5 = (p >> 11) & 0x1FU;
            uint32_t g6 = (p >> 5) & 0x3FU;
            uint32_t b5 = p & 0x1FU;
            *dst++ = (uint8_t)((r5 << 3) | (r5 >> 2));
            *dst++ = (uint8_t)((g6 << 2) | (g6 >> 4));
            *dst++ = (uint8_t)((b5 << 3) | (b5 >> 2));
        }
    }

    HANDLE hf = CreateFileA(
        path, GENERIC_WRITE, FILE_SHARE_READ, 0,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (hf != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(hf, g_ppm_buf, (DWORD)(hlen + width * height * 3U), &written, 0);
        FlushFileBuffers(hf);
        CloseHandle(hf);
    }
}

/* Post-HUD capture: the full back buffer after FUN_0043c390 has drawn the
 * race HUD. Dimensions come from the DirectDraw manager (+0x358 width,
 * +0x35c height) so the writer follows the live presentation mode. */
static void write_rgb565_ppm_full(
    uint32_t sim_tick, const uint16_t* pixels, uint32_t stride_words,
    uint32_t width, uint32_t height) {
    if (!pixels || width == 0U || width > 1024U || height == 0U || height > 768U) return;
    if (stride_words < width || stride_words > 4096U) return;

    char path[128];
    char* fp = append_str(path, QA_FRAMES_FULL_DIR "\\frame_full_");
#ifdef MCR_QA_CIRCUIT_SEASON
    fp = append_u32(fp, g_fun_matches);
    fp = append_str(fp, "_");
#endif
    fp = append_u32_pad6(fp, sim_tick);
    fp = append_str(fp, ".ppm");
    *fp = '\0';

    char hdr[48];
    char* hp = append_str(hdr, "P6\n");
    hp = append_u32(hp, width);
    *hp++ = ' ';
    hp = append_u32(hp, height);
    hp = append_str(hp, "\n255\n");
    *hp = '\0';
    const unsigned int hlen = (unsigned int)(hp - hdr);
    memcpy(g_ppm_buf, hdr, hlen);
    uint8_t* dst = g_ppm_buf + hlen;

    for (uint32_t y = 0; y < height; ++y) {
        const uint16_t* row = pixels + y * stride_words;
        for (uint32_t x = 0; x < width; ++x) {
            uint16_t p = row[x];
            uint32_t r5 = (p >> 11) & 0x1FU;
            uint32_t g6 = (p >> 5) & 0x3FU;
            uint32_t b5 = p & 0x1FU;
            *dst++ = (uint8_t)((r5 << 3) | (r5 >> 2));
            *dst++ = (uint8_t)((g6 << 2) | (g6 >> 4));
            *dst++ = (uint8_t)((b5 << 3) | (b5 >> 2));
        }
    }

    HANDLE hf = CreateFileA(
        path, GENERIC_WRITE, FILE_SHARE_READ, 0,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (hf != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(hf, g_ppm_buf, (DWORD)(hlen + width * height * 3U), &written, 0);
        FlushFileBuffers(hf);
        CloseHandle(hf);
    }
}

static void pump_win32_messages(void) {
    MSG_MIN msg;
    while (PeekMessageA(&msg, 0, 0U, 0U, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

static void finish_and_exit_cleanly(const char* final_state) {
    g_race_coord = 0;
#ifdef MCR_QA_BATCH_DIAGNOSTICS
    if (g_sf_trace_handle != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(g_sf_trace_handle);
        CloseHandle(g_sf_trace_handle);
        g_sf_trace_handle = INVALID_HANDLE_VALUE;
    }
#endif
    if (g_telem_handle != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(g_telem_handle);
        CloseHandle(g_telem_handle);
        g_telem_handle = INVALID_HANDLE_VALUE;
    }
    publish_step_state(final_state);
    write_log_line("INFO QA session finished cleanly");
    if (g_log_handle != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(g_log_handle);
        CloseHandle(g_log_handle);
        g_log_handle = INVALID_HANDLE_VALUE;
    }
    if (g_exit_on_done) {
        ExitProcess(0U);
    }
}

static void poll_interactive_commands(void) {
    static char cmd_buf[4096];
    if (g_telem_handle != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(g_telem_handle);
    }
    publish_step_state("PAUSED");

    for (;;) {
        pump_win32_messages();
        if (file_exists(QA_STEP_CMD_PATH)) {
            DWORD len = read_whole_file(QA_STEP_CMD_PATH, cmd_buf, sizeof(cmd_buf));
            if (len > 0) {
                uint32_t seq = 0U;
                uint32_t ticks = 0U;
                uint32_t mask = 0U;
                int is_step = 0;
                int is_stop = 0;

                char* cur = cmd_buf;
                while (*cur) {
                    while (*cur == ' ' || *cur == '\t' || *cur == '\r' || *cur == '\n') ++cur;
                    if (!*cur) break;
                    char* line = cur;
                    while (*cur && *cur != '\r' && *cur != '\n') ++cur;
                    if (*cur) *cur++ = '\0';
                    char* eq = line;
                    while (*eq && *eq != '=') ++eq;
                    if (*eq != '=') continue;
                    *eq = '\0';
                    const char* k = line;
                    const char* v = eq + 1;
                    if (c_streq(k, "SEQ")) seq = parse_u32(v, 0);
                    else if (c_streq(k, "TICKS")) ticks = parse_u32(v, 0);
                    else if (c_streq(k, "MASK")) mask = parse_u32(v, 0);
                    else if (c_streq(k, "CMD")) {
                        if (c_streq(v, "STEP")) is_step = 1;
                        else if (c_streq(v, "STOP")) is_stop = 1;
                    }
                }

                if (seq > g_last_cmd_seq) {
                    g_last_cmd_seq = seq;
                    if (is_stop) {
                        finish_and_exit_cleanly("STOPPED");
                        return;
                    }
                    if (is_step) {
                        g_interactive_mask = mask & 0xFFU;
                        g_interactive_stop_sim_tick = g_sim_ticks + ticks;
                        publish_step_state("RUNNING");
                        return;
                    }
                }
            }
        }
        Sleep(10U);
    }
}

/* ---------------- Hook Implementations ---------------- */
#include "qa_fun_oracle.h"
#include "qa_decision_oracle.h"

/* Bounded call-site traces: keep the original generator and seed routine. */
static void write_fun_rng_row(uint32_t site, uint32_t before, uint32_t count,
                              uint32_t after, uint32_t value) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    static uint32_t rows = 0U;
    if (rows >= 512U) return;
    if (file == INVALID_HANDLE_VALUE)
        file = CreateFileA(QA_IO_DIR "\\fun_rng_calls.bin", GENERIC_WRITE,
                           FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (file != INVALID_HANDLE_VALUE) {
        const uint32_t row[] = {site, before, count, after, value};
        DWORD written = 0;
        WriteFile(file, row, sizeof(row), &written, 0);
        ++rows;
    }
}

static void __cdecl hook_fun_rng_seed(uint32_t seed) {
    const uint32_t site = (uint32_t)(uintptr_t)__builtin_return_address(0) - 5U;
    const uint32_t before = *(const uint32_t*)(uintptr_t)0x0046F1ECU;
    /* Only the initial clock argument is controlled. No live-state correction. */
    if (g_fun_oracle_end && site == 0x4191a7U) seed = g_fun_oracle_seed;
    const uint32_t calls = *(const uint32_t*)(uintptr_t)0x0046F1F0U;
    ((void (__cdecl *)(uint32_t))(uintptr_t)0x0044EBF0U)(seed);
    oracle_rng(0, site, before, calls, *(const uint32_t*)(uintptr_t)0x0046F1ECU, seed);
    write_fun_rng_row(site, before, 0U, *(const uint32_t*)(uintptr_t)0x0046F1ECU, seed);
}

static uint32_t __cdecl hook_fun_rng_draw(void) {
    const uint32_t site = (uint32_t)(uintptr_t)__builtin_return_address(0) - 5U;
    const uint32_t before = *(const uint32_t*)(uintptr_t)0x0046F1ECU;
    const uint32_t count = *(const uint32_t*)(uintptr_t)0x0046F1F0U;
    const uint32_t value = ((uint32_t (__cdecl *)(void))(uintptr_t)0x0044EC20U)();
    oracle_rng(1, site, before, count, *(const uint32_t*)(uintptr_t)0x0046F1ECU, value);
    write_fun_rng_row(site, before, count, *(const uint32_t*)(uintptr_t)0x0046F1ECU, value);
    return value;
}

/* Read-only call-through trace for verified cosmetic RNG call sites. */
static uint32_t __cdecl hook_fun_cosmetic_rng_draw(void) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    static uint32_t rows = 0U;
    const uint32_t site = (uint32_t)(uintptr_t)__builtin_return_address(0) - 5U;
    const uint32_t tick = g_race_coord ? rd_u32(g_race_coord, OFF_COORD_TICK) : 0U;
    const uint32_t before = *(const uint32_t*)(uintptr_t)VA_GLOBAL_RNG_PTR;
    const uint32_t value = ((uint32_t (__cdecl *)(void))(uintptr_t)0x0044FCB0U)();
    const uint32_t after = *(const uint32_t*)(uintptr_t)VA_GLOBAL_RNG_PTR;
    if (g_in_race && rows < 4096U) {
        if (file == INVALID_HANDLE_VALUE)
            file = CreateFileA(QA_IO_DIR "\\fun_cosmetic_rng_calls.bin", GENERIC_WRITE,
                               FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (file != INVALID_HANDLE_VALUE) {
            const uint32_t row[] = {tick, site, before, after, value};
            DWORD written = 0;
            WriteFile(file, row, sizeof(row), &written, 0);
            ++rows;
        }
    }
    return value;
}

/* Opt-in comprehensive direct-call trace, including before race entry. */
static uint32_t __cdecl hook_fun_cosmetic_rng_full(void) {
    static HANDLE file = INVALID_HANDLE_VALUE;
    static uint32_t rows = 0U;
    const uint32_t site = (uint32_t)(uintptr_t)__builtin_return_address(0) - 5U;
    const uint32_t tick = g_in_race && g_race_coord ? rd_u32(g_race_coord, OFF_COORD_TICK) : 0xffffffffU;
    const uint32_t before = *(const uint32_t*)(uintptr_t)VA_GLOBAL_RNG_PTR;
    const uint32_t value = ((uint32_t (__cdecl *)(void))(uintptr_t)0x0044FCB0U)();
    const uint32_t after = *(const uint32_t*)(uintptr_t)VA_GLOBAL_RNG_PTR;
    oracle_rng(2, site, before, 0U, after, value);
    if (rows < 8192U) {
        if (file == INVALID_HANDLE_VALUE)
            file = CreateFileA(QA_IO_DIR "\\fun_cosmetic_full_calls.bin", GENERIC_WRITE,
                               FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (file != INVALID_HANDLE_VALUE) {
            const uint32_t row[] = {tick, site, before, after, value};
            DWORD written = 0U;
            WriteFile(file, row, sizeof(row), &written, 0);
            ++rows;
        }
    }
    return value;
}

static void __fastcall hook_fun_candidate_builder(void* course, uint32_t unused_edx,
                                                   void* candidate_storage) {
    (void)unused_edx;
    ((fn_fun_candidate_builder_t)(uintptr_t)0x0044D300U)(course, candidate_storage);
    if (!g_fun_candidate_trace || !course) return;

    /* FUN_0044d300 writes four-byte records: face index (u16), grid X, grid Y.
     * Cap the trace before dereferencing the canonical course object's output. */
    const uint32_t count = rd_u32((const uint8_t*)course, 0x3f74U);
    const uint32_t records = rd_u32((const uint8_t*)course, 0x3f78U);
    if (count == 0U || count > 4096U || records < 0x10000U || records >= 0x7fff0000U) {
        write_log_line("ERROR FUN_CANDIDATE_TRACE invalid count or storage");
        return;
    }
    if ((uintptr_t)candidate_storage != (uintptr_t)records) {
        write_log_line("ERROR FUN_CANDIDATE_TRACE output pointer mismatch");
        return;
    }

    HANDLE file = CreateFileA(QA_IO_DIR "\\fun_candidates.bin", GENERIC_WRITE,
                              FILE_SHARE_READ, 0, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, 0);
    if (file == INVALID_HANDLE_VALUE) {
        write_log_line("ERROR FUN_CANDIDATE_TRACE could not create output");
        return;
    }
    const uint32_t header[2] = {0x31434e46U, count}; /* "FNC1", count */
    DWORD written = 0U;
    const BOOL header_ok = WriteFile(file, header, sizeof(header), &written, 0) &&
                           written == sizeof(header);
    DWORD record_bytes = 0U;
    const BOOL records_ok = header_ok && WriteFile(
        file, (const void*)(uintptr_t)records, count * 4U, &record_bytes, 0) &&
        record_bytes == count * 4U;
    CloseHandle(file);
    if (header_ok && records_ok) {
        write_log_line("INFO FUN_CANDIDATE_TRACE captured ordered objective candidates");
    } else {
        write_log_line("ERROR FUN_CANDIDATE_TRACE incomplete output");
    }
}

static char __fastcall hook_init_step(void* coord) {
#ifdef MCR_QA_CIRCUIT_LEDGER
    if (g_circuit_races) {
        ++g_fun_matches;
        if (!load_circuit_inputs()) {
            write_log_line("ERROR invalid circuit replay inputs");
            oracle_bad = 1U;
            finish_and_exit_cleanly("ERROR");
            return 0;
        }
        oracle_phase = oracle_polls = 0U;
        if (g_fun_matches == g_circuit_races) {
            g_max_sim_ticks = g_fun_second_end + 1U;
            g_fun_oracle_end = g_fun_second_end;
        }
    } else
#endif
    if (g_fun_second_end) {
        ++g_fun_matches;
        if (g_fun_matches == 2U) {
            g_max_sim_ticks = g_fun_second_end + 1U;
            g_fun_oracle_end = g_fun_second_end;
            oracle_polls = 0U;
            oracle_phase = 0U;
        } else if (g_fun_matches > 2U) {
            write_log_line("ERROR extra Fun race");
        }
    }
    g_in_race = 1;
    g_race_coord = (const uint8_t*)coord;
    g_base_ms = 10000U;
    g_virt_ms = 10000U;
    g_call_seq = 0U;
    g_sim_ticks = 0U;
    g_pending_frame_sim_tick = 0xFFFFFFFFU;
    g_step_rec_sim_tick = 0xFFFFFFFFU;
    g_step_frozen = 0;
    g_step_active_mask = 0U;
    g_has_last_record = 0;
    g_last_driver_steer_i8 = 0U;
    g_last_driver_throt_i8 = 0U;
    if (g_telem_handle != INVALID_HANDLE_VALUE) CloseHandle(g_telem_handle);
    g_telem_handle = CreateFileA(
        QA_TELEM_PATH, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    write_log_line("INFO hook_init_step race entered");
    fn_coord_bool_t real_fn = (fn_coord_bool_t)(uintptr_t)TARGET_LOOP_STEP;
    oracle_checkpoint(coord, 0U);
    oracle_phase = 1U;
    char ok = real_fn(coord);
    oracle_checkpoint(coord, 1U);
    oracle_phase = 3U;
    publish_step_state("INIT");
    return ok;
}

static uint32_t __cdecl hook_clk_init(void) {
    g_base_ms = 10000U;
    g_virt_ms = 10000U;
    return g_base_ms;
}

static uint32_t __cdecl hook_clk_loop(void) {
    const uint8_t* coord = g_race_coord;
    if (!coord) return g_virt_ms;
    uint32_t tick = rd_u32(coord, OFF_COORD_TICK);
    g_virt_ms = ms_for_tick(tick);
    return g_virt_ms;
}

static uint32_t __cdecl hook_clk_virtual(void) {
    return g_virt_ms;
}

static uint32_t __cdecl hook_msg_pump(void) {
#ifdef MCR_QA_CIRCUIT_PAUSE
    request_circuit_pause();
#endif
    /* Headless Xvfb captures can trigger focus-loss (engine_root+0xc5cc == 1), which
     * causes FUN_00426870 to spin forever inside GetMessageA waiting for focus. */
    pump_win32_messages();
    uint8_t* engine_root = *(uint8_t* const*)(uintptr_t)VA_GLOBAL_ENGINE_PTR;
    if (!engine_root) return 0U;
    uint32_t st = rd_u32(engine_root, OFF_ENGINE_WINDOW_STATE);
    if (st == 1U) {
        uint32_t zero = 0U;
        memcpy(engine_root + OFF_ENGINE_WINDOW_STATE, &zero, sizeof(zero));
        return 0U;
    }
    return st;
}

static void __fastcall hook_input_poll(void* driver_mgr) {
    fn_input_poll_t real_fn = (fn_input_poll_t)(uintptr_t)TARGET_INPUT_POLL;
    real_fn(driver_mgr);
    if (driver_mgr) {
        g_last_driver_steer_i8 = rd_u8((const uint8_t*)driver_mgr, 0x10U);
        g_last_driver_throt_i8 = rd_u8((const uint8_t*)driver_mgr, 0x11U);
    }
}

/* Participant struct for the tick-499 preparation keys (FUN_PREPARE_CAR). The
 * car block stride is COLLISION_CAR_STRIDE (0xbb8), the same as fun_duel_emp.bin. */
static uint8_t* prepare_car_ptr(const uint8_t* coord, uint32_t index) {
    return (uint8_t*)coord + OFF_COORD_CAR0 + (size_t)index * COLLISION_CAR_STRIDE;
}

/* Writes one car's position, yaw, forward XY and zero planar velocity from six
 * micro-unit values (x, y, z, yaw, fx, fy), as FUN_PREPARE_POSE does. */
static void write_pose_um(uint8_t* car, const int64_t um[6]) {
    *(double*)(car + OFF_CAR_POS_X) = (double)um[0] / 1000000.0;
    *(double*)(car + OFF_CAR_POS_Y) = (double)um[1] / 1000000.0;
    *(double*)(car + OFF_CAR_POS_Z) = (double)um[2] / 1000000.0;
    *(double*)(car + OFF_CAR_YAW)   = (double)um[3] / 1000000.0;
    *(double*)(car + OFF_CAR_FWD_X) = (double)um[4] / 1000000.0;
    *(double*)(car + OFF_CAR_FWD_Y) = (double)um[5] / 1000000.0;
    *(double*)(car + OFF_CAR_FWD_Z) = 0.0;
    *(double*)(car + OFF_CAR_PLANAR_VX) = 0.0;
    *(double*)(car + OFF_CAR_PLANAR_VY) = 0.0;
}

/* Participant count for the per-car traces, capped at the eight-car coordinator. */
static uint32_t trace_participants(const uint8_t* coord) {
    uint32_t n = rd_u32(coord, OFF_COORD_PARTICIPANTS);
    return n > 8U ? 8U : n;
}

/* FUN_0040f630 is thiscall with five stack arguments (ret 0x14). The probe
 * runs only on a private manager clone: reset its pool and bucket heads, then
 * let the original allocator build all linked records. Cosmetic RNG is restored.
 * Last case changes kind words to 11 to prepare an all-protected full pool;
 * it does not claim those records are naturally created flags. */
typedef uint8_t (__thiscall *fn_rear_allocate_t)(void*, const float*, int32_t,
                                                int32_t, int32_t, int32_t);
static void probe_rear_full_pool(const uint8_t* coord) {
    uint8_t* manager = g_fun_rear_pool_clone;
    uint32_t out[12] = {0};
    const fn_rear_allocate_t alloc = (fn_rear_allocate_t)(uintptr_t)0x0040F630U;
    uint32_t* rng = (uint32_t*)(uintptr_t)0x00470C4CU;
    const uint32_t saved_rng = *rng;
    float position[3] = {0.0f, 0.0f, 0.0f};
    memcpy(manager, coord + 0x3b70cU, sizeof(g_fun_rear_pool_clone));
    /* The 13 original 28-byte definition records are copied before any
     * preparation; the output stays in the ignored QA directory. */
    HANDLE defs = CreateFileA(QA_IO_DIR "\\fun_rear_pool_defs.bin", GENERIC_WRITE,
                              FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (defs != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(defs, manager + 0x1c4U, 13U * 28U, &written, 0);
        CloseHandle(defs);
    }
    for (uint32_t i = 0; i < 64U; ++i)
        *(uint32_t*)(manager + 0x57d8U + i * 4U) = 0U;
    for (uint32_t i = 0; i < 600U; ++i)
        *(int32_t*)(manager + 0x358U + i * 32U) = -1;
    *(int32_t*)(manager + 0x57c0U) = 0;
    out[0] = 0x35365052U; /* RP65 */
    for (uint32_t i = 0; i < 600U; ++i) {
        const int32_t kind = i == 5U ? 1 : (i == 501U ? 2 : 0);
        if (alloc(manager, position, kind, 0, 0, 0) != 1U) ++out[1];
    }
    for (uint32_t i = 0; i < 600U; ++i)
        if (rd_i32(manager, 0x358U + i * 32U) >= 0) ++out[2];
    for (uint32_t attempt = 0; attempt < 3U; ++attempt) {
        position[0] = (float)(attempt + 1U);
        out[3U + attempt * 2U] = alloc(manager, position, 0, 0, 0, 0);
        out[4U + attempt * 2U] = 0xffffffffU;
        for (uint32_t i = 0; i < 600U; ++i) {
            float x;
            memcpy(&x, manager + 0x348U + i * 32U, sizeof(x));
            if (x == position[0]) out[4U + attempt * 2U] = i;
        }
    }
    for (uint32_t i = 0; i < 600U; ++i)
        *(uint16_t*)(manager + 0x354U + i * 32U) = 11U;
    position[0] = 4.0f;
    out[9] = alloc(manager, position, 0, 0, 0, 0);
    for (uint32_t i = 0; i < 600U; ++i) {
        float x;
        memcpy(&x, manager + 0x348U + i * 32U, sizeof(x));
        if (x == position[0]) ++out[10];
        if (rd_i32(manager, 0x358U + i * 32U) >= 0) ++out[11];
    }
    *rng = saved_rng;
    HANDLE h = CreateFileA(QA_IO_DIR "\\fun_rear_pool_probe.bin", GENERIC_WRITE,
                           FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(h, out, sizeof(out), &written, 0);
        CloseHandle(h);
    }
    write_log_line("INFO FUN_REAR_POOL_PROBE finished private allocator clone");
}

/* Mixed-kind saturation, using only a private manager clone. The real allocator
 * creates all 600 records and all bucket links; only cosmetic RNG is restored. */
static void probe_mixed_full_pool(const uint8_t* coord) {
    uint8_t* manager = g_fun_rear_pool_clone;
    uint32_t out[12] = {0x37305052U};
    const fn_rear_allocate_t alloc = (fn_rear_allocate_t)(uintptr_t)0x0040F630U;
    uint32_t* rng = (uint32_t*)(uintptr_t)0x00470C4CU;
    const uint32_t saved_rng = *rng;
    float pos[3] = {0.0f, 0.0f, 0.0f};
    memcpy(manager, coord + 0x3b70cU, sizeof(g_fun_rear_pool_clone));
    for (uint32_t i = 0; i < 64U; ++i)
        *(uint32_t*)(manager + 0x57d8U + i * 4U) = 0U;
    for (uint32_t i = 0; i < 600U; ++i)
        *(int32_t*)(manager + 0x358U + i * 32U) = -1;
    *(int32_t*)(manager + 0x57c0U) = 0;
    for (uint32_t i = 0; i < 600U; ++i) {
        const int32_t kind = i == 0U ? 9 : i == 1U ? 10 : i == 5U ? 1 : 0;
        if (alloc(manager, pos, kind, 0, 0, 0) != 1U) ++out[1];
    }
    for (uint32_t i = 0; i < 600U; ++i)
        if (rd_i32(manager, 0x358U + i * 32U) >= 0) ++out[2];
    const int32_t kinds[4] = {0, 0, 10, 9};
    for (uint32_t a = 0; a < 4U; ++a) {
        pos[0] = (float)(a + 1U);
        out[3U + a * 2U] = alloc(manager, pos, kinds[a], 0, 0, 0);
        out[4U + a * 2U] = 0xffffffffU;
        for (uint32_t i = 0; i < 600U; ++i) {
            float x;
            memcpy(&x, manager + 0x348U + i * 32U, sizeof(x));
            if (x == pos[0]) out[4U + a * 2U] = i;
        }
    }
    for (uint32_t i = 0; i < 600U; ++i)
        if (rd_i32(manager, 0x358U + i * 32U) >= 0) ++out[11];
    *rng = saved_rng;
    HANDLE h = CreateFileA(QA_IO_DIR "\\fun_mixed_pool_probe.bin", GENERIC_WRITE,
                           FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(h, out, sizeof(out), &written, 0);
        CloseHandle(h);
    }
    write_log_line("INFO FUN_MIXED_POOL_PROBE finished private allocator clone");
}

/* Saturated clone with an actually allocated protected flag in slot zero. */
static void probe_flag_full_pool(const uint8_t* coord) {
    uint8_t* manager = g_fun_rear_pool_clone;
    uint32_t out[9] = {0x38305052U};
    const fn_rear_allocate_t alloc = (fn_rear_allocate_t)(uintptr_t)0x0040F630U;
    uint32_t* rng = (uint32_t*)(uintptr_t)0x00470C4CU;
    const uint32_t saved_rng = *rng;
    float pos[3] = {0.0f, 0.0f, 0.0f};
    memcpy(manager, coord + 0x3b70cU, sizeof(g_fun_rear_pool_clone));
    for (uint32_t i = 0; i < 64U; ++i) *(uint32_t*)(manager + 0x57d8U + i * 4U) = 0U;
    for (uint32_t i = 0; i < 600U; ++i) *(int32_t*)(manager + 0x358U + i * 32U) = -1;
    *(int32_t*)(manager + 0x57c0U) = 0;
    for (uint32_t i = 0; i < 600U; ++i) {
        const int32_t kind = i == 0U ? 11 : i == 1U ? 9 : 0;
        if (alloc(manager, pos, kind, 0, 0, 0) != 1U) ++out[1];
    }
    for (uint32_t a = 0; a < 2U; ++a) {
        pos[0] = (float)(a + 1U);
        out[2U + a * 2U] = alloc(manager, pos, a == 0U ? 0 : 11, 0, 0, 0);
        out[3U + a * 2U] = 0xffffffffU;
        for (uint32_t i = 0; i < 600U; ++i) {
            float x; memcpy(&x, manager + 0x348U + i * 32U, sizeof(x));
            if (x == pos[0]) out[3U + a * 2U] = i;
        }
    }
    out[6] = rd_u32(manager, 0x354U) & 0xffffU;
    out[7] = rd_u32(manager, 0x354U + 32U) & 0xffffU;
    for (uint32_t i = 0; i < 600U; ++i)
        if (rd_i32(manager, 0x358U + i * 32U) >= 0) ++out[8];
    *rng = saved_rng;
    HANDLE h = CreateFileA(QA_IO_DIR "\\fun_flag_pool_probe.bin", GENERIC_WRITE,
                           FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (h != INVALID_HANDLE_VALUE) { DWORD written = 0; WriteFile(h, out, sizeof(out), &written, 0); CloseHandle(h); }
    write_log_line("INFO FUN_FLAG_POOL_PROBE finished private allocator clone");
}

static char __fastcall hook_loop_step(void* coord) {
    const uint8_t* cptr = (const uint8_t*)coord;
    g_race_coord = cptr;
    int frozen = is_countdown_frozen(cptr);
    uint8_t active_mask = frozen ? 0U : current_active_mask();

    if (g_fun_rear_pool_probe && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 499U) {
        const uint32_t probe = g_fun_rear_pool_probe;
        g_fun_rear_pool_probe = 0U;
        if (probe == 3U) probe_flag_full_pool(cptr);
        else if (probe == 2U) probe_mixed_full_pool(cptr);
        else probe_rear_full_pool(cptr);
    }

    if (g_fun_rear_order_shift && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 511U) {
        uint8_t* car = prepare_car_ptr(coord, 0U);
        *(double*)(car + OFF_CAR_POS_X) += 0.02;
        g_fun_rear_order_shift = 0U;
        write_log_line("INFO FUN_REAR_ORDER_SHIFT moved P0 X by 0.02 before second placement");
    }

    /* Research-only slot setup before an ordinary scripted front-1 press.
     * The original trigger, constructor, update and collision still run. */
    if (g_fun_prepare_rear >= 1U && g_fun_prepare_rear <= 5U &&
        g_fun_trace && g_in_race && coord && rd_u32(cptr, OFF_COORD_TICK) == 499U) {
        uint8_t* car = prepare_car_ptr(coord, g_fun_prepare_car);
        *(int32_t*)(car + 0x958U) = (int32_t)g_fun_prepare_rear - 1;
        *(int32_t*)(car + 0x964U) = 2;
        g_fun_prepare_rear = 0U;
        write_log_line("INFO FUN_PREPARE_REAR prepared rear id and two charges");
    }
    /* Research-only: set extra ID and charges before the original input path. */
    if (g_fun_prepare_extra >= 1U && g_fun_prepare_extra <= 2U &&
        g_fun_trace && g_in_race && coord && rd_u32(cptr, OFF_COORD_TICK) == 499U) {
        uint8_t* car = prepare_car_ptr(coord, g_fun_prepare_car);
        *(int32_t*)(car + 0x970U) = (int32_t)g_fun_prepare_extra - 1;
        *(int32_t*)(car + 0x974U) = 3;
        *(int32_t*)(car + 0x978U) = 3;
        g_fun_prepare_extra = 0U;
        write_log_line("INFO FUN_PREPARE_EXTRA prepared extra id and three charges");
    }
    /* Prepared edge probe: move the active cluster along Y only, retaining
     * the original X-indexed object bucket and the original lifetime. */
    if (g_fun_prepare_cluster_edge && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 505U) {
        uint8_t* objects = (uint8_t*)coord + 0x3b70cU + 0x348U;
        for (uint32_t i = 0; i < 600U; ++i) {
            uint8_t* obj = objects + i * 32U;
            if (rd_i32(obj, 0x10U) >= 0 && *(const int16_t*)(obj + 0x0cU) == 4) {
                *(float*)(obj + 4U) = -0.34f;
                write_log_line("INFO FUN_PREPARE_CLUSTER_EDGE moved mine Y near world-41 boundary");
                break;
            }
        }
        g_fun_prepare_cluster_edge = 0U;
    }
    if (g_fun_prepare_swarmer && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 499U) {
        uint8_t* car = prepare_car_ptr(coord, g_fun_prepare_car);
        *(int32_t*)(car + 0x910U) = 5;
        *(int32_t*)(car + 0x91cU) = 1;
        *(int32_t*)(car + 0x920U) = -1;
        g_fun_prepare_swarmer = 0U;
        write_log_line("INFO FUN_PREPARE_SWARMER prepared front-1 id=5 count=1 interval=-1");
    }
    if (g_fun_prepare_missile && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 499U) {
        uint8_t* car = prepare_car_ptr(coord, g_fun_prepare_car);
        *(int32_t*)(car + 0x910U) = 3;
        *(int32_t*)(car + 0x91cU) = 1;
        *(int32_t*)(car + 0x920U) = -1;
        g_fun_prepare_missile = 0U;
        write_log_line("INFO FUN_PREPARE_MISSILE prepared front-1 id=3 count=1 interval=-1");
    }
    if (g_fun_prepare_disruptor && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 499U) {
        uint8_t* car = prepare_car_ptr(coord, g_fun_prepare_car);
        *(int32_t*)(car + 0x910U) = 8;
        *(int32_t*)(car + 0x91cU) = 1;
        *(int32_t*)(car + 0x920U) = -1;
        g_fun_prepare_disruptor = 0U;
        write_log_line("INFO FUN_PREPARE_DISRUPTOR prepared front-1 id=8 count=1 interval=-1");
    }
    if (g_fun_prepare_quantum && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 499U) {
        uint8_t* car = prepare_car_ptr(coord, g_fun_prepare_car);
        *(int32_t*)(car + 0x910U) = 7;
        *(int32_t*)(car + 0x91cU) = 1;
        *(int32_t*)(car + 0x920U) = -1;
        g_fun_prepare_quantum = 0U;
        write_log_line("INFO FUN_PREPARE_QUANTUM prepared front-1 id=7 count=1 interval=-1");
    }
    if (g_fun_prepare_homing && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 499U) {
        uint8_t* car = prepare_car_ptr(coord, g_fun_prepare_car);
        *(int32_t*)(car + 0x910U) = 1;
        *(int32_t*)(car + 0x91cU) = 1;
        *(int32_t*)(car + 0x920U) = -1;
        g_fun_prepare_homing = 0U;
        write_log_line("INFO FUN_PREPARE_HOMING prepared front-1 id=1 count=1 interval=-1");
    }

    /* MCR-13 prepared pose: place the car (position, yaw, forward XY, zero
     * planar velocity) and prepare front slot 1 before the original update.
     * The original trigger, FUN_00411390 and the projectile manager run
     * unchanged; a scripted front-1 press fires the prepared slot. */
    if (g_fun_pose_tick && g_fun_pose_valid && !g_fun_pose_applied && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == g_fun_pose_tick) {
        uint8_t* car = prepare_car_ptr(coord, g_fun_prepare_car);
        write_pose_um(car, g_fun_pose_um);
        if (g_fun_pose_weapon <= 8U) {
            *(int32_t*)(car + 0x910U) = (int32_t)g_fun_pose_weapon;
            *(int32_t*)(car + 0x91cU) = 1;
            *(int32_t*)(car + 0x920U) = -1;
        }
        g_fun_pose_applied = 1U;
        char msg[96];
        char* p = append_str(msg, "INFO FUN_PREPARE_POSE applied tick=");
        p = append_u32(p, g_fun_pose_tick);
        p = append_str(p, " weapon=");
        p = append_u32(p, g_fun_pose_weapon);
        *p = '\0';
        write_log_line(msg);
    }

    /* FUN_PREPARE_POSE_CAR<N> (parked targets): the same tick as FUN_PREPARE_POSE, one
     * flag per car, no weapon. A participant outside the race is refused, not written. */
    for (uint32_t n = 1U; n < FUN_POSE_CAR_MAX; ++n) {
        if (!g_fun_pose_car_valid[n] || g_fun_pose_car_applied[n] || !g_fun_pose_tick ||
            !g_in_race || !coord || rd_u32(cptr, OFF_COORD_TICK) != g_fun_pose_tick)
            continue;
        g_fun_pose_car_applied[n] = 1U;
        if (n >= rd_u32(cptr, OFF_COORD_PARTICIPANTS)) {
            write_log_line("ERROR FUN_PREPARE_POSE_CAR participant out of range");
            continue;
        }
        write_pose_um(prepare_car_ptr(coord, n), g_fun_pose_car_um[n]);
        char msg[96];
        char* p = append_str(msg, "INFO FUN_PREPARE_POSE_CAR applied car=");
        p = append_u32(p, n);
        p = append_str(p, " tick=");
        p = append_u32(p, g_fun_pose_tick);
        *p = '\0';
        write_log_line(msg);
    }

    /* Research-only mixed-impact fixture: retain the original's EMP record in
     * slot 1 (move it near P1), turn slot 0 into Plasma below the ground, and
     * let the original manager process both. No collision handler is replaced. */
    if (g_fun_mixed_impact_tick && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == g_fun_mixed_impact_tick) {
        uint8_t* mgr = (uint8_t*)coord + 0x2dd4cU;
        uint8_t* shot = mgr + 0x2f8U;
        if (rd_u32(mgr, 0x60b8U) == 1U && shot[40U] == 6U &&
            *(int16_t*)(shot + 46U) > 0) {
            memcpy(shot + 48U, shot, 48U);
            *(int32_t*)(shot + 48U + 36U) = -1;
            *(float*)(shot + 48U) = 4.9f;
            shot[40U] = 2U;
            *(float*)(shot + 8U) = -0.1f;
            *(uint32_t*)(mgr + 0x60b8U) = 2U;
            write_log_line("INFO FUN_PREPARE_MIXED_IMPACT prepared Plasma ground and EMP target records");
        } else {
            write_log_line("ERROR FUN_PREPARE_MIXED_IMPACT requires exactly one live EMP projectile");
        }
        g_fun_mixed_impact_tick = 0U;
    }

    /* Research-only simultaneous EMP sweep fixture. The game constructed slot 0;
     * clone its 48-byte record, shift Y by +/-0.2, clear cloned sound handles,
     * and set all three signed countdowns to zero. The original manager and
     * swap-and-recheck removal routine run unchanged. */
    if (g_fun_emp_sweep_tick && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == g_fun_emp_sweep_tick) {
        uint8_t* mgr = (uint8_t*)coord + 0x2dd4cU;
        uint8_t* shot = mgr + 0x2f8U;
        if (rd_u32(mgr, 0x60b8U) == 1U && shot[40U] == 6U &&
            *(int16_t*)(shot + 46U) > 0) {
            memcpy(shot + 48U, shot, 48U);
            memcpy(shot + 96U, shot, 48U);
            *(float*)(shot + 48U + 4U) += 0.2f;
            *(float*)(shot + 96U + 4U) -= 0.2f;
            *(int32_t*)(shot + 48U + 36U) = -1;
            *(int32_t*)(shot + 96U + 36U) = -1;
            *(int16_t*)(shot + 46U) = 0;
            *(int16_t*)(shot + 48U + 46U) = 0;
            *(int16_t*)(shot + 96U + 46U) = 0;
            *(uint32_t*)(mgr + 0x60b8U) = 3U;
            write_log_line("INFO FUN_PREPARE_EMP_SWEEP cloned one EMP and set three countdowns to zero");
        } else {
            write_log_line("ERROR FUN_PREPARE_EMP_SWEEP requires exactly one live EMP projectile");
        }
        g_fun_emp_sweep_tick = 0U;
    }

    /* MCR-13 car-1 preparation (research only, trace flag required). Out-of-range
     * participants are refused with an ERROR line instead of writing another car.
     * FUN_PREPARE_ACTIVE_ARMOR sets the purchased Active-armor state of one car at
     * tick 499: +0xb09 = 1 (special cell 2) and the protection byte +0xb8c = 1. The
     * front-round key writes one front round into slot 1 at FUN_PREPARE_FRONT_TICK. */
    if (g_fun_trace && g_in_race && coord && rd_u32(cptr, OFF_COORD_TICK) == 499U &&
        (g_fun_prepare_car != 0U || g_fun_prepare_armor_car != 0xFFFFFFFFU) &&
        g_fun_prepare_car >= rd_u32(cptr, OFF_COORD_PARTICIPANTS)) {
        write_log_line("ERROR FUN_PREPARE_CAR participant out of range");
    }
    if (g_fun_prepare_armor_car != 0xFFFFFFFFU && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 499U) {
        if (g_fun_prepare_armor_car < rd_u32(cptr, OFF_COORD_PARTICIPANTS)) {
            uint8_t* car = prepare_car_ptr(coord, g_fun_prepare_armor_car);
            car[0xb09U] = 1U;
            car[0xb8cU] = 1U;
            write_log_line("INFO FUN_PREPARE_ACTIVE_ARMOR set +0xb09=1 and protection +0xb8c=1 (prepared state)");
        } else {
            write_log_line("ERROR FUN_PREPARE_ACTIVE_ARMOR participant out of range");
        }
        g_fun_prepare_armor_car = 0xFFFFFFFFU;
    }
    if (g_fun_prepare_front_tick != 0U && g_fun_prepare_front_id <= 8U && g_fun_trace &&
        g_in_race && coord && rd_u32(cptr, OFF_COORD_TICK) == g_fun_prepare_front_tick) {
        if (g_fun_prepare_front_car < rd_u32(cptr, OFF_COORD_PARTICIPANTS)) {
            uint8_t* car = prepare_car_ptr(coord, g_fun_prepare_front_car);
            *(int32_t*)(car + 0x910U) = (int32_t)g_fun_prepare_front_id;
            *(int32_t*)(car + 0x91cU) = 1;
            *(int32_t*)(car + 0x920U) = -1;
            write_log_line("INFO FUN_PREPARE_FRONT prepared one front round in slot 1 (second round)");
        } else {
            write_log_line("ERROR FUN_PREPARE_FRONT participant out of range");
        }
        g_fun_prepare_front_tick = 0U;
    }

    /* Prepare a same-bucket Armor Up and purchased mine for P1. The original
     * allocator creates and links the new pickup; the original object pass
     * remains responsible for both contacts. */
    if (g_fun_prepare_armor_mine && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 510U) {
        uint8_t* owner = prepare_car_ptr(coord, 0U);
        *(double*)(owner + OFF_CAR_POS_X) += 0.6;
        write_log_line("INFO FUN_PREPARE_ARMOR_MINE moved P0 away at tick 510");
    }
    if (g_fun_prepare_armor_mine && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 519U && rd_u32(cptr, OFF_COORD_PARTICIPANTS) >= 2U) {
        *(int32_t*)(prepare_car_ptr(coord, 1U) + OFF_CAR_HEALTH) = 20;
        write_log_line("INFO FUN_PREPARE_ARMOR_MINE set P1 health=20 at tick 519");
    }
    if (g_fun_prepare_armor_mine && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 520U) {
        uint8_t* manager = (uint8_t*)coord + 0x3b70cU;
        uint8_t* mine = 0;
        for (uint32_t i = 0; i < 600U; ++i) {
            uint8_t* obj = manager + 0x348U + i * 32U;
            if (rd_i32(obj, 0x10U) >= 0 && *(const int16_t*)(obj + 0x0cU) == 0) {
                mine = obj;
                break;
            }
        }
        if (mine && rd_u32(cptr, OFF_COORD_PARTICIPANTS) >= 2U) {
            float position[3] = {rd_f32(mine, 0U), rd_f32(mine, 4U), rd_f32(mine, 8U)};
            uint8_t* target = prepare_car_ptr(coord, 1U);
            const fn_rear_allocate_t alloc = (fn_rear_allocate_t)(uintptr_t)0x0040F630U;
            *(double*)(target + OFF_CAR_POS_X) = position[0];
            *(double*)(target + OFF_CAR_POS_Y) = position[1];
            *(double*)(target + OFF_CAR_POS_Z) = position[2];
            if (alloc(manager, position, 9, 0, -1, 0))
                write_log_line("INFO FUN_PREPARE_ARMOR_MINE allocated repair at mine and positioned P1");
            else
                write_log_line("ERROR FUN_PREPARE_ARMOR_MINE repair allocation failed");
        } else {
            write_log_line("ERROR FUN_PREPARE_ARMOR_MINE needs a mine and P1");
        }
        g_fun_prepare_armor_mine = 0U;
    }

    /* Prepared same-tick projectile and non-owner mine contact. P0 buys and
     * deploys the mine and fires a prepared missile; at tick 520 only P1's
     * pose/protection and the existing projectile XYZ are prepared. Move P0
     * away first so the vehicle collision pass does not disturb the setup. */
    if (g_fun_prepare_projectile_mine && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 510U) {
        uint8_t* owner = prepare_car_ptr(coord, 0U);
        *(double*)(owner + OFF_CAR_POS_X) += 0.6;
        write_log_line("INFO FUN_PREPARE_PROJECTILE_MINE moved P0 away at tick 510");
    }
    if (g_fun_prepare_projectile_mine && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 520U) {
        uint8_t* manager = (uint8_t*)coord + 0x3b70cU;
        uint8_t* projectile_manager = (uint8_t*)coord + 0x2dd4cU;
        uint8_t* mine = 0;
        for (uint32_t i = 0; i < 600U; ++i) {
            uint8_t* obj = manager + 0x348U + i * 32U;
            if (rd_i32(obj, 0x10U) >= 0 && *(const int16_t*)(obj + 0x0cU) == 0) {
                mine = obj;
                break;
            }
        }
        if (mine && rd_u32(cptr, OFF_COORD_PARTICIPANTS) >= 2U &&
            rd_u32(projectile_manager, 0x60b8U) >= 1U) {
            uint8_t* target = prepare_car_ptr(coord, 1U);
            uint8_t* shot = projectile_manager + 0x2f8U;
            *(double*)(target + OFF_CAR_POS_X) = (double)rd_f32(mine, 0U);
            *(double*)(target + OFF_CAR_POS_Y) = (double)rd_f32(mine, 4U);
            *(double*)(target + OFF_CAR_POS_Z) = (double)rd_f32(mine, 8U);
            target[0xb09U] = 1U;
            target[0xb8cU] = 1U;
            *(float*)(shot + 0U) = rd_f32(mine, 0U) - 0.03f;
            *(float*)(shot + 4U) = rd_f32(mine, 4U) - 0.06f;
            *(float*)(shot + 8U) = rd_f32(mine, 8U) + 0.04f;
            write_log_line("INFO FUN_PREPARE_PROJECTILE_MINE prepared P1 protection, pose and missile XYZ at mine");
        } else {
            write_log_line("ERROR FUN_PREPARE_PROJECTILE_MINE needs a mine, missile and P1");
        }
        g_fun_prepare_projectile_mine = 0U;
    }

    /* Research-only: separate and return the owner to the selected rear
     * object's position without touching the object state. */
    if (g_fun_prepare_rear_contact && g_fun_trace && g_in_race && coord &&
        (rd_u32(cptr, OFF_COORD_TICK) == 525U || rd_u32(cptr, OFF_COORD_TICK) == 540U)) {
        uint8_t* car = (uint8_t*)coord + OFF_COORD_CAR0;
        const uint8_t* objects = cptr + 0x3b70cU + 0x348U;
        for (uint32_t i = 0; i < 600U; ++i) {
            const uint8_t* obj = objects + i * 32U;
            if (rd_i32(obj, 0x10U) >= 0 && g_fun_rear_trace >= 1U &&
                *(const int16_t*)(obj + 0x0cU) == (int16_t)(g_fun_rear_trace - 1U)) {
                *(double*)(car + OFF_CAR_POS_X) = (double)rd_f32(obj, 0U) +
                    (rd_u32(cptr, OFF_COORD_TICK) == 525U ?
                        (g_fun_rear_order_near_separate ? 0.14 : 0.20) : 0.0);
                *(double*)(car + OFF_CAR_POS_Y) = (double)rd_f32(obj, 4U);
                *(double*)(car + OFF_CAR_POS_Z) = (double)rd_f32(obj, 8U);
                write_log_line(rd_u32(cptr, OFF_COORD_TICK) == 525U
                    ? "INFO FUN_PREPARE_REAR_CONTACT moved owner away"
                    : "INFO FUN_PREPARE_REAR_CONTACT returned owner to mine");
                break;
            }
        }
    }

    /* Prepare a self-attributed destroyed car; the original coordinator
     * decides whether to update score and the results matrix. */
    if ((g_fun_prepare_self_destruction == 1U || g_fun_prepare_self_destruction == 3U ||
         g_fun_prepare_self_destruction == 5U) &&
        g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == (g_fun_prepare_self_destruction == 5U ? 100U : 400U) &&
        rd_u32(cptr, 0x4143cU) == 0U) {
        uint8_t* car = (uint8_t*)coord + OFF_COORD_CAR0;
        const int cleanup_probe = g_fun_prepare_self_destruction == 3U;
        const int countdown_probe = g_fun_prepare_self_destruction == 5U;
        *(int32_t*)(car + OFF_CAR_HEALTH) = -1;
        *(int32_t*)(car + 0xa0cU) = 0;
        if (cleanup_probe) {
            *(uint32_t*)(car + 0xa1cU) = 1U;
            *(uint32_t*)(car + 0xa20U) = 360U;
            car[0xb8cU] = 1U;
        }
        g_fun_prepare_self_destruction = cleanup_probe ? 4U : 2U;
        write_log_line(cleanup_probe
            ? "INFO FUN_PREPARE_SELF_DESTRUCTION mode 3 prepared health=-1 source=0 mask=1 counter=360 protection=1"
            : countdown_probe
                ? "INFO FUN_PREPARE_SELF_DESTRUCTION mode 5 prepared health=-1 source=0 before green"
                : "INFO FUN_PREPARE_SELF_DESTRUCTION prepared health and source");
    }

    /* Research-only: prepare a near-limit score (mode 1), or the limit
     * itself for frontend-route observation (mode 2). Finish state is not set. */
    if (g_fun_prepare_limit_pickup && g_fun_prepare_pickup && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 499U) {
        const uint32_t limit = rd_u32(cptr, 0x41438U);
        if (limit > 0U && limit < 100000U) {
            const uint32_t prepared_mode = g_fun_prepare_limit_pickup;
            *(uint32_t*)((uint8_t*)coord + OFF_COORD_CAR0 + 0xaf4U) =
                prepared_mode == 2U ? limit : limit - 1U;
            g_fun_finish_trace = 1U;
            g_fun_prepare_limit_pickup = 0U;
            write_log_line(prepared_mode == 2U
                ? "INFO FUN_PREPARE_LIMIT_PICKUP source score set to limit"
                : "INFO FUN_PREPARE_LIMIT_PICKUP source score one below limit");
        }
    }

    /* Research-only: move a car into active shots. Mode 3 additionally
     * prepares the second participant with 30 health. Mode 7 prepares the
     * shooter's health and score for a bounded Deathmatch penalty probe;
     * neither mode changes shot fields or the penalty latch. */
    if (g_fun_prepare_projectile_hit && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 520U) {
        const uint8_t* mgr = cptr + 0x2dd4cU;
        if (rd_u32(mgr, 0x60b8U) >=
            ((g_fun_prepare_projectile_hit == 4U || g_fun_prepare_projectile_hit == 6U) ? 1U : 2U)) {
            const uint8_t* shot = mgr + 0x2f8U;
            uint8_t* car = (uint8_t*)coord + OFF_COORD_CAR0;
            if (g_fun_prepare_projectile_hit == 7U) {
                if (rd_u32(cptr, 0x4143cU) != 0U || rd_u32(cptr, 0x41438U) <= 1U) {
                    write_log_line("ERROR FUN_PREPARE_PROJECTILE_HIT mode 7 requires Deathmatch score limit above 1");
                    g_fun_prepare_projectile_hit = 0U;
                } else {
                    *(int32_t*)(car + OFF_CAR_HEALTH) = 30;
                    *(int32_t*)(car + 0xaf4U) = 1;
                    g_fun_finish_trace = 1U;
                    g_fun_penalty_trace = 1U;
                    write_log_line("INFO FUN_PREPARE_PROJECTILE_HIT mode 7 prepared self health 30 and score 1");
                }
            }
            if (g_fun_prepare_projectile_hit == 3U || g_fun_prepare_projectile_hit == 5U) {
                if (rd_u32(cptr, OFF_COORD_PARTICIPANTS) < 2U) {
                    write_log_line("ERROR FUN_PREPARE_PROJECTILE_HIT requires two participants");
                    g_fun_prepare_projectile_hit = 0U;
                } else {
                    if (g_fun_prepare_projectile_hit == 5U) {
                        const uint32_t limit = rd_u32(cptr, 0x41438U);
                        if (limit > 0U && limit < 100000U) {
                            *(uint32_t*)((uint8_t*)coord + OFF_COORD_CAR0 + 0xaf4U) = limit - 1U;
                            g_fun_finish_trace = 1U;
                            write_log_line("INFO FUN_PREPARE_PROJECTILE_HIT prepared source score one below limit");
                        }
                    }
                    car += 0xbb8U;
                    *(int32_t*)(car + OFF_CAR_HEALTH) = 30;
                    *(double*)(car + OFF_CAR_POS_Z) = (double)rd_f32(shot, 8U) - 0.04;
                    g_fun_duel_trace = 1U;
                    write_log_line("INFO FUN_PREPARE_PROJECTILE_HIT prepared participant 1 health and XYZ");
                }
            }
            if (g_fun_prepare_projectile_hit != 0U) {
                *(double*)(car + OFF_CAR_POS_X) = (double)rd_f32(shot, 0U) +
                    ((g_fun_prepare_projectile_hit == 4U || g_fun_prepare_projectile_hit == 6U) ? 0.0 : 0.03);
                *(double*)(car + OFF_CAR_POS_Y) = (double)rd_f32(shot, 4U) + 0.06;
            }
            if (g_fun_prepare_projectile_hit == 2U || g_fun_prepare_projectile_hit == 6U) {
                car[0xb8cU] = 1U;
                g_fun_shield_trace = 1U;
                write_log_line("INFO FUN_PREPARE_PROJECTILE_HIT enabled synthetic shield");
            }
            g_fun_prepare_projectile_hit = 0U;
            if (g_fun_duel_trace)
                write_log_line("INFO FUN_PREPARE_PROJECTILE_HIT moved participant 1 into participant 0 projectile path");
            else
                write_log_line("INFO FUN_PREPARE_PROJECTILE_HIT injected car XY into own projectile path");
        }
    }

    /* Research-only prepared state (MCR-13): set the Ram-Booster source byte
     * (+0xb08) of one participant once, at the first update at or after
     * FUN_PREPARE_RAM_TICK. FUN_0040d9b0 reads it only as the other car's source
     * flag; no other field is written. */
    if (g_fun_prepare_ram_booster != 0xFFFFFFFFU && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) >= g_fun_prepare_ram_tick) {
        if (g_fun_prepare_ram_booster < rd_u32(cptr, OFF_COORD_PARTICIPANTS)) {
            uint8_t* car = (uint8_t*)coord + OFF_COORD_CAR0 +
                (size_t)g_fun_prepare_ram_booster * COLLISION_CAR_STRIDE;
            car[0xb08U] = 1U;
            write_log_line("INFO FUN_PREPARE_RAM_BOOSTER set source flag +0xb08 (prepared state)");
        } else {
            write_log_line("ERROR FUN_PREPARE_RAM_BOOSTER participant out of range");
        }
        g_fun_prepare_ram_booster = 0xFFFFFFFFU;
    }

    /* Prepared owner return after the first fragment's immunity has elapsed.
     * This changes only the car position; all fragment state is original. */
    if (g_fun_prepare_cluster_hit && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 660U) {
        const uint8_t* mgr = cptr + 0x2dd4cU;
        const uint8_t* shot = mgr + 0x2f8U;
        if (rd_u32(mgr, 0x60b8U) >= 1U && shot[40U] == 9U && shot[42U] == 0U) {
            uint8_t* car = (uint8_t*)coord + OFF_COORD_CAR0;
            *(double*)(car + OFF_CAR_POS_X) = (double)rd_f32(shot, 0U) + 0.06;
            *(double*)(car + OFF_CAR_POS_Y) = (double)rd_f32(shot, 4U);
            write_log_line("INFO FUN_PREPARE_CLUSTER_HIT moved owner ahead of first fragment");
        } else {
            write_log_line("ERROR FUN_PREPARE_CLUSTER_HIT fragment unavailable or immune");
        }
        g_fun_prepare_cluster_hit = 0U;
    }

    /* Opt-in starting score to distinguish a penalty from the zero floor.
     * Leave damage, attribution, the latch and the object pool untouched. */
    if (g_fun_prepare_deathmatch_point && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 490U) {
        if (rd_u32(cptr, 0x4143cU) == 0U && rd_u32(cptr, 0x41438U) > 1U) {
            *(int32_t*)((uint8_t*)coord + OFF_COORD_CAR0 + 0xaf4U) = 1;
            g_fun_penalty_trace = 2U;
            write_log_line("INFO FUN_PREPARE_DEATHMATCH_POINT prepared score=1 at tick 490");
        } else {
            write_log_line("ERROR FUN_PREPARE_DEATHMATCH_POINT requires Deathmatch limit above 1");
        }
        g_fun_prepare_deathmatch_point = 0U;
    }
    /* Research-only low-health preparation before a pickup or damage. */
    if (g_fun_prepare_armor_low_health && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 490U) {
        uint8_t* car = (uint8_t*)coord + OFF_COORD_CAR0;
        *(int32_t*)(car + OFF_CAR_HEALTH) = 20;
        g_fun_prepare_armor_low_health = 0U;
        write_log_line("INFO FUN_PREPARE_ARMOR_LOW_HEALTH prepared health=20 at tick 490");
    }
    /* A selected participant's low health is visible before a prepared repair. */
    if (g_fun_prepare_refill == 4U && g_fun_prepare_refill_car != 0U && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 490U &&
        g_fun_prepare_refill_car < rd_u32(cptr, OFF_COORD_PARTICIPANTS)) {
        uint8_t* car = (uint8_t*)coord + OFF_COORD_CAR0 +
            (size_t)g_fun_prepare_refill_car * COLLISION_CAR_STRIDE;
        *(int32_t*)(car + OFF_CAR_HEALTH) = 20;
        write_log_line("INFO FUN_PREPARE_REFILL selected participant health=20 at tick 490");
    }
    /* Synthetic slot values expose a refill without inventing a purchase. */
    if (g_fun_prepare_refill == 2U && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 499U) {
        if (g_fun_prepare_refill_car >= rd_u32(cptr, OFF_COORD_PARTICIPANTS)) {
            write_log_line("ERROR FUN_PREPARE_REFILL_CAR participant out of range");
            g_fun_prepare_refill = 0U;
        } else {
            uint8_t* car = (uint8_t*)coord + OFF_COORD_CAR0 +
                (size_t)g_fun_prepare_refill_car * COLLISION_CAR_STRIDE;
            *(uint32_t*)(car + 0x914U) = 3U;
            *(uint32_t*)(car + 0x918U) = 4U;
            *(uint32_t*)(car + 0x91cU) = 0U;
            write_log_line("INFO FUN_PREPARE_REFILL synthetic slot capacity 3*4, count 0");
        }
    }
    /* Research-only: place car at a live definition-10 object. */
    if (g_fun_prepare_refill && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) >= (g_fun_prepare_refill == 3U ? 650U : 500U)) {
        uint8_t* manager = (uint8_t*)coord + 0x3b70cU;
        if (g_fun_prepare_refill_car >= rd_u32(cptr, OFF_COORD_PARTICIPANTS)) {
            write_log_line("ERROR FUN_PREPARE_REFILL_CAR participant out of range");
            g_fun_prepare_refill = 0U;
        }
        for (uint32_t i = 0; g_fun_prepare_refill && i < 600U; ++i) {
            const uint8_t* obj = manager + 0x348U + i * 0x20U;
            const int16_t wanted = g_fun_prepare_refill == 4U ? 9 : 10;
            if (rd_i32(obj, 0x10U) >= 0 && *(const int16_t*)(obj + 0x0cU) == wanted) {
                uint8_t* car = (uint8_t*)coord + OFF_COORD_CAR0 +
                    (size_t)g_fun_prepare_refill_car * COLLISION_CAR_STRIDE;
                if (g_fun_prepare_refill == 4U)
                    *(int32_t*)(car + OFF_CAR_HEALTH) = 20;
                *(double*)(car + OFF_CAR_POS_X) = (double)rd_f32(obj, 0U);
                *(double*)(car + OFF_CAR_POS_Y) = (double)rd_f32(obj, 4U);
                *(double*)(car + OFF_CAR_POS_Z) = (double)rd_f32(obj, 8U);
                write_log_line(g_fun_prepare_refill == 4U
                    ? "INFO FUN_PREPARE_REFILL prepared damage and repair pickup contact"
                    : "INFO FUN_PREPARE_REFILL injected car XYZ before race step");
                g_fun_prepare_refill = 0U;
                break;
            }
        }
    }
    /* Optional research-only approach step, one update before the prepared
     * pickup. It parks car 0 2.0 units in -Y from the objective: toward a
     * world-41 kind-2 capture line but still on the objective's side, so the
     * later pickup-to-objective sweep does not cross it. A +2.5 Y offset was
     * tried first and destroyed the car off-track (health -1). No carrier is
     * set here. */
    if (g_fun_prepare_pickup && g_fun_prepare_pickup_approach && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) + 1U == g_fun_prepare_pickup_tick &&
        (rd_u32(cptr, 0x4143cU) == 1U || rd_u32(cptr, 0x4143cU) == 2U) &&
        rd_i32(cptr, 0x41440U) == -1) {
        uint8_t* car = (uint8_t*)coord + OFF_COORD_CAR0;
        *(double*)(car + OFF_CAR_POS_X) = (double)rd_f32(cptr, 0x41444U);
        *(double*)(car + OFF_CAR_POS_Y) = (double)rd_f32(cptr, 0x41448U) - 2.0;
        *(double*)(car + OFF_CAR_POS_Z) = (double)rd_f32(cptr, 0x4144cU);
        g_fun_prepare_pickup_approach = 0U;
        write_log_line("INFO FUN_PREPARE_PICKUP_APPROACH parked car 2.0 toward capture side before pickup tick");
    }
    /* Explicit research-only state preparation, once after the countdown.
     * It changes only car XYZ, leaving original contact and scoring in charge. */
    if (g_fun_prepare_pickup && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) >= g_fun_prepare_pickup_tick &&
        rd_u32(cptr, 0x4143cU) >= 1U && rd_u32(cptr, 0x4143cU) <= 2U &&
        rd_i32(cptr, 0x41440U) == -1) {
        uint8_t* car = (uint8_t*)coord + OFF_COORD_CAR0;
        *(double*)(car + OFF_CAR_POS_X) = (double)rd_f32(cptr, 0x41444U);
        *(double*)(car + OFF_CAR_POS_Y) = (double)rd_f32(cptr, 0x41448U);
        *(double*)(car + OFF_CAR_POS_Z) = (double)rd_f32(cptr, 0x4144cU);
        if (g_fun_prepare_fatal_flag_contact) {
            *(int32_t*)(car + OFF_CAR_HEALTH) = -1;
            *(int32_t*)(car + 0xa0cU) = 0;
            g_fun_prepare_fatal_flag_contact = 0U;
            g_fun_lifecycle_trace = 1U;
            write_log_line("INFO FUN_PREPARE_FATAL_FLAG_CONTACT prepared health=-1 and source=0 alongside flag contact");
        }
        g_fun_prepare_pickup = 0U;
        write_log_line("INFO FUN_PREPARE_PICKUP injected car XYZ before race step");
    }
    /* Research-only time-limit probe. Keep the configured duration from the
     * menu and prepare only remaining time immediately before one real update.
     * The original countdown, finish guard and result path remain in control. */
    if (g_fun_prepare_time_expiry == 1U && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) == 499U) {
        const uint32_t variant = rd_u32(cptr, 0x4143cU);
        const uint32_t configured = rd_u32(cptr, 0x414b8U);
        if ((variant == 1U || variant == 2U) && configured != 0U) {
            *(int32_t*)((uint8_t*)coord + 0x414bcU) = 0;
            g_fun_prepare_time_expiry = 0U;
            g_fun_finish_trace = 1U;
            write_log_line("INFO FUN_PREPARE_TIME_EXPIRY set remaining time to zero before tick 499 update");
        } else {
            g_fun_prepare_time_expiry = 0U;
            write_log_line("ERROR FUN_PREPARE_TIME_EXPIRY requires a flag mode and nonzero configured minutes");
        }
    }

    /* Research-only Keep carrier-loss probe. The caller may prepare the initial
     * pickup (FUN_PREPARE_PICKUP) or drive it naturally. This hook supplies
     * only fatal health after the original mode has carrier 0 and score >= 2,
     * so the original destruction/object/coordinator path runs. */
    if (g_fun_prepare_keep_carrier_destruction == 1U && g_fun_trace &&
        g_in_race && coord && rd_u32(cptr, 0x4143cU) == 2U &&
        rd_u32(cptr, 0x41440U) == 0U &&
        rd_u32(cptr + OFF_COORD_CAR0, 0xaf4U) >= 2U) {
        uint8_t* car = (uint8_t*)coord + OFF_COORD_CAR0;
        *(int32_t*)(car + OFF_CAR_HEALTH) = -1;
        g_fun_prepare_keep_carrier_destruction = 0U;
        write_log_line("INFO FUN_PREPARE_KEEP_CARRIER_DESTRUCTION prepared carrier health after score 2");
    }
    fn_coord_bool_t real_fn = (fn_coord_bool_t)(uintptr_t)TARGET_LOOP_STEP;
    oracle_phase = 2U;
    char ok = real_fn(coord);
    oracle_checkpoint(cptr, 2U);
#ifdef MCR_QA_CIRCUIT_LEDGER
    observe_circuit_tick(cptr, active_mask);
#endif
    oracle_phase = 3U;

    /* Research-only Keep probe. Let the original contact path award its
     * pickup point and arm the 240 counter, then prepare only the score
     * baseline before the following original updates exercise periodic
     * scoring. This is not evidence that the prepared score was earned. */
    if (g_fun_prepare_keep_score >= 2U && g_fun_prepare_keep_score < 100000U &&
        g_fun_trace && g_in_race && coord && rd_u32(cptr, 0x4143cU) == 2U &&
        rd_u32(cptr, 0x41440U) == 0U && rd_u32(cptr, 0x41458U) == 239U &&
        rd_u32(cptr + OFF_COORD_CAR0, 0xaf4U) == 1U) {
        *(uint32_t*)((uint8_t*)coord + OFF_COORD_CAR0 + 0xaf4U) =
            g_fun_prepare_keep_score;
        g_fun_prepare_keep_score = 0U;
        write_log_line("INFO FUN_PREPARE_KEEP_SCORE original pickup state score=1 counter=239; replaced score baseline");
    }

    /* Bounded post-update mode/object/carrier rows for prepared lifecycle
     * probes. Field meanings and raw objective float words are documented in
     * QA-HARNESS.md; this trace does not modify game state. */
    if (g_fun_lifecycle_trace && g_in_race && coord) {
        static HANDLE lifecycle_file = INVALID_HANDLE_VALUE;
        static uint32_t lifecycle_rows = 0U;
        if (lifecycle_rows < MAX_FUN_TRACE_ROWS) {
            if (lifecycle_file == INVALID_HANDLE_VALUE)
                lifecycle_file = CreateFileA(QA_IO_DIR "\\fun_lifecycle.bin", GENERIC_WRITE,
                                             FILE_SHARE_READ, 0, CREATE_ALWAYS,
                                             FILE_ATTRIBUTE_NORMAL, 0);
            if (lifecycle_file != INVALID_HANDLE_VALUE) {
                const uint8_t* car = cptr + OFF_COORD_CAR0;
                const uint32_t row[] = {
                    rd_u32(cptr, OFF_COORD_TICK), rd_u32(cptr, 0x4143cU),
                    rd_u32(cptr, OFF_COORD_COUNTDOWN), rd_u32(cptr, OFF_COORD_COURSE_ID),
                    rd_u32(cptr, OFF_COORD_PARTICIPANTS), rd_u32(cptr, 0x41438U),
                    rd_u32(cptr, 0x414b8U), rd_u32(cptr, 0x414bcU),
                    rd_u32(cptr, 0x41440U), rd_u32(cptr, 0x41444U),
                    rd_u32(cptr, 0x41448U), rd_u32(cptr, 0x4144cU),
                    rd_u32(cptr, 0x41458U), rd_u32(car, 0xaf4U),
                    rd_u32(car, OFF_CAR_HEALTH), rd_u32(car, 0x795U),
                    cptr[0x3b708U], rd_u32(cptr, 0x41014U),
                    rd_u32(cptr, 0x40fecU)
                };
                DWORD written = 0;
                if (WriteFile(lifecycle_file, row, sizeof(row), &written, 0) &&
                    written == sizeof(row)) ++lifecycle_rows;
                else g_fun_lifecycle_trace = 0U;
            }
        }
    }

    if (g_fun_prepare_self_destruction == 2U && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) <= 800U) {
        static HANDLE self_file = INVALID_HANDLE_VALUE;
        if (self_file == INVALID_HANDLE_VALUE)
            self_file = CreateFileA(QA_IO_DIR "\\fun_self_matrix.bin", GENERIC_WRITE,
                                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (self_file != INVALID_HANDLE_VALUE) {
            const uint8_t* car = cptr + OFF_COORD_CAR0;
            const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK), rd_u32(car, OFF_CAR_HEALTH),
                rd_u32(car, 0xa0cU), rd_u32(car, 0xb38U), rd_u32(car, 0xac4U),
                rd_u32(car, 0xac8U), car[0xad3U], car[0x795U], rd_u32(car, 0xaf4U)};
            DWORD written = 0;
            WriteFile(self_file, row, sizeof(row), &written, 0);
        }
    }

    if (g_fun_prepare_self_destruction == 4U && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) <= 525U) {
        static HANDLE cleanup_file = INVALID_HANDLE_VALUE;
        if (cleanup_file == INVALID_HANDLE_VALUE)
            cleanup_file = CreateFileA(QA_IO_DIR "\\fun_destruction_cleanup.bin", GENERIC_WRITE,
                                       FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (cleanup_file != INVALID_HANDLE_VALUE) {
            const uint8_t* car = cptr + OFF_COORD_CAR0;
            const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK), rd_u32(car, OFF_CAR_HEALTH),
                car[0x795U], rd_u32(car, 0xa1cU), rd_u32(car, 0xa20U), car[0xb8cU]};
            DWORD written = 0;
            WriteFile(cleanup_file, row, sizeof(row), &written, 0);
        }
    }

    if (g_fun_finish_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) >= 499U &&
        rd_u32(cptr, OFF_COORD_TICK) < MAX_FUN_TRACE_ROWS) {
        static HANDLE finish_file = INVALID_HANDLE_VALUE;
        if (finish_file == INVALID_HANDLE_VALUE)
            finish_file = CreateFileA(QA_IO_DIR "\\fun_finish_trace.bin", GENERIC_WRITE,
                                      FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (finish_file != INVALID_HANDLE_VALUE) {
            const uint8_t* source = cptr + OFF_COORD_CAR0;
            const uint8_t* target = source + 0xbb8U;
            const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK), rd_u32(cptr, 0x41058U),
                rd_u32(cptr, 0x41014U), rd_u32(cptr, 0x41438U), rd_u32(cptr, 0x414bcU),
                rd_u32(source, 0xaf4U), target[0x795U]};
            DWORD written = 0;
            WriteFile(finish_file, row, sizeof(row), &written, 0);
        }
    }

    /* Target state after each race step; bounded for the prepared Laser case. */
    if (g_fun_car_effect_state && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_PARTICIPANTS) >= 2U &&
        rd_u32(cptr, OFF_COORD_TICK) >= 510U && rd_u32(cptr, OFF_COORD_TICK) <= 630U) {
        static HANDLE file = INVALID_HANDLE_VALUE;
        if (file == INVALID_HANDLE_VALUE)
            file = CreateFileA(QA_IO_DIR "\\fun_car_effect_step_state.bin", GENERIC_WRITE,
                               FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (file != INVALID_HANDLE_VALUE) {
            const uint32_t tick = rd_u32(cptr, OFF_COORD_TICK); DWORD written = 0U;
            WriteFile(file, &tick, sizeof(tick), &written, 0);
            WriteFile(file, cptr + OFF_COORD_CAR0 + 0xbb8U, 0xbb8U, &written, 0);
        }
    }

    /* Opt-in, read-only two-player state for natural combat exploration.
     * Every row is one tick and participant, with double fields as raw words.
     * Do not infer a hit merely from proximity or this pose trace. */
    if (g_fun_duel_pose_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_PARTICIPANTS) >= 2U &&
        rd_u32(cptr, OFF_COORD_TICK) <= 4000U) {
        static HANDLE pose_file = INVALID_HANDLE_VALUE;
        if (pose_file == INVALID_HANDLE_VALUE)
            pose_file = CreateFileA(QA_IO_DIR "\\fun_duel_pose.bin", GENERIC_WRITE,
                                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (pose_file != INVALID_HANDLE_VALUE) {
            for (uint32_t i = 0U; i < trace_participants(cptr); ++i) {
                const uint8_t* car = cptr + OFF_COORD_CAR0 + i * 0xbb8U;
                const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK), i,
                    rd_u32(car, OFF_CAR_POS_X), rd_u32(car, OFF_CAR_POS_X + 4U),
                    rd_u32(car, OFF_CAR_POS_Y), rd_u32(car, OFF_CAR_POS_Y + 4U),
                    rd_u32(car, OFF_CAR_POS_Z), rd_u32(car, OFF_CAR_POS_Z + 4U),
                    rd_u32(car, OFF_CAR_FWD_X), rd_u32(car, OFF_CAR_FWD_X + 4U),
                    rd_u32(car, OFF_CAR_FWD_Y), rd_u32(car, OFF_CAR_FWD_Y + 4U),
                    rd_u32(car, OFF_CAR_HEALTH), rd_u32(car, 0xaf4U),
                    rd_u32(car, 0xa0cU), car[0x795U]};
                DWORD written = 0;
                WriteFile(pose_file, row, sizeof(row), &written, 0);
            }
        }
    }

    /* Opt-in two-participant EMP, health, damage-source, glue and velocity rows
     * (MCR-13 duel probe). One row per tick and participant, read after the step:
     * tick, who, health, score, cause, EMP mask, six EMP counters (+0xa20..+0xa34),
     * glue flag (+0x7a6), alive (+0x795), planar velocity and position as raw doubles.
     * The shim changes no game state. */
    if (g_fun_duel_emp_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_PARTICIPANTS) >= 1U &&
        rd_u32(cptr, OFF_COORD_TICK) >= 480U && rd_u32(cptr, OFF_COORD_TICK) <= 4000U) {
        static HANDLE duel_emp_file = INVALID_HANDLE_VALUE;
        if (duel_emp_file == INVALID_HANDLE_VALUE)
            duel_emp_file = CreateFileA(QA_IO_DIR "\\fun_duel_emp.bin", GENERIC_WRITE,
                                        FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (duel_emp_file != INVALID_HANDLE_VALUE) {
            for (uint32_t i = 0U; i < trace_participants(cptr); ++i) {
                const uint8_t* car = cptr + OFF_COORD_CAR0 + i * 0xbb8U;
                const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK), i,
                    rd_u32(car, OFF_CAR_HEALTH), rd_u32(car, 0xaf4U), rd_u32(car, 0xa0cU),
                    rd_u32(car, 0xa1cU), rd_u32(car, 0xa20U), rd_u32(car, 0xa24U),
                    rd_u32(car, 0xa28U), rd_u32(car, 0xa2cU), rd_u32(car, 0xa30U),
                    rd_u32(car, 0xa34U), car[0x7a6U], car[0x795U]};
                const double vals[] = {rd_f64(car, OFF_CAR_PLANAR_VX), rd_f64(car, OFF_CAR_PLANAR_VY),
                    rd_f64(car, OFF_CAR_POS_X), rd_f64(car, OFF_CAR_POS_Y)};
                DWORD written = 0;
                WriteFile(duel_emp_file, row, sizeof(row), &written, 0);
                WriteFile(duel_emp_file, vals, sizeof(vals), &written, 0);
            }
            /* Oil recovery (+0x878) and the previous glue byte (+0x7a7) for each
             * participant, so the oil timer of a non-owner is observed as well.
             * Four u32 rows: tick, who, recovery, glue previous. Read-only. */
            static HANDLE duel_rec_file = INVALID_HANDLE_VALUE;
            if (duel_rec_file == INVALID_HANDLE_VALUE)
                duel_rec_file = CreateFileA(QA_IO_DIR "\\fun_duel_recovery.bin", GENERIC_WRITE,
                                            FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (duel_rec_file != INVALID_HANDLE_VALUE) {
                for (uint32_t i = 0U; i < trace_participants(cptr); ++i) {
                    const uint8_t* car = cptr + OFF_COORD_CAR0 + i * 0xbb8U;
                    const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK), i,
                                            rd_u32(car, 0x878U), car[0x7a7U]};
                    DWORD written = 0;
                    WriteFile(duel_rec_file, row, sizeof(row), &written, 0);
                }
            }
        }
    }

    /* FUN_DUEL_SPECIAL_TRACE (read-only): one row per tick and participant of the
     * owner-hit state: tick, who, health, score (+0xaf4), last damage source
     * (+0xa0c), Ram-Booster (+0xb08), Active armor (+0xb09), protection (+0xb8c) and the
     * recent-damage window (+0xb0c). Nine u32 per row. */
    if (g_fun_duel_special_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_PARTICIPANTS) >= 1U &&
        rd_u32(cptr, OFF_COORD_TICK) >= 480U && rd_u32(cptr, OFF_COORD_TICK) <= 4000U) {
        static HANDLE duel_special_file = INVALID_HANDLE_VALUE;
        if (duel_special_file == INVALID_HANDLE_VALUE)
            duel_special_file = CreateFileA(QA_IO_DIR "\\fun_duel_special.bin", GENERIC_WRITE,
                                            FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (duel_special_file != INVALID_HANDLE_VALUE) {
            for (uint32_t i = 0U; i < trace_participants(cptr); ++i) {
                const uint8_t* car = cptr + OFF_COORD_CAR0 + i * COLLISION_CAR_STRIDE;
                const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK), i,
                    rd_u32(car, OFF_CAR_HEALTH), rd_u32(car, 0xaf4U), rd_u32(car, 0xa0cU),
                    car[0xb08U], car[0xb09U], car[0xb8cU], rd_u32(car, 0xb0cU)};
                DWORD written = 0;
                WriteFile(duel_special_file, row, sizeof(row), &written, 0);
            }
        }
    }

    if (g_fun_duel_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) >= 520U && rd_u32(cptr, OFF_COORD_TICK) <= 800U) {
        static HANDLE duel_file = INVALID_HANDLE_VALUE;
        if (duel_file == INVALID_HANDLE_VALUE)
            duel_file = CreateFileA(QA_IO_DIR "\\fun_duel.bin", GENERIC_WRITE,
                                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (duel_file != INVALID_HANDLE_VALUE) {
            const uint8_t* source = cptr + OFF_COORD_CAR0;
            const uint8_t* target = source + 0xbb8U;
            const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK),
                rd_u32(source, 0xaf4U), rd_u32(source, OFF_CAR_HEALTH),
                rd_u32(target, 0xaf4U), rd_u32(target, OFF_CAR_HEALTH),
                rd_u32(target, 0xa0cU), target[0x795U], rd_u32(cptr, OFF_COORD_PARTICIPANTS)};
            DWORD written = 0;
            WriteFile(duel_file, row, sizeof(row), &written, 0);
        }
    }

    /* Read-only post-step state for the prepared Deathmatch penalty probe. */
    if (g_fun_penalty_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) >= (g_fun_penalty_trace == 2U ? 490U : 519U) &&
        rd_u32(cptr, OFF_COORD_TICK) <= (g_fun_penalty_trace == 2U ? 900U : 525U)) {
        static HANDLE penalty_file = INVALID_HANDLE_VALUE;
        if (penalty_file == INVALID_HANDLE_VALUE)
            penalty_file = CreateFileA(QA_IO_DIR "\\fun_penalty.bin", GENERIC_WRITE,
                                       FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (penalty_file != INVALID_HANDLE_VALUE) {
            const uint8_t* car = cptr + OFF_COORD_CAR0;
            const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK), rd_u32(car, OFF_CAR_HEALTH),
                rd_u32(car, 0xaf4U), rd_u32(car, 0xa0cU), car[0x9ecU], car[0x795U]};
            DWORD written = 0;
            WriteFile(penalty_file, row, sizeof(row), &written, 0);
        }
    }
    /* Read-only post-step EMP state. Record raw IEEE words so later analysis
     * preserves sampled selection fields and the control/counter sequence. */
    if (g_fun_emp_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) >= 510U &&
        rd_u32(cptr, OFF_COORD_TICK) <= 1000U) {
        static HANDLE emp_file = INVALID_HANDLE_VALUE;
        if (emp_file == INVALID_HANDLE_VALUE)
            emp_file = CreateFileA(QA_IO_DIR "\\fun_emp.bin", GENERIC_WRITE,
                                   FILE_SHARE_READ, 0, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, 0);
        if (emp_file != INVALID_HANDLE_VALUE) {
            const uint8_t* car = cptr + OFF_COORD_CAR0;
            const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK),
                rd_u32(car, OFF_CAR_HEALTH), rd_u32(car, 0xa0cU),
                rd_u32(car, 0xa1cU), rd_u32(car, 0xa20U), rd_u32(car, 0xa24U),
                rd_u32(car, 0xa28U), rd_u32(car, 0xa2cU), rd_u32(car, 0xa30U),
                rd_u32(car, 0xa34U), rd_u32(car, 0x894U), rd_u32(car, 0x898U),
                rd_u32(car, 0x740U), rd_u32(car, 0x744U),
                rd_u32(car, 0x750U), rd_u32(car, 0x754U), car[0xb8cU]};
            DWORD written = 0;
            WriteFile(emp_file, row, sizeof(row), &written, 0);
        }
    }

    if (g_fun_shield_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) >= 520U && rd_u32(cptr, OFF_COORD_TICK) <= 525U) {
        static HANDLE shield_file = INVALID_HANDLE_VALUE;
        if (shield_file == INVALID_HANDLE_VALUE)
            shield_file = CreateFileA(QA_IO_DIR "\\fun_shield.bin", GENERIC_WRITE,
                                      FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (shield_file != INVALID_HANDLE_VALUE) {
            const uint8_t* car = cptr + OFF_COORD_CAR0;
            const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK), car[0xb8cU],
                                    rd_u32(car, OFF_CAR_HEALTH)};
            DWORD written = 0;
            WriteFile(shield_file, row, sizeof(row), &written, 0);
        }
    }

    /* FUN_NITRO_CAR_TRACE: participant-0 car block and the cosmetic RNG word per tick. */
    if (g_fun_nitro_car_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) >= g_fun_nitro_trace_start &&
        rd_u32(cptr, OFF_COORD_TICK) <= g_fun_nitro_trace_end) {
        if (g_nitro_car_file == INVALID_HANDLE_VALUE)
            g_nitro_car_file = CreateFileA(QA_IO_DIR "\\fun_nitro_car.bin", GENERIC_WRITE,
                                           FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (g_nitro_car_file != INVALID_HANDLE_VALUE) {
            const uint32_t rng_word = *(const uint32_t*)(uintptr_t)0x470c4cU;
            const uint32_t head[] = {rd_u32(cptr, OFF_COORD_TICK), rng_word, 0xbb8U};
            DWORD written = 0;
            WriteFile(g_nitro_car_file, head, sizeof(head), &written, 0);
            WriteFile(g_nitro_car_file, cptr + OFF_COORD_CAR0, 0xbb8U, &written, 0);
        }
    }
    /* Bounded raw action/boost state for prepared extra-equipment research. */
    if (g_fun_extra_trace && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) >= 498U && rd_u32(cptr, OFF_COORD_TICK) <= g_fun_extra_trace_end) {
        static HANDLE f = INVALID_HANDLE_VALUE;
        if (f == INVALID_HANDLE_VALUE)
            f = CreateFileA(QA_IO_DIR "\\fun_extra.bin", GENERIC_WRITE,
                            FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (f != INVALID_HANDLE_VALUE) {
            const uint8_t* car = cptr + OFF_COORD_CAR0;
            const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK), rd_u32(car, 0x970U),
                rd_u32(car, 0x974U), rd_u32(car, 0x978U), rd_u32(car, 0x874U),
                rd_u32(car, 0x870U), rd_u32(car, 0x89cU), rd_u32(car, 0x8a0U),
                rd_u32(car, 0xa1cU), rd_u32(car, OFF_CAR_HEALTH),
                rd_u32(car, 0x6f8U), rd_u32(car, 0x6fcU), rd_u32(car, 0x700U),
                rd_u32(car, 0x704U), rd_u32(car, 0x738U), rd_u32(car, 0x73cU),
                rd_u32(car, 0x740U), rd_u32(car, 0x744U), rd_u32(car, 0x750U),
                rd_u32(car, 0x754U), rd_u32(car, 0x758U), rd_u32(car, 0x75cU),
                rd_u32(car, 0x708U), rd_u32(car, 0x70cU), rd_u32(car, 0x748U),
                rd_u32(car, 0x74cU), rd_u32(car, 0x780U), rd_u32(car, 0x784U),
                car[0x7a5U]};
            DWORD written = 0;
            WriteFile(f, row, sizeof(row), &written, 0);
        }
    }

    /* One bounded car-state snapshot pairs launch transform with the
     * projectile records; no host input or profile data is captured. */
    if (g_fun_trace && g_in_race && coord && rd_u32(cptr, OFF_COORD_TICK) == 504U) {
        static int launch_car_written = 0;
        if (!launch_car_written) {
            HANDLE f = CreateFileA(QA_IO_DIR "\\fun_launch_car.bin", GENERIC_WRITE,
                                   FILE_SHARE_READ, 0, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, 0);
            if (f != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                WriteFile(f, cptr + OFF_COORD_CAR0 + 0x560U, 0x520U, &written, 0);
                CloseHandle(f);
                launch_car_written = 1;
            }
        }
    }

    /* Research-only upgrade-parity snapshot (FUN_UPGRADE_TRACE=1): car bytes
     * 0x700..0xb0f at the same post-update tick. It covers the solver output
     * (+0x730), top/drag/roll/accel (+0x848..+0x868), the divisor (+0x8b8),
     * health (+0x904/+0x908), nominal speed (+0xaa8) and armor level (+0xac0).
     * It changes no game state. */
    if (g_fun_upgrade_trace && g_in_race && coord && rd_u32(cptr, OFF_COORD_TICK) == 504U) {
        static int upgrade_car_written = 0;
        if (!upgrade_car_written) {
            HANDLE f = CreateFileA(QA_IO_DIR "\\fun_upgrade_car.bin", GENERIC_WRITE,
                                   FILE_SHARE_READ, 0, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, 0);
            if (f != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                WriteFile(f, cptr + OFF_COORD_CAR0 + 0x700U, 0x410U, &written, 0);
                CloseHandle(f);
                upgrade_car_written = 1;
            }
        }
        /* Same tick, bytes 0xb00..0xb8f: Ram-Booster (+0xb08), Active armor
         * charge (+0xb09) and protection byte (+0xb8c), outside the car window. */
        static int upgrade_special_written = 0;
        if (!upgrade_special_written) {
            HANDLE f = CreateFileA(QA_IO_DIR "\\fun_upgrade_special.bin", GENERIC_WRITE,
                                   FILE_SHARE_READ, 0, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, 0);
            if (f != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                WriteFile(f, cptr + OFF_COORD_CAR0 + 0xb00U, 0x90U, &written, 0);
                CloseHandle(f);
                upgrade_special_written = 1;
            }
        }
    }

    /* Compact projectile samples around the controlled fire interval. */
    if (g_fun_trace && g_in_race && coord) {
        const uint32_t tick = rd_u32(cptr, OFF_COORD_TICK);
        if (tick >= 500U && tick <= 710U) {
            static HANDLE f = INVALID_HANDLE_VALUE;
            if (f == INVALID_HANDLE_VALUE)
                f = CreateFileA(QA_IO_DIR "\\fun_projectile_trace.bin", GENERIC_WRITE,
                                FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (f != INVALID_HANDLE_VALUE) {
                const uint8_t* mgr = cptr + 0x2dd4cU;
                uint32_t head[2] = {tick, rd_u32(mgr, 0x60b8U)};
                DWORD n = 0;
                WriteFile(f, head, sizeof(head), &n, 0);
                WriteFile(f, mgr + 0x2f8U, 96U, &n, 0);
            }
        }
    }

    /* MCR-13 per-tick projectile state (research only, after the original
     * update). Row: tick, active count, slots written, reserved; car pos XYZ,
     * yaw, ground Z, planar velocity XY, forward XY (doubles); then the first
     * eight raw 48-byte manager slots (zero-filled beyond the count). */
    if (g_fun_proj_state_end && g_in_race && coord) {
        const uint32_t tick = rd_u32(cptr, OFF_COORD_TICK);
        const uint32_t from = g_fun_proj_state_from ? g_fun_proj_state_from
                              : (g_fun_pose_tick ? g_fun_pose_tick : 499U);
        if (tick >= from && tick <= g_fun_proj_state_end &&
            g_fun_proj_state_rows < MAX_FUN_TRACE_ROWS) {
            static HANDLE f = INVALID_HANDLE_VALUE;
            if (f == INVALID_HANDLE_VALUE)
                f = CreateFileA(QA_IO_DIR "\\fun_proj_state.bin", GENERIC_WRITE,
                                FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (f != INVALID_HANDLE_VALUE) {
                const uint8_t* mgr = cptr + 0x2dd4cU;
                const uint8_t* car = cptr + OFF_COORD_CAR0;
                const uint32_t count = rd_u32(mgr, 0x60b8U);
                const uint32_t written = count < 8U ? count : 8U;
                uint8_t row[16U + 72U + 8U * 48U];
                memset(row, 0, sizeof(row));
                memcpy(row + 0, &tick, 4U);
                memcpy(row + 4, &count, 4U);
                memcpy(row + 8, &written, 4U);
                const uint32_t car_offsets[9] = {
                    OFF_CAR_POS_X, OFF_CAR_POS_Y, OFF_CAR_POS_Z, OFF_CAR_YAW,
                    OFF_CAR_GROUND_Z, OFF_CAR_PLANAR_VX, OFF_CAR_PLANAR_VY,
                    OFF_CAR_FWD_X, OFF_CAR_FWD_Y};
                for (uint32_t i = 0; i < 9U; ++i) {
                    const double v = rd_f64(car, car_offsets[i]);
                    memcpy(row + 16U + i * 8U, &v, 8U);
                }
                if (written) memcpy(row + 16U + 72U, mgr + 0x2f8U, written * 48U);
                DWORD n = 0;
                WriteFile(f, row, sizeof(row), &n, 0);
                ++g_fun_proj_state_rows;
            }
        }
    }

    /* Prepared cluster edge run: bounded full eight-shot samples. */
    if (g_fun_cluster_edge_trace && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) >= 612U && rd_u32(cptr, OFF_COORD_TICK) <= 720U) {
        static HANDLE f = INVALID_HANDLE_VALUE;
        if (f == INVALID_HANDLE_VALUE)
            f = CreateFileA(QA_IO_DIR "\\fun_cluster_trace.bin", GENERIC_WRITE,
                            FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (f != INVALID_HANDLE_VALUE) {
            const uint8_t* mgr = cptr + 0x2dd4cU;
            const uint32_t head[] = {rd_u32(cptr, OFF_COORD_TICK), rd_u32(mgr, 0x60b8U)};
            DWORD written = 0;
            WriteFile(f, head, sizeof(head), &written, 0);
            WriteFile(f, mgr + 0x2f8U, 8U * 48U, &written, 0);
        }
    }

    /* Bounded projectile-manager snapshots at research ticks. */
    if (g_fun_trace && g_in_race && coord) {
        uint32_t tick = rd_u32(cptr, OFF_COORD_TICK);
        if (tick == 504U || tick == 510U || tick == 600U || tick == 612U ||
            tick == 613U || tick == 700U || tick == 1000U) {
            char path[128];
            char* end = append_str(path, QA_IO_DIR "\\fun_projectile_");
            end = append_u32(end, tick);
            end = append_str(end, ".bin");
            *end = 0;
            HANDLE f = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0,
                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (f != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                WriteFile(f, cptr + 0x2dd4cU, 0x60bcU, &written, 0);
                CloseHandle(f);
            }
        }
    }

    /* Prepared rear-fire research: full object pool and rear count per update. */
    if (g_fun_rear_trace && g_fun_trace && g_in_race && coord &&
        (g_fun_oracle_end || rd_u32(cptr, OFF_COORD_TICK) >= 498U) &&
        rd_u32(cptr, OFF_COORD_TICK) <= g_fun_rear_trace_end) {
        static HANDLE rear_file = INVALID_HANDLE_VALUE;
        if (rear_file == INVALID_HANDLE_VALUE)
            rear_file = CreateFileA(QA_IO_DIR "\\fun_rear_objects.bin", GENERIC_WRITE,
                                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (rear_file != INVALID_HANDLE_VALUE) {
            const uint8_t* car = cptr + OFF_COORD_CAR0;
            const uint32_t head[] = {rd_u32(cptr, OFF_COORD_TICK), rd_u32(car, 0x958U),
                                     rd_u32(car, 0x964U), car[0xa38U]};
            DWORD written = 0;
            WriteFile(rear_file, head, sizeof(head), &written, 0);
            WriteFile(rear_file, cptr + 0x3b70cU + 0x348U, 600U * 32U, &written, 0);
        }
        {
            static HANDLE contact_file = INVALID_HANDLE_VALUE;
            if (contact_file == INVALID_HANDLE_VALUE)
                contact_file = CreateFileA(QA_IO_DIR "\\fun_rear_contact.bin", GENERIC_WRITE,
                                           FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (contact_file != INVALID_HANDLE_VALUE) {
                const uint8_t* car = cptr + OFF_COORD_CAR0;
                const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK), car[0x7a6U],
                                        car[0x7a7U], rd_u32(car, 0x878U)};
                DWORD written = 0;
                WriteFile(contact_file, row, sizeof(row), &written, 0);
            }
        }
    }

    /* Read-only bounded post-update Armor Up health and low-health latch trace. */
    if (g_fun_armor_pickup_trace && g_fun_trace && g_in_race && coord &&
        rd_u32(cptr, OFF_COORD_TICK) >= 480U && rd_u32(cptr, OFF_COORD_TICK) <= 520U) {
        static HANDLE f = INVALID_HANDLE_VALUE;
        if (f == INVALID_HANDLE_VALUE)
            f = CreateFileA(QA_IO_DIR "\\fun_armor_pickup.bin", GENERIC_WRITE,
                            FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (f != INVALID_HANDLE_VALUE) {
            const uint8_t* car = cptr + OFF_COORD_CAR0;
            const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK), rd_u32(car, 0x904U),
                                    rd_u32(car, OFF_CAR_HEALTH), car[0xa14U]};
            DWORD written = 0;
            WriteFile(f, row, sizeof(row), &written, 0);
        }
    }
    /* Raw active-object pool snapshot, once at race entry. */
    if (g_fun_trace && g_in_race && coord) {
        static int object_pool_written = 0;
        if (!object_pool_written) {
            HANDLE f = CreateFileA(QA_IO_DIR "\\fun_object_pool.bin", GENERIC_WRITE,
                                   FILE_SHARE_READ, 0, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, 0);
            if (f != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                if (WriteFile(f, cptr + 0x3b70cU + 0x348U, 600U * 32U, &written, 0) &&
                    written == 600U * 32U) object_pool_written = 1;
                CloseHandle(f);
            }
        }
    }

    /* Snapshot initialized weapon definitions once in instrumented runs. */
    if (g_fun_trace && g_in_race && coord) {
        static int weapon_table_written = 0;
        if (!weapon_table_written) {
            HANDLE f = CreateFileA(QA_IO_DIR "\\fun_weapon_defs.bin", GENERIC_WRITE,
                                   FILE_SHARE_READ, 0, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, 0);
            if (f != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                if (WriteFile(f, cptr + 0x2dd4cU, 10U * 56U, &written, 0) &&
                    written == 10U * 56U) weapon_table_written = 1;
                CloseHandle(f);
            }
        }
    }

    /* Read-only post-step event slots 1 and 2 for the first two participants.
     * HUD FUN_0043d5a0 reads slot 1; slot 2 has a separate producer. */
    if (g_fun_bonus_trace && g_in_race && coord && rd_u32(cptr, OFF_COORD_PARTICIPANTS) >= 2U) {
        static HANDLE bonus_file = INVALID_HANDLE_VALUE;
        static uint32_t bonus_rows = 0U;
        if (bonus_rows < MAX_FUN_TRACE_ROWS) {
            if (bonus_file == INVALID_HANDLE_VALUE)
                bonus_file = CreateFileA(QA_IO_DIR "\\fun_bonus.bin", GENERIC_WRITE,
                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (bonus_file != INVALID_HANDLE_VALUE) {
                const uint8_t* p0 = prepare_car_ptr(cptr, 0U);
                const uint8_t* p1 = prepare_car_ptr(cptr, 1U);
                const uint32_t row[] = {rd_u32(cptr, OFF_COORD_TICK),
                    rd_u32(p0, 0xaecU), rd_u32(p0, 0x8b8U), rd_u32(p0, 0x988U),
                    rd_u32(p0, 0x9acU), rd_u32(p0, 0x9d0U), rd_u32(p0, 0xaf4U),
                    rd_u32(p1, 0xaecU), rd_u32(p1, 0x8b8U), rd_u32(p1, 0x988U),
                    rd_u32(p1, 0x9acU), rd_u32(p1, 0x9d0U), rd_u32(p1, 0xaf4U),
                    rd_u32(p0, 0x984U), rd_u32(p0, 0x9a8U), rd_u32(p0, 0x9ccU),
                    rd_u32(p1, 0x984U), rd_u32(p1, 0x9a8U), rd_u32(p1, 0x9ccU)};
                DWORD written = 0U;
                if (WriteFile(bonus_file, row, sizeof(row), &written, 0) && written == sizeof(row)) ++bonus_rows;
            }
        }
    }

    /* Optional bounded post-step snapshots for the pinned executable.
     * Objective coordinates are raw words pending representation validation. */
    if (g_fun_trace && g_in_race && coord) {
        static HANDLE fun_file = INVALID_HANDLE_VALUE;
        static uint32_t fun_rows = 0U;
        if (fun_rows < MAX_FUN_TRACE_ROWS) {
            if (fun_file == INVALID_HANDLE_VALUE)
                fun_file = CreateFileA(QA_IO_DIR "\\fun_state.bin", GENERIC_WRITE,
                                       FILE_SHARE_READ, 0, CREATE_ALWAYS,
                                       FILE_ATTRIBUTE_NORMAL, 0);
            if (fun_file != INVALID_HANDLE_VALUE) {
                const uint8_t* car = cptr + OFF_COORD_CAR0;
                const uint32_t row[] = {
                    rd_u32(cptr, OFF_COORD_TICK), rd_u32(cptr, OFF_COORD_RACE_TYPE),
                    rd_u32(cptr, OFF_COORD_COUNTDOWN), rd_u32(cptr, OFF_COORD_COURSE_ID),
                    rd_u32(cptr, OFF_COORD_PARTICIPANTS), rd_u32(cptr, 0x4143cU),
                    rd_u32(cptr, 0x41438U), rd_u32(cptr, 0x414b8U),
                    rd_u32(cptr, 0x414bcU), rd_u32(cptr, 0x41440U),
                    rd_u32(cptr, 0x41444U), rd_u32(cptr, 0x41448U),
                    rd_u32(cptr, 0x4144cU), rd_u32(cptr, 0x41458U),
                    rd_u32(cptr, 0x41058U), rd_u32(car, 0xaf4U),
                    rd_u32(car, 0xa0cU), rd_u32(car, OFF_CAR_HEALTH),
                    rd_u32(cptr, 0x40fecU), rd_u32(cptr, 0x41450U),
                    rd_u32(cptr, 0x8434U),
                    rd_u32((const uint8_t*)(uintptr_t)0x46f1ecU, 0U),
                    rd_u32((const uint8_t*)(uintptr_t)0x46f1f0U, 0U)
                };
                DWORD written = 0;
                if (WriteFile(fun_file, row, sizeof(row), &written, 0) &&
                    written == sizeof(row)) ++fun_rows;
                else g_fun_trace = 0U;
            }
        }
    }

    if (g_fun_trace && g_in_race && coord) {
        static HANDLE refill_file = INVALID_HANDLE_VALUE;
        static uint32_t refill_rows = 0U;
        if (refill_rows < MAX_FUN_TRACE_ROWS) {
            if (refill_file == INVALID_HANDLE_VALUE)
                refill_file = CreateFileA(QA_IO_DIR "\\fun_refill.bin", GENERIC_WRITE,
                                          FILE_SHARE_READ, 0, CREATE_ALWAYS,
                                          FILE_ATTRIBUTE_NORMAL, 0);
            if (refill_file != INVALID_HANDLE_VALUE) {
                const uint8_t* car = cptr + OFF_COORD_CAR0;
                const uint32_t row[] = {
                    rd_u32(cptr, OFF_COORD_TICK), rd_u32(car, 0x914U),
                    rd_u32(car, 0x918U), rd_u32(car, 0x91cU),
                    rd_u32(car, 0x92cU), rd_u32(car, 0x930U),
                    rd_u32(car, 0x934U), rd_u32(car, 0x944U),
                    rd_u32(car, 0x948U), rd_u32(car, 0x94cU),
                    rd_u32(car, 0x958U), rd_u32(car, 0x95cU),
                    rd_u32(car, 0x960U), rd_u32(car, 0x964U),
                    rd_u32(cptr, 0x40fe8U)
                };
                DWORD written = 0;
                if (WriteFile(refill_file, row, sizeof(row), &written, 0) &&
                    written == sizeof(row)) ++refill_rows;
            }
        }
    }

    /* SMOKE_DUMP: (coordinator tick, smoke-pool cursor gate +0x62d4) per step;
     * the pool is the ECX of the FUN_00413220 call at 0x420618. */
    if (g_smoke_dump && coord) {
        static HANDLE gate_file = INVALID_HANDLE_VALUE;
        if (gate_file == INVALID_HANDLE_VALUE) {
            gate_file = CreateFileA(QA_IO_DIR "\\smoke_gate.bin", GENERIC_WRITE,
                                    FILE_SHARE_READ, 0, CREATE_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL, 0);
        }
        if (gate_file != INVALID_HANDLE_VALUE) {
            const uint32_t row[2] = {rd_u32(cptr, OFF_COORD_TICK),
                                     rd_u32(cptr, 0x3405cU + 0x62d4U)};
            DWORD bw = 0;
            WriteFile(gate_file, row, 8U, &bw, 0);
        }
    }

    /* Snapshot the five persistent driver audio handles after the race step.
     * These are queue state/parameters, not proof of DirectSound playback. */
    if (g_audio_trace && g_in_race && coord
#ifdef MCR_QA_CIRCUIT_LEDGER
        && (!g_circuit_ledger || g_sim_ticks % 120U == 0U)
#endif
    ) {
        const uint8_t* car = cptr + OFF_COORD_CAR0;
        const uint32_t queue_address = rd_u32(car, 0xa6cU);
        if (queue_address >= 0x10000U && queue_address < 0x7fff0000U) {
            const uint8_t* queue = (const uint8_t*)(uintptr_t)queue_address;
            uint32_t count = rd_u32(queue, 0x3cU);
            if (count > 100U) count = 100U;
            HANDLE f = CreateFileA(QA_IO_DIR "\\audio_loops.txt", FILE_APPEND_DATA,
                                   FILE_SHARE_READ, 0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (f != INVALID_HANDLE_VALUE) {
                for (uint32_t slot = 0; slot < 5U; ++slot) {
                    const uint32_t handle = rd_u32(car, 0xa70U + slot * 4U);
                    for (uint32_t i = 0; i < count; ++i) {
                        const uint8_t* record = queue + 0x40U + i * 0x28U;
                        if (rd_u32(record, 0) != handle) continue;
                        char line[192];
                        char* p = append_str(line, "tick=");
                        p = append_u32(p, g_sim_ticks);
                        p = append_str(p, " slot="); p = append_u32(p, slot);
                        p = append_str(p, " id="); p = append_u32(p, rd_u32(record, 4U));
                        p = append_str(p, " flags="); p = append_hex32(p, rd_u32(record, 8U));
                        p = append_str(p, " gain="); p = append_u32(p, rd_u8(record, 0x10U));
                        p = append_str(p, " pan="); p = append_i32(p, rd_i32(record, 0x14U));
                        p = append_str(p, " hz="); p = append_u32(p, rd_u32(record, 0x18U));
                        p = append_str(p, " loop="); p = append_u32(p, rd_u8(record, 0x1cU));
                        *p++ = '\n';
                        DWORD written = 0;
                        WriteFile(f, line, (DWORD)(p - line), &written, 0);
                        break;
                    }
                }
                CloseHandle(f);
            }
        }
    }

    uint32_t rec_sim_tick = 0xFFFFFFFFU;
    g_pending_frame_sim_tick = 0xFFFFFFFFU;
    g_captured_this_step = 0U;

    if (!frozen) {
        rec_sim_tick = g_sim_ticks;
        if (coord && ((g_fun_swarmer_smoke_pixels == 1U && rec_sim_tick >= 495U && rec_sim_tick <= 520U) ||
                      (g_fun_swarmer_smoke_pixels == 2U && rec_sim_tick >= 500U && rec_sim_tick <= 540U) ||
                      (g_fun_swarmer_smoke_pixels == 3U && rec_sim_tick >= 500U && rec_sim_tick <= 550U))) {
            static HANDLE pool_file = INVALID_HANDLE_VALUE;
            if (pool_file == INVALID_HANDLE_VALUE)
                pool_file = CreateFileA(QA_IO_DIR "\\fun_swarmer_smoke_pool.bin", GENERIC_WRITE,
                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (pool_file != INVALID_HANDLE_VALUE) {
                DWORD written = 0U;
                WriteFile(pool_file, &rec_sim_tick, sizeof(rec_sim_tick), &written, 0);
                WriteFile(pool_file, cptr + 0x3405cU, 0x62d8U, &written, 0);
            }
        }
        /* FUN_LINE_PIXELS: the single machine-gun line object (scene+0x1085c = coord+0x18c98)
         * per tick, so the active flag and endpoints are visible without a line draw. */
        if (g_fun_line_pixels && coord && rec_sim_tick >= 495U && rec_sim_tick <= 560U) {
            static HANDLE line_object_file = INVALID_HANDLE_VALUE;
            if (line_object_file == INVALID_HANDLE_VALUE)
                line_object_file = CreateFileA(QA_IO_DIR "\\fun_line_object.bin", GENERIC_WRITE,
                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (line_object_file != INVALID_HANDLE_VALUE) {
                DWORD written = 0U;
                WriteFile(line_object_file, &rec_sim_tick, sizeof(rec_sim_tick), &written, 0);
                WriteFile(line_object_file, cptr + 0x843cU + 0x1085cU, 0x100U, &written, 0);
            }
        }
        if (should_capture_sim_tick(rec_sim_tick) ||
            (g_mode == QA_MODE_INTERACTIVE && g_pause_at_start && rec_sim_tick == 0U)) {
            g_pending_frame_sim_tick = rec_sim_tick;
            g_captured_this_step = 1U;
        }
        ++g_sim_ticks;
    }

    g_step_rec_sim_tick = rec_sim_tick;
    g_step_frozen = frozen;
    g_step_active_mask = active_mask;

    if (!ok) {
        append_telemetry_record(cptr, rec_sim_tick, frozen, active_mask);
        ++g_call_seq;
        finish_and_exit_cleanly("RACE_ENDED");
    }
    return ok;
}

/* FUN_SCENE_BUCKETS=1 (research only). Called after the render of a captured tick, while the
 * bucket arrays and the draw-list chain built by FUN_00424610 still hold that frame. Appends one
 * row to qa-io/fun_scene_buckets.bin. Row (little-endian u32 words unless noted): row_bytes (whole
 * row), captured tick, game tick, counts at scene+0xdedc, 0xdee0, 0xdee4, 0xdee8, 0xdeec, overflow
 * flag scene+0x1afdc, draw-list heads scene+0x1ac04, 0x1ac08, 0x1ac0c, chain length, bucket-3 count
 * (scene+0xdee8, capped at 400). Then for each chain node (from +0x1ac04 along +0x10): u32 scene
 * offset and the node's first 40 bytes. Then the bucket-3 records (40 bytes each, scene+0x91a4).
 * Then the 0x100-byte line object at scene+0x1085c. Nothing is written back to the game. */
static void dump_scene_buckets(const uint8_t* coord, uint32_t captured_tick) {
    static HANDLE f = INVALID_HANDLE_VALUE;
    const uint8_t* scene = coord + 0x843cU;
    const uint32_t base = (uint32_t)(uintptr_t)scene;
    uint32_t bucket3_n = rd_u32(scene, 0xdee8U);
    uint32_t chain_n = 0U;
    uint32_t node = rd_u32(scene, 0x1ac04U);
    uint32_t hdr[14];
    DWORD written = 0U;

    if (bucket3_n > 400U) bucket3_n = 400U;
    if (f == INVALID_HANDLE_VALUE)
        f = CreateFileA(QA_IO_DIR "\\fun_scene_buckets.bin", GENERIC_WRITE,
                        FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) return;

    /* First pass: chain length. Offsets outside the scene block end the walk. */
    while (node && chain_n < 1024U) {
        const uint32_t off = node - base;
        if (off > 0xf000U) break;
        ++chain_n;
        node = rd_u32(scene, off + 0x10U);
    }

    hdr[0] = (uint32_t)(sizeof(hdr)) + chain_n * 44U + bucket3_n * 40U + 0x100U;
    hdr[1] = captured_tick;
    hdr[2] = rd_u32(coord, OFF_COORD_TICK);
    hdr[3] = rd_u32(scene, 0xdedcU);
    hdr[4] = rd_u32(scene, 0xdee0U);
    hdr[5] = rd_u32(scene, 0xdee4U);
    hdr[6] = rd_u32(scene, 0xdee8U);
    hdr[7] = rd_u32(scene, 0xdeecU);
    hdr[8] = rd_u32(scene, 0x1afdcU);
    hdr[9] = rd_u32(scene, 0x1ac04U);
    hdr[10] = rd_u32(scene, 0x1ac08U);
    hdr[11] = rd_u32(scene, 0x1ac0cU);
    hdr[12] = chain_n;
    hdr[13] = bucket3_n;
    WriteFile(f, hdr, (DWORD)sizeof(hdr), &written, 0);

    /* Second pass: the same walk, writing each node's offset and its first 40 bytes. */
    node = rd_u32(scene, 0x1ac04U);
    for (uint32_t i = 0U; i < chain_n; ++i) {
        const uint32_t off = node - base;
        WriteFile(f, &off, (DWORD)sizeof(off), &written, 0);
        WriteFile(f, scene + off, 40U, &written, 0);
        node = rd_u32(scene, off + 0x10U);
    }
    WriteFile(f, scene + 0x91a4U, bucket3_n * 40U, &written, 0);
    WriteFile(f, scene + 0x1085cU, 0x100U, &written, 0);
}

static char __fastcall hook_loop_render(void* coord) {
    int must_render = (g_render_stride <= 1U) || (g_pending_frame_sim_tick != 0xFFFFFFFFU);
    if (!must_render && g_step_rec_sim_tick != 0xFFFFFFFFU) {
        if ((g_step_rec_sim_tick % g_render_stride) == 0U) {
            must_render = 1;
        }
    }

    char ok = 1;
    if (must_render) {
        fn_coord_bool_t real_fn = (fn_coord_bool_t)(uintptr_t)TARGET_LOOP_RENDER;
        ok = real_fn(coord);
        if (g_fun_scene_buckets && coord && g_in_race && g_pending_frame_sim_tick != 0xFFFFFFFFU)
            dump_scene_buckets((const uint8_t*)coord, g_pending_frame_sim_tick);
    }
    g_pending_frame_sim_tick = 0xFFFFFFFFU;

    append_telemetry_record(
        (const uint8_t*)coord, g_step_rec_sim_tick, g_step_frozen, g_step_active_mask);
    ++g_call_seq;

    if (g_mode == QA_MODE_BATCH) {
        if (g_sim_ticks >= g_max_sim_ticks || g_call_seq >= g_max_total_steps) {
            finish_and_exit_cleanly("DONE");
        }
    } else if (g_mode == QA_MODE_INTERACTIVE) {
        if (g_call_seq >= g_max_total_steps) {
            finish_and_exit_cleanly("MAX_STEPS");
        } else if (g_pause_at_start && g_sim_ticks == 1U && g_interactive_stop_sim_tick == 0xFFFFFFFFU) {
            poll_interactive_commands();
        } else if (g_interactive_stop_sim_tick != 0xFFFFFFFFU && g_sim_ticks >= g_interactive_stop_sim_tick) {
            poll_interactive_commands();
        }
    }
    return ok;
}

static void __fastcall hook_scene_unlock(void* ddraw_mgr, uint32_t unused_edx, uint16_t** pp_pixels) {
    (void)unused_edx;
    if (g_pending_frame_sim_tick != 0xFFFFFFFFU && pp_pixels && *pp_pixels) {
        /* 0x4418c0 Lock stores stride_words right at [caller_esp+0x1c] = ((uint32_t*)pp_pixels)[2]. */
        const uint32_t* stack_slot = (const uint32_t*)pp_pixels;
        uint32_t stride_words = stack_slot[2];
        write_rgb565_ppm(g_pending_frame_sim_tick, *pp_pixels, stride_words);
    }
    fn_scene_unlock_t real_fn = (fn_scene_unlock_t)(uintptr_t)TARGET_SCENE_UNLOCK;
    real_fn(ddraw_mgr, pp_pixels);
}


/* Diagnostic dump of the coordinator HUD object (coord+0x4107c) and the
 * player-0 car fields read by the HUD renderer. Written only when
 * MCR_QA_DUMP_HUD=1; the path is the ignored qa-io directory. */
static void dump_hud_object(const uint8_t* coord, uint32_t sim_tick) {
    HANDLE hf = CreateFileA(
        QA_IO_DIR "\\hud_dump.txt", GENERIC_WRITE, FILE_SHARE_READ, 0,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (hf == INVALID_HANDLE_VALUE) return;
    static char line[8192];
    static const uint32_t car_offsets[] = {
        0x8b8U, 0x9ccU, 0x904U, 0x908U, 0xac4U, 0xac8U, 0xadcU, 0xae8U,
        0xaf8U, 0xb60U, 0xb64U, 0x730U, 0x908U, 0x90cU, 0x910U, 0x91cU,
        0x928U, 0x934U, 0x940U, 0x94cU};
    char* p = line;
    p = append_str(p, "tick=");
    p = append_u32(p, sim_tick);
    p = append_str(p, " coord=");
    p = append_hex32(p, (uint32_t)(uintptr_t)coord);
    p = append_str(p, "\nHUD");
    p = append_str(p, "\n");
    {
        DWORD written = 0;
        WriteFile(hf, line, (DWORD)(p - line), &written, 0);
    }
    const uint8_t* hud = coord + 0x4107cU;
    for (uint32_t row = 0; row < 0x40U; ++row) {
        char* q = line;
        q = append_hex32(q, 0x4107cU + row * 16U);
        q = append_str(q, ":");
        for (uint32_t col = 0; col < 4U; ++col) {
            *q++ = ' ';
            q = append_hex32(q, rd_u32(hud, row * 16U + col * 4U));
        }
        *q++ = '\n';
        DWORD written = 0;
        WriteFile(hf, line, (DWORD)(q - line), &written, 0);
    }
    {
        char* q = line;
        q = append_str(q, "CAR0 field dump (coord+0x234b8)\n");
        DWORD written = 0;
        WriteFile(hf, line, (DWORD)(q - line), &written, 0);
    }
    {
        /* Full dumps of the two 640x20 / 320x20 HUD resources as loaded. */
        static const uint32_t res_offsets[2] = {0x2e8U, 0x2ecU};
        static const char* const res_names[2] = {
            QA_IO_DIR "\\hud_res_2e8.bin", QA_IO_DIR "\\hud_res_2ec.bin"};
        for (uint32_t i = 0; i < 2U; ++i) {
            const uint32_t ptr = rd_u32(hud, res_offsets[i]);
            if (ptr >= 0x00010000U && ptr < 0x7fff0000U) {
                HANDLE rf = CreateFileA(res_names[i], GENERIC_WRITE,
                    FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
                if (rf != INVALID_HANDLE_VALUE) {
                    DWORD written = 0;
                    WriteFile(rf, (const void*)(uintptr_t)ptr, 8192U, &written, 0);
                    CloseHandle(rf);
                }
            }
        }
    }
    {
        static const uint32_t ptr_offsets[] = {
            0x22cU, 0x230U, 0x234U, 0x254U, 0x27cU, 0x280U, 0x29cU,
            0x2a0U, 0x2a4U, 0x2acU, 0x2b0U, 0x2b4U, 0x2c0U, 0x2e8U, 0x2ecU};
        for (uint32_t i = 0; i < sizeof(ptr_offsets) / sizeof(ptr_offsets[0]); ++i) {
            const uint32_t ptr = rd_u32(hud, ptr_offsets[i]);
            char* q = line;
            q = append_str(q, "PTR +");
            q = append_hex32(q, ptr_offsets[i]);
            q = append_str(q, " = ");
            q = append_hex32(q, ptr);
            q = append_str(q, " :");
            if (ptr >= 0x00010000U && ptr < 0x7fff0000U) {
                const uint8_t* obj = (const uint8_t*)(uintptr_t)ptr;
                for (uint32_t k = 0; k < 6U; ++k) {
                    *q++ = ' ';
                    q = append_hex32(q, rd_u32(obj, k * 4U));
                }
            }
            *q++ = '\n';
            DWORD written = 0;
            WriteFile(hf, line, (DWORD)(q - line), &written, 0);
        }
    }
    const uint8_t* car = coord + 0x234b8U;
    for (uint32_t i = 0; i < sizeof(car_offsets) / sizeof(car_offsets[0]); ++i) {
        char* q = line;
        q = append_str(q, "+");
        q = append_hex32(q, car_offsets[i]);
        q = append_str(q, " = ");
        q = append_hex32(q, rd_u32(car, car_offsets[i]));
        *q++ = '\n';
        DWORD written = 0;
        WriteFile(hf, line, (DWORD)(q - line), &written, 0);
    }
    CloseHandle(hf);
}

/* Research-only scene/atlas dump for the destruction renderer (D-13).
 * scene = coordinator + 0x843c; object count at scene+0x1abfc; the pointer
 * table is at scene+0x1a9a4 and each object is 0x2e8 bytes (FUN_004237c0).
 * The shared billboard atlas pointer is object+0x14c; frame-table pointers
 * are +0x3c/+0x40/+0x4c/+0x50. Writes scene_objects_<tick>.txt and
 * scene_atlas_<tick>.bin into the ignored qa-io directory. */
static void dump_scene_objects(const uint8_t* coord, uint32_t sim_tick) {
    const uint8_t* scene = coord + 0x843cU;
    /* Bounded type-1 scene records and projectile manager. The record's
     * position pointer permits identifying projectile-owned sprite entries. */
    {
        char spath[96];
        char* sp = append_str(spath, QA_IO_DIR "\\scene_sprites_");
        sp = append_u32_pad6(sp, sim_tick);
        sp = append_str(sp, ".bin");
        *sp = '\0';
        HANDLE sf = CreateFileA(spath, GENERIC_WRITE, FILE_SHARE_READ, 0,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (sf != INVALID_HANDLE_VALUE) {
            const uint32_t count = rd_u32(scene, 0xdee0U);
            if (count <= 1000U) {
                const uint32_t head[] = {sim_tick, count,
                    (uint32_t)(uintptr_t)(coord + 0x2dd4cU + 0x2f8U)};
                DWORD written = 0;
                WriteFile(sf, head, sizeof(head), &written, 0);
                WriteFile(sf, scene + 0x1b84U, count * 28U, &written, 0);
                WriteFile(sf, coord + 0x2dd4cU, 0x60bcU, &written, 0);
            }
            CloseHandle(sf);
        }
    }
    /* Read source XYZ for every type-1 scene record while the original
     * pointers are valid; retain failed reads and addresses in ignored QA. */
    {
        char path[96];
        char* p = append_str(path, QA_IO_DIR "\\scene_sprite_sources_");
        p = append_u32_pad6(p, sim_tick);
        p = append_str(p, ".bin");
        *p = '\0';
        HANDLE file = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0,
                                  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        const uint32_t count = rd_u32(scene, 0xdee0U);
        if (file != INVALID_HANDLE_VALUE) {
            if (count <= 1000U) {
                const uint32_t head[] = {sim_tick, count};
                DWORD written = 0U;
                WriteFile(file, head, sizeof(head), &written, 0);
                for (uint32_t i = 0U; i < count; ++i) {
                    const uint8_t* record = scene + 0x1b84U + i * 28U;
                    const uint32_t address = rd_u32(record, 0U);
                    uint8_t xyz[12U] = {0};
                    DWORD received = 0U;
                    if (address >= 0x10000U && address < 0x7fff0000U)
                        ReadProcessMemory((HANDLE)(uintptr_t)-1, (const void*)(uintptr_t)address,
                                          xyz, sizeof(xyz), &received);
                    WriteFile(file, record, 28U, &written, 0);
                    WriteFile(file, &received, sizeof(received), &written, 0);
                    WriteFile(file, xyz, sizeof(xyz), &written, 0);
                }
            }
            CloseHandle(file);
        }
    }
    uint32_t count = rd_u32(scene, 0x1abfcU);
    if (count > 0x32U) count = 0x32U;
    uint32_t record_count = rd_u32(scene, 0xdedcU);
    if (record_count > 256U) record_count = 256U;
    char path[96];
    char* pp = path;
    pp = append_str(pp, QA_IO_DIR "\\scene_objects_");
    pp = append_u32_pad6(pp, sim_tick);
    pp = append_str(pp, ".txt");
    *pp = '\0';
    HANDLE hf = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (hf == INVALID_HANDLE_VALUE) return;
    /* Temporary animated billboard manager, including its slot count and the
     * coordinator's effect lookup tables. Research-only, never media output. */
    {
        char tpath[96];
        char* tp = tpath;
        DWORD tw = 0;
        tp = append_str(tp, QA_IO_DIR "\\scene_effects_");
        tp = append_u32_pad6(tp, sim_tick);
        tp = append_str(tp, ".bin");
        *tp = '\0';
        HANDLE tf = CreateFileA(tpath, GENERIC_WRITE, FILE_SHARE_READ, 0,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (tf != INVALID_HANDLE_VALUE) {
            WriteFile(tf, coord + 0x3a334U, 0x13d8U, &tw, 0);
            WriteFile(tf, coord + 0x23100U, 0x300U, &tw, 0);
            CloseHandle(tf);
        }
    }
    /* Research-only: the impact-effect definition block (table base coord+0x44c0,
     * ID fields at +0x1ada0.., gate bytes at +0x1af32..), read per scene dump tick. */
    {
        char tpath[96];
        char* tp = tpath;
        DWORD tw = 0;
        tp = append_str(tp, QA_IO_DIR "\\fun_impact_table_");
        tp = append_u32_pad6(tp, sim_tick);
        tp = append_str(tp, ".bin");
        *tp = '\0';
        HANDLE tf = CreateFileA(tpath, GENERIC_WRITE, FILE_SHARE_READ, 0,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (tf != INVALID_HANDLE_VALUE) {
            WriteFile(tf, coord + 0x44c0U + 0x1ada0U, 0x1a0U, &tw, 0);
            CloseHandle(tf);
        }
        /* Front-world pointer fields (front = coord+0x2dd4c) and the block they point to. */
        tp = tpath;
        tp = append_str(tp, QA_IO_DIR "\\fun_front_ptrs_");
        tp = append_u32_pad6(tp, sim_tick);
        tp = append_str(tp, ".bin");
        *tp = '\0';
        tf = CreateFileA(tpath, GENERIC_WRITE, FILE_SHARE_READ, 0,
                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (tf != INVALID_HANDLE_VALUE) {
            WriteFile(tf, coord + 0x2dd4cU + 0x60c0U, 0x40U, &tw, 0);
            CloseHandle(tf);
        }
        {
            const uint32_t ptr = rd_u32(coord + 0x2dd4cU, 0x60d0U);
            uint8_t block[0x1a0U] = {0};
            DWORD received = 0U;
            if (ptr >= 0x10000U && ptr < 0x7fff0000U)
                ReadProcessMemory((HANDLE)(uintptr_t)-1, (const void*)(uintptr_t)(ptr + 0x1ada0U),
                                  block, sizeof(block), &received);
            tp = tpath;
            tp = append_str(tp, QA_IO_DIR "\\fun_impact_ptr_");
            tp = append_u32_pad6(tp, sim_tick);
            tp = append_str(tp, ".bin");
            *tp = '\0';
            tf = CreateFileA(tpath, GENERIC_WRITE, FILE_SHARE_READ, 0,
                             CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (tf != INVALID_HANDLE_VALUE) {
                WriteFile(tf, block, sizeof(block), &tw, 0);
                WriteFile(tf, &ptr, sizeof(ptr), &tw, 0);
                CloseHandle(tf);
            }
        }
        /* Research-only: the 26 DAT-357 sprite objects (scene table +0x1aa6c, scene = front +0x13cc),
         * 0x80 bytes of each object (frame count +0x6a, countdown +0x74, flags +0x70). */
        {
            const uint32_t scene_ptr = rd_u32(coord + 0x3a334U, 0x13ccU);
            uint8_t slot_bytes[26U * (4U + 0x80U)];
            DWORD received = 0U;
            for (uint32_t k = 0U; k < 26U; ++k) {
                uint8_t* out = slot_bytes + k * (4U + 0x80U);
                uint32_t obj = 0U;
                for (uint32_t b = 0U; b < 0x80U; ++b) out[4U + b] = 0U;
                if (scene_ptr >= 0x10000U && scene_ptr < 0x7fff0000U)
                    ReadProcessMemory((HANDLE)(uintptr_t)-1,
                                      (const void*)(uintptr_t)(scene_ptr + 0x1aa6cU + 4U * k),
                                      &obj, sizeof(obj), &received);
                if (obj >= 0x10000U && obj < 0x7fff0000U)
                    ReadProcessMemory((HANDLE)(uintptr_t)-1, (const void*)(uintptr_t)obj,
                                      out + 4U, 0x80U, &received);
                out[0] = (uint8_t)obj; out[1] = (uint8_t)(obj >> 8);
                out[2] = (uint8_t)(obj >> 16); out[3] = (uint8_t)(obj >> 24);
            }
            tp = tpath;
            tp = append_str(tp, QA_IO_DIR "\\fun_sprite_objects_");
            tp = append_u32_pad6(tp, sim_tick);
            tp = append_str(tp, ".bin");
            *tp = '\0';
            tf = CreateFileA(tpath, GENERIC_WRITE, FILE_SHARE_READ, 0,
                             CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (tf != INVALID_HANDLE_VALUE) {
                WriteFile(tf, slot_bytes, sizeof(slot_bytes), &tw, 0);
                CloseHandle(tf);
            }
        }
    }
    static char line[512];
    char* q = line;
    q = append_str(q, "tick=");
    q = append_u32(q, sim_tick);
    q = append_str(q, " scene=");
    q = append_hex32(q, (uint32_t)(uintptr_t)scene);
    q = append_str(q, " objects=");
    q = append_u32(q, count);
    q = append_str(q, " records=");
    q = append_u32(q, record_count);
    q = append_str(q, " rng_state=");
    q = append_hex32(q, rd_u32((const uint8_t*)(uintptr_t)0x00470c4cU, 0U));
    {
        const uint32_t player_object = rd_u32(scene, 0x1a9a4U);
        q = append_str(q, " marker=");
        q = append_u32(q, rd_u32(scene, 0xded8U) & 0xffU);
        q = append_str(q, " selected=");
        q = append_u32(q, rd_u32(coord, 0x16314U) & 0xffU);
        q = append_str(q, " view=");
        q = append_u32(q, rd_u32(coord, 0x41480U) & 0xffU);
        q = append_str(q, " view_blend_alpha=");
        q = append_u32(q, rd_u32(coord, 0x41460U));
        q = append_str(q, " player_span_flag=");
        q = append_u32(q, player_object >= 0x00010000U &&
                                player_object < 0x7fff0000U
                            ? rd_u32((const uint8_t*)(uintptr_t)player_object,
                                     0x2d0U) & 0xffU
                            : 0xffffffffU);
    }
    *q++ = '\n';
    DWORD written = 0;
    WriteFile(hf, line, (DWORD)(q - line), &written, 0);
    {
        /* FUN_004215c0 composites the hidden-vehicle marker through
         * coord+0x15f78. FUN_00438970 walks polygon records at +0x18c and
         * FUN_00438b40 reads each vertex's 16.16 x at +0x0c and screen y at
         * +0x18. Keep this compact trace beside the full object dump so the
         * original marker orientation can be compared without inferring it
         * from a single blended frame. */
        const uint8_t* marker = coord + 0x15f78U;
        uint32_t polygon_count = rd_u32(marker, 0x254U);
        if (polygon_count > 16U) polygon_count = 16U;
        q = line;
        q = append_str(q, "marker_polygons=");
        q = append_u32(q, polygon_count);
        q = append_str(q, " alpha=");
        q = append_u32(q, rd_u32(marker, 0x380U));
        q = append_str(q, " colors=");
        q = append_hex32(q, rd_u32(marker, 0x1cU));
        q = append_str(q, ",");
        q = append_hex32(q, rd_u32(marker, 0x20U));
        q = append_str(q, ",");
        q = append_hex32(q, rd_u32(marker, 0x24U));
        *q++ = '\n';
        WriteFile(hf, line, (DWORD)(q - line), &written, 0);
        for (uint32_t poly = 0; poly < polygon_count; ++poly) {
            const uint8_t* record = marker + 0x18cU + poly * 20U;
            int32_t point_count = (int32_t)rd_i8(record, 16U);
            if (point_count < 0) point_count = 0;
            if (point_count > 4) point_count = 4;
            q = line;
            q = append_str(q, "marker_poly=");
            q = append_u32(q, poly);
            q = append_str(q, " points=");
            q = append_i32(q, point_count);
            *q++ = '\n';
            WriteFile(hf, line, (DWORD)(q - line), &written, 0);
            for (int32_t point = 0; point < point_count; ++point) {
                const uint32_t vertex_ptr = rd_u32(record, (uint32_t)point * 4U);
                if (vertex_ptr < 0x00010000U || vertex_ptr >= 0x7fff0000U) {
                    continue;
                }
                const uint8_t* vertex = (const uint8_t*)(uintptr_t)vertex_ptr;
                int16_t screen_y;
                memcpy(&screen_y, vertex + 0x18U, sizeof(screen_y));
                const int32_t x_16_16 = rd_i32(vertex, 0x0cU);
                q = line;
                q = append_str(q, "marker_vertex=");
                q = append_u32(q, poly);
                q = append_str(q, ",");
                q = append_i32(q, point);
                q = append_str(q, " ptr=");
                q = append_hex32(q, vertex_ptr);
                q = append_str(q, " x16=");
                q = append_i32(q, x_16_16);
                q = append_str(q, " x=");
                q = append_i32(q, x_16_16 >> 16);
                q = append_str(q, " y=");
                q = append_i32(q, screen_y);
                *q++ = '\n';
                WriteFile(hf, line, (DWORD)(q - line), &written, 0);
            }
        }
    }
    uint32_t atlas = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t ptr = rd_u32(scene, 0x1a9a4U + i * 4U);
        q = line;
        q = append_str(q, "obj");
        q = append_u32(q, i);
        q = append_str(q, " ptr=");
        q = append_hex32(q, ptr);
        *q++ = '\n';
        WriteFile(hf, line, (DWORD)(q - line), &written, 0);
        if (ptr < 0x00010000U || ptr >= 0x7fff0000U) continue;
        const uint8_t* obj = (const uint8_t*)(uintptr_t)ptr;
        for (uint32_t off = 0; off < 0x2e8U; off += 16U) {
            q = line;
            q = append_hex32(q, off);
            q = append_str(q, ":");
            for (uint32_t col = 0; col < 4U && off + col * 4U < 0x2e8U; ++col) {
                q = append_str(q, " ");
                q = append_hex32(q, rd_u32(obj, off + col * 4U));
            }
            *q++ = '\n';
            WriteFile(hf, line, (DWORD)(q - line), &written, 0);
        }
        static const uint32_t key_offs[5] = {0x3cU, 0x40U, 0x4cU, 0x50U, 0x14cU};
        for (uint32_t k = 0; k < 5U; ++k) {
            const uint32_t v = rd_u32(obj, key_offs[k]);
            q = line;
            q = append_str(q, "PTR +");
            q = append_hex32(q, key_offs[k]);
            q = append_str(q, " = ");
            q = append_hex32(q, v);
            *q++ = '\n';
            WriteFile(hf, line, (DWORD)(q - line), &written, 0);
            if (key_offs[k] == 0x14cU && atlas == 0U &&
                v >= 0x00010000U && v < 0x7fff0000U) {
                atlas = v;
            }
        }
        static const uint32_t frame_offs[4] = {0x3cU, 0x40U, 0x4cU, 0x50U};
        for (uint32_t k = 0; k < 4U; ++k) {
            const uint32_t v = rd_u32(obj, frame_offs[k]);
            if (v < 0x00010000U || v >= 0x7fff0000U) continue;
            char fpath[128];
            char* fp = fpath;
            fp = append_str(fp, QA_IO_DIR "\\scene_frame_");
            fp = append_u32_pad6(fp, sim_tick);
            fp = append_str(fp, "_");
            fp = append_u32(fp, i);
            fp = append_str(fp, "_");
            fp = append_u32(fp, k);
            fp = append_str(fp, ".bin");
            *fp = '\0';
            HANDLE ff = CreateFileA(fpath, GENERIC_WRITE, FILE_SHARE_READ, 0,
                                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (ff != INVALID_HANDLE_VALUE) {
                DWORD fw = 0;
                WriteFile(ff, (const void*)(uintptr_t)v, 0x4000U, &fw, 0);
                CloseHandle(ff);
            }
        }
    }
    CloseHandle(hf);
    {
        /* FUN_004215c0 passes coord+0x15f78 to FUN_00438970. The compositor
         * at that address consumes coord+0x41460 as an 8-bit blend amount.
         * Dump the coordinator-relative object, not scene+0x15f78. */
        char arrow_path[96];
        char* ap = arrow_path;
        ap = append_str(ap, QA_IO_DIR "\\coord_span_blend_object_");
        ap = append_u32_pad6(ap, sim_tick);
        ap = append_str(ap, ".bin");
        *ap = '\0';
        HANDLE arrow_file = CreateFileA(
            arrow_path, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL, 0);
        if (arrow_file != INVALID_HANDLE_VALUE) {
            DWORD arrow_written = 0;
            WriteFile(arrow_file, coord + 0x15f78U, 0x400U,
                      &arrow_written, 0);
            CloseHandle(arrow_file);
        }
    }
    {
        /* Type-0 record pool used by FUN_00423c50: scene+0xa54, stride 0x2c.
         * Dump a generous 256-record window so the active fireball/debris
         * records can be decoded without assuming the list count. */
        char rpath[96];
        char* rp = rpath;
        rp = append_str(rp, QA_IO_DIR "\\scene_records_");
        rp = append_u32_pad6(rp, sim_tick);
        rp = append_str(rp, ".bin");
        *rp = '\0';
        HANDLE rf = CreateFileA(rpath, GENERIC_WRITE, FILE_SHARE_READ, 0,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (rf != INVALID_HANDLE_VALUE) {
            DWORD rw = 0;
            WriteFile(rf, (const void*)(scene + 0xa54U), 256U * 0x2cU, &rw, 0);
            CloseHandle(rf);
        }

        /* Save the 56-byte particle slots beside the scene records. The record
         * pointer names particle+4, so copy from ptr-4 to include the slot's
         * type word as well as position, velocity, angles and angular velocity.
         * Each sparse entry is {record index, record pointer, particle[56]}. */
        {
            static uint8_t particle_states[256U * 64U];
            const uint8_t* records = scene + 0xa54U;
            uint32_t i;
            memset(particle_states, 0, sizeof(particle_states));
            /* scene+0xdedc is the type-0 submission count produced by
             * FUN_004106e0. Do not interpret stale records beyond that count
             * as pointers: a few unused slots can retain arbitrary bytes. */
            for (i = 0; i < record_count; ++i) {
                const uint8_t* rec = records + i * 0x2cU;
                const uint32_t ptr = rd_u32(rec, 0U);
                uint8_t* dst = particle_states + i * 64U;
                if (!ptr || !rd_u8(rec, 0x0eU) ||
                    ptr < 0x00010004U || ptr >= 0x7fff0000U) {
                    continue;
                }
                dst[0] = (uint8_t)i;
                dst[1] = (uint8_t)(i >> 8U);
                dst[2] = (uint8_t)(i >> 16U);
                dst[3] = (uint8_t)(i >> 24U);
                dst[4] = (uint8_t)ptr;
                dst[5] = (uint8_t)(ptr >> 8U);
                dst[6] = (uint8_t)(ptr >> 16U);
                dst[7] = (uint8_t)(ptr >> 24U);
                memcpy(dst + 8U, (const void*)(uintptr_t)(ptr - 4U), 56U);
            }
            pp = path;
            pp = append_str(pp, QA_IO_DIR "\\scene_particles_");
            pp = append_u32_pad6(pp, sim_tick);
            pp = append_str(pp, ".bin");
            *pp = '\0';
            HANDLE pf = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0,
                                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
            if (pf != INVALID_HANDLE_VALUE) {
                DWORD pw = 0;
                WriteFile(pf, particle_states, sizeof(particle_states), &pw, 0);
                CloseHandle(pf);
            }
        }
    }
    if (atlas != 0U) {
        pp = path;
        pp = append_str(pp, QA_IO_DIR "\\scene_atlas_");
        pp = append_u32_pad6(pp, sim_tick);
        pp = append_str(pp, ".bin");
        *pp = '\0';
        HANDLE af = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (af != INVALID_HANDLE_VALUE) {
            DWORD aw = 0;
            WriteFile(af, (const void*)(uintptr_t)atlas, 0x10000U, &aw, 0);
            CloseHandle(af);
        }
    }
    {
        static const uint32_t list_offsets[3] = {0x1ac04U, 0x1ac08U,
                                                 0x1ac0cU};
        char* np = path;
        np = append_str(np, QA_IO_DIR "\\scene_nodes_");
        np = append_u32_pad6(np, sim_tick);
        np = append_str(np, ".txt");
        *np = '\0';
        HANDLE nf = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (nf != INVALID_HANDLE_VALUE) {
            DWORD nw = 0;
            uint32_t list_index;
            for (list_index = 0; list_index < 3U; ++list_index) {
                uint32_t node = rd_u32(scene, list_offsets[list_index]);
                uint32_t node_index = 0;
                while (node >= 0x00010000U && node < 0x7fff0000U &&
                       node_index < 256U) {
                    const uint8_t* rec = (const uint8_t*)(uintptr_t)node;
                    const uint32_t next = rd_u32(rec, 0x10U);
                    const uint32_t object = rd_u32(rec, 0x14U);
                    uint32_t object_index = 0xffffffffU;
                    uint32_t oi;
                    for (oi = 0; oi < count; ++oi) {
                        if (rd_u32(scene, 0x1a9a4U + oi * 4U) == object) {
                            object_index = oi;
                            break;
                        }
                    }
                    q = line;
                    q = append_str(q, "list=");
                    q = append_u32(q, list_index);
                    q = append_str(q, " index=");
                    q = append_u32(q, node_index);
                    q = append_str(q, " node=");
                    q = append_hex32(q, node);
                    q = append_str(q, " next=");
                    q = append_hex32(q, next);
                    q = append_str(q, " type=");
                    q = append_u32(q, rd_u8(rec, 0x0dU));
                    q = append_str(q, " frame=");
                    q = append_u32(q, rd_u8(rec, 0x0cU));
                    q = append_str(q, " object=");
                    q = append_hex32(q, object);
                    q = append_str(q, " object_index=");
                    q = append_u32(q, object_index);
                    q = append_str(q, " xy=");
                    q = append_hex32(q, rd_u32(rec, 0x04U));
                    q = append_str(q, " angles=");
                    q = append_hex32(q, rd_u32(rec, 0x18U));
                    q = append_str(q, " angle_bytes=");
                    q = append_hex32(q, rd_u32(rec, 0x1eU));
                    q = append_str(q, " flags=");
                    q = append_hex32(q, rd_u32(rec, 0x28U));
                    *q++ = '\n';
                    WriteFile(nf, line, (DWORD)(q - line), &nw, 0);
                    if (next == node) break;
                    node = next;
                    ++node_index;
                }
            }
            CloseHandle(nf);
        }
    }
}

/* Post-HUD unlock of the full back buffer (call at 0x43d45e inside
 * FUN_0043c390, after all HUD sprites are composed). Captures the complete
 * 640x480 presentation; the pre-HUD hook above keeps the 640x460 scene. */
static void __fastcall hook_hud_unlock(void* ddraw_mgr, uint32_t unused_edx, uint16_t** pp_pixels) {
    (void)unused_edx;
    if (g_pending_frame_sim_tick != 0xFFFFFFFFU && pp_pixels && *pp_pixels) {
        static int logged_first_full_frame = 0;
        const uint8_t* mgr = (const uint8_t*)ddraw_mgr;
        const uint32_t width = rd_u32(mgr, 0x358U);
        const uint32_t height = rd_u32(mgr, 0x35CU);
        /* FUN_0043c390's lock out-params are {pixels, lock-flag}; the DDraw
         * surface descriptor reports a 1280-byte pitch for the 640-px 16-bit
         * back buffer (wine ddraw trace), i.e. stride_words == width. */
        write_rgb565_ppm_full(g_pending_frame_sim_tick, *pp_pixels, width,
                              width, height);
        if (!logged_first_full_frame) {
            logged_first_full_frame = 1;
            write_log_line("INFO post-HUD 640x480 frame capture active");
        }
        /* Optional HUD-object dump for reverse engineering (ignored path). */
        if (g_race_coord && g_dumped_hud == 0U) {
            g_dumped_hud = 1U;
            dump_hud_object(g_race_coord, g_pending_frame_sim_tick);
        }
        if (g_scene_dump && g_race_coord) {
            static uint32_t last_scene_dump_tick = 0xFFFFFFFFU;
            if (g_pending_frame_sim_tick != last_scene_dump_tick) {
                last_scene_dump_tick = g_pending_frame_sim_tick;
                dump_scene_objects(g_race_coord, g_pending_frame_sim_tick);
            }
        }
    }
    fn_scene_unlock_t real_fn = (fn_scene_unlock_t)(uintptr_t)TARGET_HUD_UNLOCK;
    real_fn(ddraw_mgr, pp_pixels);
}

/* ---------------- Minimal DirectInput COM Implementation ---------------- */

#ifdef MCR_QA_PAIRED
#include "qa_lan.h"
#endif

static HRESULT __stdcall kbd_QueryInterface(void* self, const void* riid, void** ppv) {
    (void)self; (void)riid;
    if (ppv) *ppv = 0;
    return E_NOINTERFACE;
}
static DWORD __stdcall kbd_AddRef(void* self) { (void)self; return 1U; }
static DWORD __stdcall kbd_Release(void* self) { (void)self; return 0U; }
static HRESULT __stdcall kbd_GetCapabilities(void* self, void* caps) { (void)self; (void)caps; return E_NOTIMPL; }
static HRESULT __stdcall kbd_EnumObjects(void* self, void* cb, void* ctx, DWORD fl) { (void)self; (void)cb; (void)ctx; (void)fl; return DI_OK; }
static HRESULT __stdcall kbd_GetProperty(void* self, const void* g, void* p) { (void)self; (void)g; (void)p; return E_NOTIMPL; }
static HRESULT __stdcall kbd_SetProperty(void* self, const void* g, const void* p) { (void)self; (void)g; (void)p; return DI_OK; }
static HRESULT __stdcall kbd_Acquire(void* self) { (void)self; return DI_OK; }
static HRESULT __stdcall kbd_Unacquire(void* self) { (void)self; return DI_OK; }

static HRESULT __stdcall kbd_GetDeviceState(void* self, DWORD cbData, void* lpvData) {
    (void)self;
    if (!lpvData) return E_POINTER;
    memset(lpvData, 0, (unsigned int)cbData);
    if (cbData < 256U) return DI_OK;

    uint8_t* keys = (uint8_t*)lpvData;
#ifdef MCR_QA_PAIRED
    paired_keys(keys);
    return DI_OK;
#endif
    if (!g_in_race) {
        /* Forward navigation keys from X11 while navigating intro/menus. */
        if (GetAsyncKeyState(0x0D) & 0x8000) keys[DIK_RETURN] = 0x80U;
        if (GetAsyncKeyState(0x1B) & 0x8000) keys[DIK_ESCAPE] = 0x80U;
        if (GetAsyncKeyState(0x20) & 0x8000) keys[DIK_SPACE]  = 0x80U;
        if (g_menu_keys) {
            /* MENU_KEYS=1: let a binding capture see the two keys QA binds. */
            if (GetAsyncKeyState('Q') & 0x8000) keys[DIK_Q] = 0x80U;
            if (GetAsyncKeyState('W') & 0x8000) keys[DIK_W] = 0x80U;
        }
        return DI_OK;
    }

    if (is_countdown_frozen(g_race_coord)) return DI_OK;

    ++oracle_polls;
    uint16_t mask = current_active_mask();
    if (mask & QA_KEY_EXTRA) keys[g_fun_extra_dik & 0xFFU] = 0x80U;
    if (mask & QA_KEY_UP)    keys[DIK_UP]    = 0x80U;
    if (mask & QA_KEY_DOWN)  keys[DIK_DOWN]  = 0x80U;
    if (mask & QA_KEY_LEFT)  keys[DIK_LEFT]  = 0x80U;
    if (mask & QA_KEY_RIGHT) keys[DIK_RIGHT] = 0x80U;
    if (mask & QA_KEY_SPACE) keys[DIK_SPACE] = 0x80U;
    if (mask & QA_KEY_R)     keys[DIK_R]     = 0x80U;
    if (mask & QA_KEY_FRONT1) keys[DIK_LCONTROL] = 0x80U;
    if (mask & QA_KEY_REAR) keys[DIK_LMENU] = 0x80U;

    /* Driver 1 scripted input (P1KEY spans, batch or FUN_P1_INPUT_SCRIPT=1 in
     * interactive mode). It uses keys that driver 0 never reads, so the two
     * drivers can be steered independently. */
    if (g_mode == QA_MODE_BATCH || (g_mode == QA_MODE_INTERACTIVE && g_fun_p1_input_script)) {
        uint8_t p1 = lookup_p1_key_mask(g_sim_ticks);
        if (p1 & QA_KEY_UP)    keys[DIK_W] = 0x80U;
        if (p1 & QA_KEY_DOWN)  keys[DIK_S] = 0x80U;
        if (p1 & QA_KEY_LEFT)  keys[DIK_A] = 0x80U;
        if (p1 & QA_KEY_RIGHT) keys[DIK_D] = 0x80U;
        if (p1 & QA_KEY_FRONT1) keys[DIK_Z] = 0x80U;
        if (p1 & QA_KEY_REAR)   keys[DIK_X] = 0x80U;
    }

    /* Driver 2 scripted input (P2KEY spans, batch mode only): the seeded I/J/K/L steering,
     * U front 1 and O rear of the three-driver route. Codes the other drivers do not read. */
    if (g_mode == QA_MODE_BATCH) {
        uint8_t p2 = lookup_p2_key_mask(g_sim_ticks);
        if (p2 & QA_KEY_UP)    keys[DIK_I] = 0x80U;
        if (p2 & QA_KEY_DOWN)  keys[DIK_K] = 0x80U;
        if (p2 & QA_KEY_LEFT)  keys[DIK_J] = 0x80U;
        if (p2 & QA_KEY_RIGHT) keys[DIK_L] = 0x80U;
        if (p2 & QA_KEY_FRONT1) keys[DIK_U] = 0x80U;
        if (p2 & QA_KEY_REAR)   keys[DIK_O] = 0x80U;
    }
    return DI_OK;
}

static HRESULT __stdcall kbd_GetDeviceData(void* s, DWORD a, void* b, DWORD* c, DWORD d) {
    (void)s; (void)a; (void)b; (void)d;
    if (c) *c = 0U;
    return DI_OK;
}
static HRESULT __stdcall kbd_SetDataFormat(void* s, const void* fmt) { (void)s; (void)fmt; return DI_OK; }
static HRESULT __stdcall kbd_SetEventNotification(void* s, HANDLE h) { (void)s; (void)h; return DI_OK; }
static HRESULT __stdcall kbd_SetCooperativeLevel(void* s, HWND h, DWORD fl) { (void)s; (void)h; (void)fl; return DI_OK; }
static HRESULT __stdcall kbd_GetObjectInfo(void* s, void* a, DWORD b, DWORD c) { (void)s; (void)a; (void)b; (void)c; return E_NOTIMPL; }
static HRESULT __stdcall kbd_GetDeviceInfo(void* s, void* a) { (void)s; (void)a; return E_NOTIMPL; }
static HRESULT __stdcall kbd_RunControlPanel(void* s, HWND h, DWORD fl) { (void)s; (void)h; (void)fl; return DI_OK; }
static HRESULT __stdcall kbd_Initialize(void* s, HINSTANCE h, DWORD v, const void* g) { (void)s; (void)h; (void)v; (void)g; return DI_OK; }

static void* const g_kbd_vtbl[18] = {
    (void*)kbd_QueryInterface,
    (void*)kbd_AddRef,
    (void*)kbd_Release,
    (void*)kbd_GetCapabilities,
    (void*)kbd_EnumObjects,
    (void*)kbd_GetProperty,
    (void*)kbd_SetProperty,
    (void*)kbd_Acquire,
    (void*)kbd_Unacquire,
    (void*)kbd_GetDeviceState,
    (void*)kbd_GetDeviceData,
    (void*)kbd_SetDataFormat,
    (void*)kbd_SetEventNotification,
    (void*)kbd_SetCooperativeLevel,
    (void*)kbd_GetObjectInfo,
    (void*)kbd_GetDeviceInfo,
    (void*)kbd_RunControlPanel,
    (void*)kbd_Initialize,
};

typedef struct FakeComObj {
    void* const* lpVtbl;
} FakeComObj;

static FakeComObj g_kbd_obj = { g_kbd_vtbl };

static HRESULT __stdcall di_QueryInterface(void* self, const void* riid, void** ppv) {
    (void)self; (void)riid;
    if (ppv) *ppv = 0;
    return E_NOINTERFACE;
}
static DWORD __stdcall di_AddRef(void* self) { (void)self; return 1U; }
static DWORD __stdcall di_Release(void* self) { (void)self; return 0U; }
static HRESULT __stdcall di_CreateDevice(void* self, const void* rguid, void** lplpDevice, void* pUnkOuter) {
    (void)self; (void)rguid; (void)pUnkOuter;
    if (!lplpDevice) return E_POINTER;
    *lplpDevice = &g_kbd_obj;
    return DI_OK;
}
static HRESULT __stdcall di_EnumDevices(void* self, DWORD devType, void* cb, void* ctx, DWORD fl) {
    (void)self; (void)devType; (void)cb; (void)ctx; (void)fl;
    /* Intentionally enumerate 0 joysticks so only deterministic keyboard drives input. */
    return DI_OK;
}
static HRESULT __stdcall di_GetDeviceStatus(void* self, const void* rguid) {
    (void)self; (void)rguid;
    /* 0x42a71d checks GetDeviceStatus(GUID_SysKeyboard) == 0 before CreateDevice. */
    return DI_OK;
}
static HRESULT __stdcall di_RunControlPanel(void* self, HWND h, DWORD fl) { (void)self; (void)h; (void)fl; return DI_OK; }
static HRESULT __stdcall di_Initialize(void* self, HINSTANCE h, DWORD v) { (void)self; (void)h; (void)v; return DI_OK; }

static void* const g_di_vtbl[8] = {
    (void*)di_QueryInterface,
    (void*)di_AddRef,
    (void*)di_Release,
    (void*)di_CreateDevice,
    (void*)di_EnumDevices,
    (void*)di_GetDeviceStatus,
    (void*)di_RunControlPanel,
    (void*)di_Initialize,
};

static FakeComObj g_di_obj = { g_di_vtbl };

HRESULT __stdcall DirectInputCreateA(HINSTANCE hinst, DWORD dwVersion, void** lplpDirectInput, void* punkOuter) {
    (void)hinst; (void)dwVersion; (void)punkOuter;
    if (!lplpDirectInput) return E_POINTER;
    *lplpDirectInput = &g_di_obj;
    return DI_OK;
}

BOOL __stdcall DllMainCRTStartup(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    (void)lpvReserved;
    if (fdwReason == 1U) {
        DisableThreadLibraryCalls(hinstDLL);
#ifdef MCR_QA_PAIRED
        return paired_install();
#endif
        load_config_file();
        if (g_mode != QA_MODE_DISABLED) {
            install_hooks_fail_closed();
        }
    }
    return TRUE;
}
