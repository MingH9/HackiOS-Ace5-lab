/* Host ASan/UBSan regressions for Ace 5 SM8650 SPMI v7 observer-only buttons. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../xnu/files/bsd/dev/giulia_buttons_hw.h"

struct fake_spmi {
	uint32_t version;
	uint32_t features;
	uint32_t map[1024];
	uint8_t pon_regs[256];
	uint8_t gpio_regs[256];
	unsigned pon_apid;
	unsigned gpio_apid;
	uint32_t force_status;
	unsigned timeout_reads;
	unsigned cmd_writes;
	uint32_t last_cmd;
	uint32_t last_data;
	uint32_t last_status;
};

static uint32_t
fake_read(void *ctx, unsigned space, unsigned offset)
{
	struct fake_spmi *s = (struct fake_spmi *)ctx;
	if (space == GBTN_SPACE_CORE) {
		if (offset == 0) {
			return s->version;
		}
		if (offset == 4) {
			return s->features;
		}
		if (offset >= 0x2000u && offset < 0x2000u + 4u * 1024u) {
			return s->map[(offset - 0x2000u) / 4u];
		}
		return 0xffffffffu;
	}
	unsigned apid = offset / 0x20u;
	unsigned reg = offset % 0x20u;
	if (reg == 8u) {
		if (s->timeout_reads > 0) {
			s->timeout_reads--;
			return 0u;
		}
		return s->force_status ? s->force_status : s->last_status;
	}
	if (reg == 0x18u) {
		(void)apid;
		return s->last_data;
	}
	return 0xffffffffu;
}

static void
fake_write(void *ctx, unsigned space, unsigned offset, uint32_t value)
{
	struct fake_spmi *s = (struct fake_spmi *)ctx;
	/* Driver must NEVER write to core space or anything other than observer cmd offset 0. */
	assert(space == GBTN_SPACE_OBSERVER);
	assert((offset % 0x20u) == 0u);
	assert((value & 0xff00000fu) == 0x08000000u);
	unsigned apid = offset / 0x20u;
	unsigned reg_off = (value >> 4) & 0xffu;
	s->cmd_writes++;
	s->last_cmd = value;
	if (apid == s->pon_apid) {
		s->last_data = s->pon_regs[reg_off];
		s->last_status = 1u;
	} else if (apid == s->gpio_apid) {
		s->last_data = s->gpio_regs[reg_off];
		s->last_status = 1u;
	} else {
		s->last_status = 2u;
	}
}

static void
fake_delay(void *ctx, unsigned us)
{
	(void)ctx;
	assert(us == 1u);
}

static void
init_fake(struct fake_spmi *s)
{
	memset(s, 0, sizeof(*s));
	s->version = 0x70010000u;
	s->features = 0x80060380u; /* 896 channels */
	s->pon_apid = 533;
	s->gpio_apid = 559;
	s->map[s->pon_apid] = 0x01001300u;
	s->map[s->gpio_apid] = 0x01018d00u;
	s->pon_regs[GBTN_REG_TYPE] = 0x01;
	s->pon_regs[GBTN_REG_SUBTYPE] = 0x09;
	s->pon_regs[GBTN_REG_RT_STS] = 0x10;
	s->gpio_regs[GBTN_REG_TYPE] = 0x10;
	s->gpio_regs[GBTN_REG_SUBTYPE] = 0x13;
	s->gpio_regs[GBTN_REG_RT_STS] = 0x01;
}

