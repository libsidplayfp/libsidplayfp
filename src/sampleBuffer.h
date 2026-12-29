/*
 * This file is part of libsidplayfp, a SID player engine.
 *
 * Copyright 2026 Leandro Nini <drfiemost@users.sourceforge.net>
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

#ifndef SAMPLEBUFFER_H
#define SAMPLEBUFFER_H

#include <cmath>

namespace libsidplayfp
{

constexpr unsigned int MAX_CYCLES = 20000;

// Maximum number of samples a chip produces in the given cycles.
// The margin covers the rounding of the sample period in the resamplers,
// up to 0.31% in SIDLite, plus one sample left over from the previous call.
inline int bufferSize(double systemclock, double frequency, unsigned int cycles = MAX_CYCLES)
{
    if (cycles == 0)
        return 0;

    return static_cast<int>(std::ceil(cycles * frequency / systemclock * 1.005)) + 1;
}

}

#endif // SAMPLEBUFFER_H
