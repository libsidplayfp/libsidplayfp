/*
 * This file is part of libsidplayfp, a SID player engine.
 *
 * Copyright 2011-2026 Leandro Nini <drfiemost@users.sourceforge.net>
 * Copyright 2007-2010 Antti Lankila
 * Copyright 2000-2001 Simon White
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#ifndef OPLEMU_H
#define OPLEMU_H

#include "sidplayfp/SidConfig.h"
#include "sidplayfp/siddefs.h"
#include "Event.h"
#include "EventScheduler.h"

#include "c64/c64opl.h"

#include "sidcxx11.h"

#include "libs/emu8950/emu8950.h"

#include "sampleBuffer.h"
#include <algorithm>
#include <string>

namespace libsidplayfp
{

class oplemu final : public c64opl
{
private:
    static constexpr uint32_t OPL_CLOCK = 3579545;

protected:
    static const char ERR_UNSUPPORTED_FREQ[];
    static const char ERR_INVALID_CHIP[];

protected:
    EventScheduler *m_eventScheduler = nullptr;

    OPL *m_opl = nullptr;

    event_clock_t m_accessClk = 0;

    /// The sample buffer
    short *m_buffer = nullptr;

    int m_bufferSize = 0;

    float m_clockRatio;
    float m_err = 0.f;

    /// Current position in buffer
    int m_bufferpos = 0;

protected:
    void write(uint_least8_t addr, uint8_t data) override
    {
        clock();
        if (addr == 0x40)
            OPL_writeIO(m_opl, 0, data); // register select
        else if (addr == 0x50)
            OPL_writeIO(m_opl, 1, data); // register write
    }

    uint8_t read(uint_least8_t addr) override
    {
        clock();
        if (addr == 0x60)
            return OPL_readIO(m_opl); // register read
        return 0;
    }

public:
    ~oplemu() override
    {
        delete [] m_buffer;
    }

    /**
     * Clock the OPL chip.
     */
    void clock(int samples = -1)
    {
        const event_clock_t cycles = m_eventScheduler->getTime(EVENT_CLOCK_PHI1) - m_accessClk;
        m_accessClk += cycles;

        if (samples < 0)
        {
            // Keep fractional samples between register accesses.
            const float count = cycles * m_clockRatio + m_err;
            const int n = static_cast<int>(count);
            m_err = count - n;
            samples = m_bufferpos + n;
        }
        else
        {
            // The SID count already includes rounding for this buffer.
            m_err = 0.f;
        }

        samples = std::min(samples, m_bufferSize);
        while (m_bufferpos < samples)
            m_buffer[m_bufferpos++] = OPL_calc(m_opl);
    }

    void reset() override
    {
        OPL_reset(m_opl);
        m_accessClk = 0;
        m_err = 0.f;
    }

    /**
     * Set execution environment and lock opl to it.
     *
     * @param scheduler
     * @param rate the sampling rate
     * @param model the chip model, 1:YM3526, 2:YM3812
     */
    void lock(EventScheduler *scheduler, uint32_t rate, uint8_t model)
    {
        m_opl = OPL_new(OPL_CLOCK, rate);
        OPL_setChipType(m_opl, model);
        m_eventScheduler = scheduler;
        m_err = 0.f;
    }

    /**
     * Unlock opl.
     */
    void unlock()
    {
        if (m_opl)
            OPL_delete(m_opl);

        m_opl = nullptr;
        m_eventScheduler = nullptr;
    }

    bool locked() const { return m_eventScheduler != nullptr; }

    /**
     * Set the sampling frequency.
     *
     * @param systemfreq
     * @param outputfreq
     */
    void sampling(float systemfreq, float outputfreq)
    {
        delete [] m_buffer;
        m_bufferSize = bufferSize(systemfreq, outputfreq);
        m_buffer = new short[m_bufferSize];
        m_clockRatio = outputfreq / systemfreq;
    }

    /**
     * Get the current position in buffer.
     */
    int bufferpos() const { return m_bufferpos; }

    /**
     * Set the position in buffer.
     */
    void bufferpos(int pos) { m_bufferpos = pos; }

    /**
     * Get the buffer.
     */
    short *buffer() const { return m_buffer; }
};

}

#endif // SIDEMU_H
