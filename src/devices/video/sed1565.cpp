// license:BSD-3-Clause
// copyright-holders:Carl Lom, Felipe Sanches, Sandro Ronco
/***************************************************************************

    Epson SED1565 series 65 x 132 dot matrix LCD controller/drivers

    The Sitronix ST7565 has the same commands as the SED1565. The Novatek
    NT7534 adds partial display, N-line inversion and clock commands. The
    bus interface (parallel or serial) is up to the host, which writes
    commands and display data a byte at a time, and with a parallel
    interface can read the status and display data.

    TODO:
    - contrast, bias and power control effects, power save
    - the static indicator
    - the busy flag (processing is instant)
    - the ST7565R and ST7567, which have a booster ratio command and the
      opposite polarity for the ADC status bit
    - the NT7534's partial display

***************************************************************************/

#include "emu.h"
#include "sed1565.h"

#include "screen.h"

#include <algorithm>


DEFINE_DEVICE_TYPE(ST7565, st7565_device, "st7565", "Sitronix ST7565 LCD controller")
DEFINE_DEVICE_TYPE(NT7534, nt7534_device, "nt7534", "Novatek NT7534 LCD controller")


sed1565_device_base::sed1565_device_base(machine_config const &mconfig, device_type type, char const *tag, device_t *owner, u32 clock) :
	device_t(mconfig, type, tag, owner, clock),
	m_ram{},
	m_rmw_column(0),
	m_bus_holder(0),
	m_reset(false)
{
}

st7565_device::st7565_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock) :
	sed1565_device_base(mconfig, ST7565, tag, owner, clock)
{
}

nt7534_device::nt7534_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock) :
	sed1565_device_base(mconfig, NT7534, tag, owner, clock)
{
}

void sed1565_device_base::device_start()
{
	save_item(NAME(m_ram));
	save_item(NAME(m_page));
	save_item(NAME(m_column));
	save_item(NAME(m_rmw_column));
	save_item(NAME(m_start_line));
	save_item(NAME(m_pending));
	save_item(NAME(m_volume));
	save_item(NAME(m_power));
	save_item(NAME(m_bus_holder));
	save_item(NAME(m_display_on));
	save_item(NAME(m_adc_reverse));
	save_item(NAME(m_com_reverse));
	save_item(NAME(m_inverse));
	save_item(NAME(m_all_on));
	save_item(NAME(m_rmw));
	save_item(NAME(m_reset));
}

void sed1565_device_base::device_reset()
{
	// /RES initialises everything the reset command does and more; display RAM keeps its contents
	m_display_on = false;
	m_inverse = false;
	m_adc_reverse = false;
	m_power = 0;
	m_all_on = false;
	internal_reset();
}

void sed1565_device_base::internal_reset()
{
	m_rmw = false;
	m_start_line = 0;
	m_column = 0;
	m_page = 0;
	m_com_reverse = false;
	m_pending = 0;
	m_volume = 0x20;
}

void sed1565_device_base::reset_w(int state)
{
	// /RES is active low
	if (!state && !m_reset)
		device_reset();
	m_reset = !state;
}

void sed1565_device_base::write(offs_t offset, u8 data)
{
	if (BIT(offset, 0))
		data_w(data);
	else
		control_w(data);
}

u8 sed1565_device_base::read(offs_t offset)
{
	return BIT(offset, 0) ? data_r() : status_r();
}

u8 sed1565_device_base::status_r()
{
	// processing is instant, so BUSY is only set with RESET; ADC is set for the normal direction
	return (m_adc_reverse ? 0x00 : 0x40) | (m_display_on ? 0x00 : 0x20) | (m_reset ? 0x90 : 0x00);
}

void sed1565_device_base::data_w(u8 data)
{
	if (m_reset)
		return;
	m_bus_holder = data;
	if ((m_page < PAGES) && (m_column < COLUMNS))
		m_ram[m_page * COLUMNS + m_column] = data;
	if (m_column < (COLUMNS - 1))
		m_column++;
}

