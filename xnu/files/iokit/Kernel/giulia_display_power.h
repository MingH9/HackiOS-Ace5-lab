/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * OnePlus Ace 5 (giulia / SM8650) DSI0 inherited command FIFO display power.
 * Adapted from UniXNU-OnePlus-Ace5 (ios16/display/giulia_display_power.h):
 * sends DCS 0x28 (display off) / 0x29 (display on) via DSI0 at 0x0ae94000.
 * The caller serializes the bus and owns the inherited splash display.
 */
#ifndef GIULIA_DISPLAY_POWER_H
#define GIULIA_DISPLAY_POWER_H

#include <stdint.h>

#define GDP_DSI0_PA             0x0ae94000UL
#define GDP_DSI0_SIZE           0x4000UL

enum {
	GDP_OK = 0,
	GDP_ARGUMENT = 1,
	GDP_UNSUPPORTED = 2,
	GDP_BUSY = 3,
	GDP_IO = 4,
	GDP_TIMEOUT = 5,
	GDP_ACK = 6,
	GDP_RESTORE = 7,
	GDP_FROZEN = 8,
};

struct gdp_io {
	void *cookie;
	uint32_t (*read)(void *cookie, unsigned offset);
	void (*write)(void *cookie, unsigned offset, uint32_t value);
	void (*delay_us)(void *cookie, unsigned us);
};

struct gdp_state {
	unsigned known;
	unsigned on;
	unsigned requested;
	unsigned error;
	unsigned frozen;
	unsigned requests;
	unsigned transitions;
	uint32_t status;
	uint32_t interrupts;
	uint32_t ack;
};

/* DSI0 v2.5: only DMA_DONE is acknowledged here. Other W1C status fields
 * must be written zero while their interrupt-enable fields are retained. */
#define GDP_IRQ_STATUS_MASK 0x55115501u

static inline void
gdp_ack_done(const struct gdp_io *io, uint32_t irq)
{
	io->write(io->cookie, 0x110u, (irq & ~GDP_IRQ_STATUS_MASK) | 1u);
}

static inline int
gdp_restore(const struct gdp_io *io, const uint32_t saved[3])
{
	const unsigned offsets[3] = { 0x3cu, 0x4cu, 0x15cu };

	io->write(io->cookie, 0x15cu, 0u);
	io->write(io->cookie, 0x1ecu, 1u);
	io->delay_us(io->cookie, 1u);
	io->write(io->cookie, 0x1ecu, 0u);
	for (unsigned i = 0; i < 3; i++) {
		io->write(io->cookie, offsets[i], saved[i]);
	}
	for (unsigned i = 0; i < 3; i++) {
		if (io->read(io->cookie, offsets[i]) != saved[i]) {
			return GDP_RESTORE;
		}
	}
	return GDP_OK;
}

