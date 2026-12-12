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
    const char *boards[] = {"giulia", "redwood", "qemu-virt", "unknown", "giulia-pro"};
    for (unsigned b = 0; b < sizeof(boards) / sizeof(boards[0]); b++) {
        for (int value = -1; value <= 2; value++) {
            reset_common("giulia-buttons", boards[b]);
            gbtn_phase = GBTN_PHASE_IDLE;
            arg("buttons", 1); /* A generic Redwood option cannot enable SPMI. */
            if (value >= 0) {
                arg("ace5_buttons", (uint32_t)value);
            }
            giulia_buttons_init();
            giulia_buttons_init();
            if (b == 0 && value == 1) {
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
    puts("PASS: giulia buttons board, opt-in and one-shot guard");
    return 0;
}