int
main(void)
{
	struct fake_spmi spmi;
	struct gbtn_hw hw;
	const struct gbtn_io io = { &spmi, fake_read, fake_write, fake_delay };
	unsigned val = 0;

	/* 1. Happy path resolve + identify + read. */
	init_fake(&spmi);
	memset(&hw, 0, sizeof(hw));
	assert(gbtn_resolve(&io, &hw) == GBTN_OK);
	assert(hw.pon.apid == 533 && hw.gpio.apid == 559);
	assert(gbtn_identify(&io, &hw) == GBTN_OK);
	assert(gbtn_read(&io, &hw, &hw.pon, GBTN_REG_RT_STS, &val) == GBTN_OK && val == 0x10);
	assert(gbtn_read(&io, &hw, &hw.gpio, GBTN_REG_RT_STS, &val) == GBTN_OK && val == 0x01);

	/* 2. Reject non-v7 arbiter and duplicate/missing PPIDs. */
	init_fake(&spmi);
	spmi.version = 0x50000000u;
	assert(gbtn_resolve(&io, &hw) == GBTN_ERR_VERSION);

	init_fake(&spmi);
	spmi.map[10] = 0x01001300u; /* duplicate PON */
	assert(gbtn_resolve(&io, &hw) == GBTN_ERR_CHANNEL);

	init_fake(&spmi);
	spmi.map[spmi.gpio_apid] = 0; /* missing GPIO6 */
	assert(gbtn_resolve(&io, &hw) == GBTN_ERR_CHANNEL);

	/* 3. Detect mapping change before observer read. */
	init_fake(&spmi);
	assert(gbtn_resolve(&io, &hw) == GBTN_OK);
	spmi.map[spmi.pon_apid] = 0x01001400u;
	assert(gbtn_read(&io, &hw, &hw.pon, GBTN_REG_RT_STS, &val) == GBTN_ERR_CHANGED);

	/* 4. Detect wrong peripheral identity, IO error, and timeout. */
	init_fake(&spmi);
	spmi.gpio_regs[GBTN_REG_SUBTYPE] = 0x10;
	assert(gbtn_resolve(&io, &hw) == GBTN_OK);
	assert(gbtn_identify(&io, &hw) == GBTN_ERR_IDENTITY);

	init_fake(&spmi);
	assert(gbtn_resolve(&io, &hw) == GBTN_OK);
	spmi.force_status = 0x04u; /* denied */
	assert(gbtn_read(&io, &hw, &hw.pon, GBTN_REG_RT_STS, &val) == GBTN_ERR_IO);

	init_fake(&spmi);
	assert(gbtn_resolve(&io, &hw) == GBTN_OK);
	spmi.timeout_reads = 2000;
	assert(gbtn_read(&io, &hw, &hw.pon, GBTN_REG_RT_STS, &val) == GBTN_ERR_TIMEOUT);

	/* 5. Ace 5 hardware state decode (verified against sm8650-keys.json). */
	assert(gbtn_decode(0x10, 0x01) == 0u);
	assert(gbtn_decode(0x90, 0x01) == GBTN_BIT_POWER);
	assert(gbtn_decode(0x50, 0x01) == GBTN_BIT_VOL_UP);
	assert(gbtn_decode(0x10, 0x00) == GBTN_BIT_VOL_DOWN);
	assert(gbtn_decode(0xd0, 0x00) == (GBTN_BIT_POWER | GBTN_BIT_VOL_UP | GBTN_BIT_VOL_DOWN));

	/* 6. Debounce (40ms) and initial-held release guard. */
	struct gbtn_filter f;
	gbtn_filter_init(&f, GBTN_BIT_VOL_DOWN, 100);
	assert(f.live == (GBTN_BIT_POWER | GBTN_BIT_VOL_UP));
	/* Vol down held at boot must not fire even after 100ms. */
	assert(gbtn_filter_sample(&f, GBTN_BIT_VOL_DOWN, 200) == 0u);
	/* Glitch on power (< 40ms) must not fire. */
	assert(gbtn_filter_sample(&f, GBTN_BIT_VOL_DOWN | GBTN_BIT_POWER, 210) == 0u);
	assert(gbtn_filter_sample(&f, GBTN_BIT_VOL_DOWN, 230) == 0u);
	/* Sustained power press (>= 40ms) fires once. */
	assert(gbtn_filter_sample(&f, GBTN_BIT_VOL_DOWN | GBTN_BIT_POWER, 300) == 0u);
	assert(gbtn_filter_sample(&f, GBTN_BIT_VOL_DOWN | GBTN_BIT_POWER, 340) == GBTN_BIT_POWER);
	f.delivered |= GBTN_BIT_POWER;
	assert(gbtn_filter_sample(&f, GBTN_BIT_VOL_DOWN | GBTN_BIT_POWER, 380) == 0u);
	/* Releasing vol down for 40ms makes it live without firing a spurious release. */
	assert(gbtn_filter_sample(&f, GBTN_BIT_POWER, 400) == 0u);
	assert(gbtn_filter_sample(&f, GBTN_BIT_POWER, 440) == 0u);
	assert((f.live & GBTN_BIT_VOL_DOWN) != 0u);
	/* Subsequent vol down press fires cleanly. */
	assert(gbtn_filter_sample(&f, GBTN_BIT_POWER | GBTN_BIT_VOL_DOWN, 500) == 0u);
	assert(gbtn_filter_sample(&f, GBTN_BIT_POWER | GBTN_BIT_VOL_DOWN, 540) == GBTN_BIT_VOL_DOWN);

	/* Failed reads break debounce, even if the next raw sample agrees. */
	gbtn_filter_init(&f, 0, 0);
	unsigned pair = GBTN_BIT_POWER | GBTN_BIT_VOL_UP;
	assert(gbtn_filter_sample(&f, pair, 10) == 0);
	assert(gbtn_filter_fault(&f, 1, 40) == 0);
	assert(gbtn_filter_sample(&f, pair, 60) == 0);
	assert(gbtn_filter_sample(&f, pair, 100) == pair);
	f.delivered = pair;
	/* Preserve the hold on an isolated error, release once on input loss. */
	assert(gbtn_filter_fault(&f, 1, 116) == 0 && f.delivered == pair);
	assert(gbtn_filter_fault(&f, GBTN_RELEASE_FAILURES, 164) == pair);
	assert(gbtn_filter_fault(&f, GBTN_RELEASE_FAILURES + 1, 180) == 0);
	assert(gbtn_filter_sample(&f, pair, 210) == 0);
	assert(gbtn_filter_sample(&f, pair, 260) == 0 && f.live == GBTN_BIT_VOL_DOWN);
	assert(gbtn_filter_sample(&f, 0, 270) == 0);
	assert(gbtn_filter_sample(&f, 0, 310) == 0 && f.live == 7);
	assert(gbtn_filter_sample(&f, pair, 320) == 0);
	assert(gbtn_filter_sample(&f, pair, 360) == pair);

	puts("PASS: giulia_buttons_hw SPMI v7 observer, decode, debounce and release guard");
	return 0;
}