static inline int
gdp_power(const struct gdp_io *io, struct gdp_state *s, unsigned on)
{
	if (!io || !s || !io->read || !io->write || !io->delay_us || on > 1u) {
		return GDP_ARGUMENT;
	}
	s->requests++;
	s->requested = on;
	if (s->frozen) {
		return (int)(s->error = GDP_FROZEN);
	}
	if (s->known && s->on == on) {
		return (int)(s->error = GDP_OK);
	}
	if (io->read(io->cookie, 4u) != 0x1f5u) {
		return (int)(s->error = GDP_UNSUPPORTED);
	}
	s->status = io->read(io->cookie, 8u);
	uint32_t fifo = io->read(io->cookie, 0x15cu);
	uint32_t trigger = io->read(io->cookie, 0x84u);
	if (s->status == 0xffffffffu || fifo == 0xffffffffu || trigger == 0xffffffffu) {
		return (int)(s->error = GDP_IO);
	}
	if ((s->status & 2u) != 0 || fifo != 0) {
		return (int)(s->error = GDP_BUSY);
	}
	if ((trigger & 15u) != 4u) {
		return (int)(s->error = GDP_UNSUPPORTED);
	}
	uint32_t saved[3] = {
		io->read(io->cookie, 0x3cu),
		io->read(io->cookie, 0x4cu),
		fifo,
	};
	if (saved[0] == 0xffffffffu || saved[1] == 0xffffffffu) {
		return (int)(s->error = GDP_IO);
	}
	s->interrupts = io->read(io->cookie, 0x110u);
	if (s->interrupts == 0xffffffffu) {
		return (int)(s->error = GDP_IO);
	}
	gdp_ack_done(io, s->interrupts);
	s->interrupts = io->read(io->cookie, 0x110u);
	if (s->interrupts == 0xffffffffu || (s->interrupts & 1u) != 0) {
		return (int)(s->error = GDP_IO);
	}
	io->write(io->cookie, 0x1ecu, 1u);
	io->delay_us(io->cookie, 1u);
	io->write(io->cookie, 0x1ecu, 0u);
	io->write(io->cookie, 0x15cu, 0x30006u);
	io->write(io->cookie, 0x17cu, 0x80050000u | (on ? 0x29u : 0x28u));
	io->write(io->cookie, 0x17cu, 0u);
	io->write(io->cookie, 0x3cu, (saved[0] & ~0xc0000000u) | 0x14000000u);
	io->write(io->cookie, 0x4cu, 4u);
	if (io->read(io->cookie, 0x15cu) != 0x30006u || io->read(io->cookie, 0x4cu) != 4u ||
	    io->read(io->cookie, 0x3cu) != ((saved[0] & ~0xc0000000u) | 0x14000000u)) {
		int cleanup = gdp_restore(io, saved);
		if (cleanup) {
			s->frozen = 1u;
		}
		return (int)(s->error = cleanup ? (unsigned)cleanup : GDP_IO);
	}
	s->known = 0u;
	io->write(io->cookie, 0x90u, 1u);
	unsigned completed = 0u;
	for (unsigned i = 0; i < 10000u; i++) {
		s->interrupts = io->read(io->cookie, 0x110u);
		s->status = io->read(io->cookie, 8u);
		if (s->interrupts == 0xffffffffu || s->status == 0xffffffffu) {
			break;
		}
		if ((s->interrupts & 1u) != 0 && (s->status & 2u) == 0) {
			completed = 1u;
			break;
		}
		io->delay_us(io->cookie, 10u);
	}
	int error = GDP_OK;
	if (!completed) {
		error = (s->interrupts == 0xffffffffu || s->status == 0xffffffffu) ? GDP_IO : GDP_TIMEOUT;
		s->frozen = 1u;
	} else {
		s->ack = io->read(io->cookie, 0x68u);
		if (s->ack == 0xffffffffu) {
			error = GDP_IO;
		} else if (s->ack != 0) {
			error = GDP_ACK;
		} else {
			s->known = 1u;
			s->on = on;
			s->transitions++;
		}
		if (error == GDP_OK) {
			gdp_ack_done(io, s->interrupts);
			s->interrupts = io->read(io->cookie, 0x110u);
			if (s->interrupts == 0xffffffffu || (s->interrupts & 1u) != 0) {
				error = GDP_IO;
			}
		}
		if (error != GDP_OK) {
			s->frozen = 1u;
		}
	}
	/* Unknown activity is a fail-stop condition: do not reset a FIFO or
	 * restore borrowed control registers underneath an in-flight command. */
	s->status = io->read(io->cookie, 8u);
	if (s->status == 0xffffffffu || (s->status & 2u) != 0) {
		s->frozen = 1u;
		if (error == GDP_OK) {
			error = GDP_IO;
		}
	} else if (!s->frozen) {
		int cleanup = gdp_restore(io, saved);
		if (cleanup) {
			s->frozen = 1u;
			if (error == GDP_OK) {
				error = cleanup;
			}
		}
	}
	s->error = (unsigned)error;
	return error;
}

#endif /* GIULIA_DISPLAY_POWER_H */
