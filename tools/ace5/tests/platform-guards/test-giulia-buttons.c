#include "common.h"

enum { GBTN_PHASE_IDLE = 0, GBTN_PHASE_RUN = 1, GBTN_PHASE_OFF = 2 };
static unsigned gbtn_phase;
static void giulia_buttons_thread(void *context, int result)
{
    (void)context;
    (void)result;
    CHECK(false); /* No driver thread may run in this host test. */
}

#include "giulia-buttons-init.inc"

int main(void)
{
    /* board index 0 = giulia (ace5_buttons), 1 = pineapple (pineapple_buttons).
     * Other boards must refuse regardless of either opt-in. */
    const char *boards[] = {"giulia", "pineapple", "redwood", "qemu-virt", "unknown", "giulia-pro"};
    for (unsigned b = 0; b < sizeof(boards) / sizeof(boards[0]); b++) {
        for (int value = -1; value <= 2; value++) {
            reset_common("giulia-buttons", boards[b]);
            gbtn_phase = GBTN_PHASE_IDLE;
            arg("buttons", 1); /* A generic Redwood option cannot enable SPMI. */
            if (value >= 0) {
                arg("ace5_buttons", (uint32_t)value);
                arg("pineapple_buttons", (uint32_t)value);
            }
            giulia_buttons_init();
            giulia_buttons_init();
            bool enabled = (b == 0 || b == 1) && value == 1;
            if (enabled) {
                CHECK(gbtn_phase == GBTN_PHASE_RUN);
                CHECK(calls.threads == 1 && calls.dealloc == 1);
                gbtn_phase = GBTN_PHASE_OFF;
                giulia_buttons_init();
                CHECK(gbtn_phase == GBTN_PHASE_OFF && calls.threads == 1);
            } else {
                CHECK(gbtn_phase == GBTN_PHASE_IDLE);
                expect_idle();
            }
        }
    }
    /* Cross-check: on giulia only ace5_buttons enables it; on pineapple only
     * pineapple_buttons enables it. The two opt-ins must not leak across boards. */
    reset_common("giulia-buttons", "giulia");
    gbtn_phase = GBTN_PHASE_IDLE;
    arg("pineapple_buttons", 1);
    giulia_buttons_init();
    CHECK(gbtn_phase == GBTN_PHASE_IDLE);
    reset_common("giulia-buttons", "pineapple");
    gbtn_phase = GBTN_PHASE_IDLE;
    arg("ace5_buttons", 1);
    giulia_buttons_init();
    CHECK(gbtn_phase == GBTN_PHASE_IDLE);
    puts("PASS: giulia/pineapple buttons board, opt-in and one-shot guard");
    return 0;
}
