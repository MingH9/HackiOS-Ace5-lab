/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * OnePlus Ace 5 (giulia / SM8650) physical buttons driver.
 * Explicit ace5_buttons=1 opt-in, strictly gated to HACKIOS_PLATFORM_GIULIA.
 *
 * GT5 Pro (pineapple / SM8650) port: the SPMI v7 arbiter, PON PPID 0x013
 * (pwrkey irq7 / resin irq6) and PM8550 GPIO6 (PPID 0x18d) are identical in
 * the pineapple device tree, verified from rmx3888.dtb (spmi@c42d000:
 * core=0xc400000, obsrw=0xc440000). The GIULIA path and its opt-in are left
 * byte-for-byte unchanged; pineapple uses its own pineapple_buttons=1 opt-in.
 *
 * Reads PON (power, volume up) and PMIC GPIO6 (volume down) via SPMI v7
 * observer channels only (no PMIC writes) and posts REDWOOD_BUTTON_DOWN/UP
 * records to /dev/redwood-touch -> userland inject.c HID bridge.
 */
#include <kern/clock.h>
#include <kern/thread.h>
#include <libkern/libkern.h>
#include <mach/mach_types.h>
#include <pexpert/pexpert.h>
#include <sys/hackios_platform.h>
#include <sys/redwood_input.h>
#include <sys/systm.h>
#include "giulia_buttons_hw.h"

extern vm_offset_t ml_io_map(vm_offset_t phys_addr, vm_size_t size);
extern kern_return_t thread_terminate(thread_t thread);

#define GBTN_POLL_MS 16u

enum { GBTN_PHASE_IDLE = 0, GBTN_PHASE_RUN = 1, GBTN_PHASE_OFF = 2 };

struct gbtn_state {
	vm_offset_t core;
	vm_offset_t observer;
	struct gbtn_hw hw;
	struct gbtn_filter filter;
	uint64_t reads;
	uint64_t failed;
	uint32_t presses[3];
};

static unsigned gbtn_phase = GBTN_PHASE_IDLE;
static struct gbtn_state gbtn;

static const char *gbtn_names[3] = { "power", "volume up", "volume down" };
static const uint32_t gbtn_records[3] = {
	REDWOOD_BUTTON_LOCK,
	REDWOOD_BUTTON_VOLUME_UP,
	REDWOOD_BUTTON_VOLUME_DOWN,
};

static uint32_t
gbtn_mmio_read(void *ctx, unsigned space, unsigned offset)
{
	struct gbtn_state *st = (struct gbtn_state *)ctx;
	vm_offset_t base = (space == GBTN_SPACE_CORE) ? st->core : st->observer;
	uint32_t val = *(volatile uint32_t *)(base + offset);
#if defined(__aarch64__)
	__asm__ volatile("dsb sy" ::: "memory");
#endif
	return val;
}

static void
gbtn_mmio_write(void *ctx, unsigned space, unsigned offset, uint32_t value)
{
	struct gbtn_state *st = (struct gbtn_state *)ctx;
	vm_offset_t base = (space == GBTN_SPACE_CORE) ? st->core : st->observer;
	*(volatile uint32_t *)(base + offset) = value;
#if defined(__aarch64__)
	__asm__ volatile("dsb sy" ::: "memory");
#endif
}

static void
gbtn_mmio_delay(void *ctx __unused, unsigned us)
{
	delay(us);
}

static uint64_t
gbtn_now_ms(void)
{
	uint64_t ns = 0;
	absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
	return ns / NSEC_PER_MSEC;
}

static void
gbtn_release_on_fault(unsigned failures)
{
	unsigned release = gbtn_filter_fault(&gbtn.filter, failures, gbtn_now_ms());
	for (unsigned k = 0; k < 3; k++) {
		if (release & (1u << k)) {
			printf("giulia-buttons: %s forced release after input loss\n", gbtn_names[k]);
			redwood_touch_post(REDWOOD_BUTTON_UP, gbtn_records[k], 0, 0);
		}
	}
}

