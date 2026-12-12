/* Host ASan/UBSan regressions for Ace 5 DSI0 DCS 0x28/0x29 display power. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../xnu/files/iokit/Kernel/giulia_display_power.h"

struct fake_dsi {
	uint32_t regs[0x200 / 4];
	uint32_t last_dcs;
	unsigned triggers;
	unsigned timeout;
	uint32_t ack_err;
	uint32_t late_status;
};

static uint32_t
dsi_read(void *cookie, unsigned offset)
{
	struct fake_dsi *d = (struct fake_dsi *)cookie;
	assert((offset & 3u) == 0 && offset < sizeof(d->regs));
	return d->regs[offset / 4u];
}

static void
dsi_write(void *cookie, unsigned offset, uint32_t value)
{
	struct fake_dsi *d = (struct fake_dsi *)cookie;
	assert((offset & 3u) == 0 && offset < sizeof(d->regs));
	if (offset == 0x110u) {
		/* W1C on status bits, retain enables. */
		uint32_t w1c = value & GDP_IRQ_STATUS_MASK;
		d->regs[0x110u / 4u] = (value & ~GDP_IRQ_STATUS_MASK) | (d->regs[0x110u / 4u] & ~w1c);
		if (d->triggers && (w1c & 1u)) {
			d->regs[8u / 4u] = d->late_status;
		}
		return;
	}
	if (offset == 0x17cu && value != 0) {
		d->last_dcs = value;
	}
	if (offset == 0x90u && value == 1u) {
		d->triggers++;
		if (!d->timeout) {
			d->regs[0x110u / 4u] |= 1u; /* DMA_DONE */
			d->regs[0x08u / 4u] &= ~2u; /* not busy */
			d->regs[0x68u / 4u] = d->ack_err;
		} else {
			d->regs[0x08u / 4u] |= 2u; /* stuck busy */
		}
		return;
	}
	d->regs[offset / 4u] = value;
}

static void
dsi_delay(void *cookie, unsigned us)
{
	(void)cookie;
	assert(us == 1u || us == 10u);
}

static void
init_dsi(struct fake_dsi *d)
{
	memset(d, 0, sizeof(*d));
	d->regs[0x04u / 4u] = 0x1f5u;
	d->regs[0x84u / 4u] = 0x004u;
	d->regs[0x3cu / 4u] = 0x00001234u;
	d->regs[0x4cu / 4u] = 0x00000088u;
	d->regs[0x110u / 4u] = 0x00220000u; /* unrelated interrupt enables */
}

int
main(void)
{
	struct fake_dsi dsi;
	struct gdp_state st;
	const struct gdp_io io = { &dsi, dsi_read, dsi_write, dsi_delay };

	/* 1. Off (0x28), duplicate off (no-op), on (0x29), and register restore. */
	init_dsi(&dsi);
	memset(&st, 0, sizeof(st));
	assert(gdp_power(&io, &st, 0) == GDP_OK);
	assert(st.known == 1 && st.on == 0 && st.transitions == 1 && st.frozen == 0);
	assert(dsi.last_dcs == 0x80050028u);
	assert(dsi.regs[0x3cu / 4u] == 0x00001234u);
	assert(dsi.regs[0x4cu / 4u] == 0x00000088u);
	assert(dsi.regs[0x15cu / 4u] == 0u);
	assert(dsi.regs[0x110u / 4u] == 0x00220000u);

	/* Duplicate off should not trigger another DSI transfer. */
	assert(gdp_power(&io, &st, 0) == GDP_OK);
	assert(dsi.triggers == 1 && st.transitions == 1);

	/* Power on (0x29). */
	assert(gdp_power(&io, &st, 1) == GDP_OK);
	assert(st.known == 1 && st.on == 1 && st.transitions == 2 && dsi.triggers == 2);
	assert(dsi.last_dcs == 0x80050029u);

	/* 2. Reject unsupported version and busy FIFO without freezing. */
	init_dsi(&dsi);
	memset(&st, 0, sizeof(st));
	dsi.regs[0x04u / 4u] = 0x100u;
	assert(gdp_power(&io, &st, 0) == GDP_UNSUPPORTED && st.frozen == 0);

	init_dsi(&dsi);
	memset(&st, 0, sizeof(st));
	dsi.regs[0x08u / 4u] = 2u;
	assert(gdp_power(&io, &st, 0) == GDP_BUSY && st.frozen == 0);

	/* 3. Timeout fail-stops (frozen=1) and blocks subsequent calls. */
	init_dsi(&dsi);
	memset(&st, 0, sizeof(st));
	dsi.timeout = 1;
	assert(gdp_power(&io, &st, 0) == GDP_TIMEOUT && st.frozen == 1);
	unsigned triggers_before = dsi.triggers;
	assert(gdp_power(&io, &st, 1) == GDP_FROZEN && dsi.triggers == triggers_before);

	/* 4. ACK error fail-stops cleanly. */
	init_dsi(&dsi);
	memset(&st, 0, sizeof(st));
	dsi.ack_err = 0x10u;
	assert(gdp_power(&io, &st, 0) == GDP_ACK && st.frozen == 1 && st.known == 0);

	/* A late busy or invalid read prevents restore, even after DMA_DONE. */
	for (unsigned i = 0; i < 2; i++) {
		init_dsi(&dsi);
		memset(&st, 0, sizeof(st));
		dsi.late_status = i ? 2u : 0xffffffffu;
		assert(gdp_power(&io, &st, 0) == GDP_IO && st.frozen == 1);
		assert(st.error == GDP_IO && dsi.regs[0x15cu / 4u] == 0x30006u);
		assert(gdp_power(&io, &st, 1) == GDP_FROZEN && dsi.triggers == 1);
	}

	puts("PASS: giulia_display_power DSI0 DCS 0x28/0x29 transitions, restore and fail-stop");
	return 0;
}