u8 sed1565_device_base::data_r()
{
	// the bus holder gives the data the previous access left in it, so a dummy read follows an address set or a write
	u8 const data = m_bus_holder;
	if (!m_reset && !machine().side_effects_disabled())
	{
		m_bus_holder = ((m_page < PAGES) && (m_column < COLUMNS)) ? m_ram[m_page * COLUMNS + m_column] : 0;
		if (!m_rmw && (m_column < (COLUMNS - 1)))
			m_column++;
	}
	return data;
}

void sed1565_device_base::control_w(u8 data)
{
	if (m_reset)
		return;

	// second byte of a two-byte command
	if (m_pending)
	{
		switch (m_pending)
		{
		case 0x81: m_volume = data & 0x3f; break;
		case 0xad: break; // static indicator register
		}
		m_pending = 0;
		return;
	}

	switch (data & 0xf0)
	{
	case 0x00: // column address low
		m_column = (m_column & 0xf0) | (data & 0x0f);
		return;
	case 0x10: // column address high
		m_column = (m_column & 0x0f) | ((data & 0x0f) << 4);
		return;
	case 0x20: // regulator resistor ratio (0x20-0x27), power control (0x28-0x2f)
		if (BIT(data, 3))
			m_power = data & 7;
		return;
	case 0x40: case 0x50: case 0x60: case 0x70: // display start line
		m_start_line = data & 0x3f;
		return;
	case 0xb0: // page address
		m_page = data & 0x0f;
		return;
	case 0xc0: // common output mode
		m_com_reverse = BIT(data, 3);
		return;
	}

	switch (data)
	{
	case 0xae: case 0xaf: m_display_on = BIT(data, 0); break;
	case 0xa0: case 0xa1: m_adc_reverse = BIT(data, 0); break;
	case 0xa2: case 0xa3: break; // LCD bias
	case 0xa4: case 0xa5: m_all_on = BIT(data, 0); break;
	case 0xa6: case 0xa7: m_inverse = BIT(data, 0); break;
	case 0xac: break; // static indicator off
	case 0x81: case 0xad: m_pending = data; break; // static indicator on takes its register next
	case 0xe0: m_rmw = true; m_rmw_column = m_column; break;
	case 0xee: m_rmw = false; m_column = m_rmw_column; break;
	case 0xe2: internal_reset(); break;
	case 0xe3: break; // NOP
	default: extended_command(data); break;
	}
}

void sed1565_device_base::extended_command(u8 data)
{
	logerror("unknown command %02x\n", data);
}

void nt7534_device::extended_command(u8 data)
{
	switch (data)
	{
	case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37: break; // partial display duty
	case 0x38: case 0x39: case 0x3a: case 0x3b: case 0x3c: case 0x3d: case 0x3e: case 0x3f: break; // partial display bias
	case 0x82: case 0x83: break; // partial display mode
	case 0x84: break; // N-line inversion off
	case 0xe4: case 0xe5: break; // oscillator frequency
	case 0xf0: break; // test mode reset
	case 0x85: case 0xd3: case 0xe6: m_pending = data; break; // N-line inversion, partial start line, DC/DC clock
	default: sed1565_device_base::extended_command(data); break;
	}
}

u32 sed1565_device_base::screen_update(screen_device &screen, bitmap_ind16 &bitmap, rectangle const &cliprect)
{
	bitmap.fill(0, cliprect);
	if (!m_display_on || m_reset)
		return 0;

	int const right = std::min<int>(cliprect.right(), COLUMNS - 1);
	int const bottom = std::min<int>(cliprect.bottom(), LINES - 1);
	for (int y = cliprect.top(); y <= bottom; y++)
	{
		// common driver y shows display line (start line + y), scanned in either direction; the last one shows the icons
		u32 const com = m_com_reverse ? (63 - (y & 63)) : (y & 63);
		u32 const line = (y >= 64) ? 64 : ((com + m_start_line) & 63);
		u8 const *const row = &m_ram[(line >> 3) * COLUMNS];
		u16 *const dst = &bitmap.pix(y);
		for (int x = cliprect.left(); x <= right; x++)
		{
			// all points on takes priority over reverse display
			u32 const column = m_adc_reverse ? (COLUMNS - 1 - x) : x;
			dst[x] = m_all_on ? 1 : (BIT(row[column], line & 7) ^ (m_inverse ? 1 : 0));
		}
	}
	return 0;
}