static void
giulia_buttons_thread(__unused void *parameter, __unused wait_result_t result)
{
	const struct gbtn_io io = {
		.context = &gbtn,
		.read = gbtn_mmio_read,
		.write = gbtn_mmio_write,
		.delay_us = gbtn_mmio_delay,
	};
	unsigned pon_sts = 0, gpio_sts = 0;
	unsigned failures = 0;
	int err;

	if (__atomic_load_n(&gbtn_phase, __ATOMIC_ACQUIRE) != GBTN_PHASE_RUN) {
		goto out;
	}
	gbtn.core = ml_io_map(GBTN_SPMI_CORE_PA, GBTN_SPMI_CORE_SIZE);
	gbtn.observer = ml_io_map(GBTN_SPMI_OBSERVER_PA, GBTN_SPMI_OBSERVER_SIZE);
	if (gbtn.core == 0 || gbtn.observer == 0) {
		printf("giulia-buttons: failed to map SPMI arbiter\n");
		goto out;
	}
	err = gbtn_resolve(&io, &gbtn.hw);
	if (err != GBTN_OK) {
		printf("giulia-buttons: resolve failed err=%d version=%#x\n", err, gbtn.hw.version);
		goto out;
	}
	err = gbtn_identify(&io, &gbtn.hw);
	if (err != GBTN_OK) {
		printf("giulia-buttons: identify failed err=%d status=%#x\n", err, gbtn.hw.status);
		goto out;
	}
	err = gbtn_read(&io, &gbtn.hw, &gbtn.hw.pon, GBTN_REG_RT_STS, &pon_sts);
	if (err == GBTN_OK) {
		err = gbtn_read(&io, &gbtn.hw, &gbtn.hw.gpio, GBTN_REG_RT_STS, &gpio_sts);
	}
	if (err != GBTN_OK) {
		printf("giulia-buttons: initial read failed err=%d status=%#x\n", err, gbtn.hw.status);
		goto out;
	}
	gbtn_filter_init(&gbtn.filter, gbtn_decode(pon_sts, gpio_sts), gbtn_now_ms());
	printf("giulia-buttons: ready version=%#x pon_apid=%u gpio_apid=%u initial_pon=%#x initial_gpio=%#x live=%#x\n",
	    gbtn.hw.version, gbtn.hw.pon.apid, gbtn.hw.gpio.apid, pon_sts, gpio_sts, gbtn.filter.live);

	for (unsigned tick = 1; __atomic_load_n(&gbtn_phase, __ATOMIC_ACQUIRE) == GBTN_PHASE_RUN; tick++) {
		int e1 = gbtn_read(&io, &gbtn.hw, &gbtn.hw.pon, GBTN_REG_RT_STS, &pon_sts);
		int e2 = (e1 == GBTN_OK) ? gbtn_read(&io, &gbtn.hw, &gbtn.hw.gpio, GBTN_REG_RT_STS, &gpio_sts) : e1;
		gbtn.reads++;
		if (e2 == GBTN_OK) {
			failures = 0;
			unsigned raw = gbtn_decode(pon_sts, gpio_sts);
			unsigned changed = gbtn_filter_sample(&gbtn.filter, raw, gbtn_now_ms());
			for (unsigned k = 0; k < 3; k++) {
				unsigned bit = 1u << k;
				if (!(changed & bit)) {
					continue;
				}
				bool down = (gbtn.filter.stable & bit) != 0;
				if (down) {
					gbtn.filter.delivered |= bit;
					gbtn.presses[k]++;
				} else {
					gbtn.filter.delivered &= ~bit;
				}
				printf("giulia-buttons: %s %s\n", gbtn_names[k], down ? "PRESSED" : "released");
				redwood_touch_post(down ? REDWOOD_BUTTON_DOWN : REDWOOD_BUTTON_UP, gbtn_records[k], 0, 0);
			}
		} else {
			gbtn.failed++;
			gbtn_release_on_fault(++failures);
			if (gbtn.failed <= 8) {
				printf("giulia-buttons: read error=%d status=%#x\n", e2, gbtn.hw.status);
			}
			/* A remapped channel or an outstanding command is unsafe to retry. */
			if (e2 == GBTN_ERR_CHANGED || e2 == GBTN_ERR_TIMEOUT) {
				printf("giulia-buttons: observer stopped err=%d\n", e2);
				break;
			}
			if (failures >= 1000 || (gbtn.failed >= 1000 && gbtn.failed * 2 > gbtn.reads)) {
				printf("giulia-buttons: too many read errors (%llu/%llu), stopping\n",
				    gbtn.failed, gbtn.reads);
				break;
			}
		}
		if (tick % (60u * 1000u / GBTN_POLL_MS) == 0) {
			printf("giulia-buttons: presses power=%u volup=%u voldown=%u reads=%llu failed=%llu\n",
			    gbtn.presses[0], gbtn.presses[1], gbtn.presses[2], gbtn.reads, gbtn.failed);
		}
		delay_for_interval(GBTN_POLL_MS, NSEC_PER_MSEC);
	}

out:
	gbtn_release_on_fault(GBTN_RELEASE_FAILURES);
	__atomic_store_n(&gbtn_phase, GBTN_PHASE_OFF, __ATOMIC_RELEASE);
	thread_terminate(current_thread());
}

void
giulia_buttons_init(void)
{
	uint32_t enabled = 0;
	thread_t thread;
	unsigned expected = GBTN_PHASE_IDLE;
	enum hackios_platform platform = hackios_platform();

	/* GIULIA keeps its original opt-in and behaviour untouched. */
	if (platform == HACKIOS_PLATFORM_GIULIA) {
		if (!PE_parse_boot_argn("ace5_buttons", &enabled, sizeof(enabled)) || enabled != 1) {
			return;
		}
	} else if (platform == HACKIOS_PLATFORM_PINEAPPLE) {
		/* GT5 Pro: separate opt-in so ace5_buttons cannot enable it by accident.
		 * SPMI/PON/GPIO addresses are identical (verified from rmx3888.dtb). */
		if (!PE_parse_boot_argn("pineapple_buttons", &enabled, sizeof(enabled)) || enabled != 1) {
			return;
		}
		printf("giulia-buttons: pineapple opt-in; SPMI core=%#x observer=%#x (from DT)\n",
		    GBTN_SPMI_CORE_PA, GBTN_SPMI_OBSERVER_PA);
	} else {
		printf("giulia-buttons: refusing button probe on this platform\n");
		return;
	}
	if (!__atomic_compare_exchange_n(&gbtn_phase, &expected, GBTN_PHASE_RUN, false,
	    __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
		return;
	}
	if (kernel_thread_start(giulia_buttons_thread, NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
	} else {
		__atomic_store_n(&gbtn_phase, GBTN_PHASE_IDLE, __ATOMIC_RELEASE);
	}
}
