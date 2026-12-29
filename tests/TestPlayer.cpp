/*
 * This file is part of libsidplayfp, a SID player engine.
 *
 *  Copyright (C) 2026 Leandro Nini
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

#include "utpp/utpp.h"

#include "../src/sidplayfp/sidplayfp.h"
#include "../src/sidplayfp/SidTune.h"
#include "../src/sidplayfp/SidConfig.h"
#include "../src/builders/sidlite-builder/sidlite.h"

#include <algorithm>
#include <stdint.h>
#include <vector>

#define FREQUENCY 48000

namespace
{

/*
 * A PSID file running the given code, loaded and started at $1000.
 */
std::vector<uint8_t> makeTune(const std::vector<uint8_t> &code)
{
    const uint8_t header[0x7c] =
    {
        'P', 'S', 'I', 'D',
        0x00, 0x03,             // version
        0x00, 0x7c,             // data offset
        0x10, 0x00,             // load address
        0x10, 0x00,             // init address
        0x00, 0x00,             // play address
        0x00, 0x01,             // songs
        0x00, 0x01              // start song
    };

    std::vector<uint8_t> data(header, header + sizeof(header));
    data[0x77] = 0x04;      // flags: PAL
    data.insert(data.end(), code.begin(), code.end());
    return data;
}

// Keeps vertical scroll equal to the raster line,
// so that every line is a bad line and stalls the CPU
const std::vector<uint8_t> badLines =
{
    0xad, 0x12, 0xd0,       // lda $d012
    0x29, 0x07,             // and #7
    0x09, 0x18,             // ora #$18
    0x8d, 0x11, 0xd0,       // sta $d011
    0x4c, 0x00, 0x10        // jmp $1000
};

// Writes to the OPL in a tight loop
const std::vector<uint8_t> oplWrites =
{
    0x8d, 0x40, 0xdf,       // sta $df40
    0x4c, 0x00, 0x10        // jmp $1000
};

// Jams the CPU after about 300000 cycles
const std::vector<uint8_t> jam =
{
    0xa2, 0x00,             // ldx #0
    0xa0, 0x00,             // ldy #0
    0xca,                   // dex
    0xd0, 0xfd,             // bne $1004
    0x88,                   // dey
    0xd0, 0xfa,             // bne $1004
    0x02                    // jam
};

struct Fixture
{
    SIDLiteBuilder builder{"test"};
    SidConfig cfg;
    sidplayfp engine;

    bool load(SidTune &tune)
    {
        tune.selectSong(0);
        cfg.frequency = FREQUENCY;
        cfg.powerOnDelay = 0;
        cfg.sidEmulation = &builder;
        if (!engine.config(cfg) || !engine.load(&tune))
            return false;
        engine.initMixer(false);
        return true;
    }
};

}

SUITE(Player)
{

/*
 * CPU stalls must not make play() run longer than requested.
 */
TEST_FIXTURE(Fixture, TestPlayRunsRequestedCycles)
{
    const std::vector<uint8_t> data = makeTune(badLines);
    SidTune tune(data.data(), data.size());
    CHECK(load(tune));

    // Cycles above 20000 are limited to 20000
    const unsigned int requested[] = { 5000, 20000, 20001 };
    for (unsigned int cycles : requested)
    {
        const int expected = (cycles < 20000 ? cycles : 20000) * double(FREQUENCY) / 985248;
        const int size = engine.getBufSize(cycles);
        int total = 0;
        for (int i = 0; i < 100; i++)
        {
            const int samples = engine.play(cycles);
            CHECK(samples <= size);
            CHECK(samples >= expected - 1);
            total += samples;
        }
        // No cycles get lost between calls
        const double exact = (cycles < 20000 ? cycles : 20000) * 100. * FREQUENCY / 985248;
        CHECK(total >= exact - 1);
        CHECK(total <= exact * 1.005);
    }
}

/*
 * Selecting an OPL register makes no sound. Only the samples
 * returned by play() should be filled with silence.
 */
TEST_FIXTURE(Fixture, TestOplSampleCount)
{
    const std::vector<uint8_t> data = makeTune(oplWrites);
    SidTune tune(data.data(), data.size());
    cfg.forceOpl = true;
    CHECK(load(tune));

    short *buffer = engine.oplBuffer();
    const int size = engine.getBufSize(20000);
    for (int i = 0; i < 10; i++)
    {
        std::fill_n(buffer, size, 1);
        const int samples = engine.play(5000);
        CHECK_EQUAL(samples, std::count(buffer, buffer + size, 0));
    }
}

/*
 * Splitting play() into smaller calls must not change when
 * the frequency writes take effect.
 */
TEST_FIXTURE(Fixture, TestOplTiming)
{
    const std::vector<uint8_t> data = makeTune(
    {
        0xa9, 0x63, 0x8d, 0x40, 0xdf, // Select carrier attack/decay
        0xa9, 0xf0, 0x8d, 0x50, 0xdf, // Fast attack
        0xa9, 0xb0, 0x8d, 0x40, 0xdf, // Select channel 0
        0xa9, 0x32, 0x8d, 0x50, 0xdf, // Key on
        0xa9, 0xa0, 0x8d, 0x40, 0xdf, // Select low frequency byte
        0x49, 0xff, 0x8d, 0x50, 0xdf, // Alternate between two pitches
        0x4c, 0x19, 0x10              // jmp $1019
    });
    SidTune tune(data.data(), data.size());
    cfg.forceOpl = true;
    CHECK(load(tune));

    const int count = engine.play(20000);
    CHECK(count > 0);
    if (count <= 0)
        return;
    const short *buffer = engine.oplBuffer();
    const std::vector<short> expected(buffer, buffer + count);
    CHECK(std::count(expected.begin(), expected.end(), 0) < count);

    CHECK(load(tune));
    std::vector<short> actual;
    for (int i = 0; i < 200; i++)
    {
        const int samples = engine.play(100);
        CHECK(samples >= 0);
        if (samples > 0)
            actual.insert(actual.end(), engine.oplBuffer(), engine.oplBuffer() + samples);
    }
    CHECK(expected == actual);
}

/*
 * Frequent OPL writes must not overflow the OPL buffer.
 * The buffers must also fit after changing the C64 model.
 * Run with AddressSanitizer to detect invalid memory accesses.
 */
TEST_FIXTURE(Fixture, TestOplBuffer)
{
    const std::vector<uint8_t> data = makeTune(oplWrites);
    SidTune tune(data.data(), data.size());
    cfg.forceOpl = true;
    cfg.forceC64Model = true;
    cfg.defaultC64Model = SidConfig::NTSC;
    CHECK(load(tune));
    CHECK(engine.installedOpl());

    const SidConfig::c64_model_t models[] = { SidConfig::NTSC, SidConfig::PAL };
    for (SidConfig::c64_model_t model : models)
    {
        cfg.defaultC64Model = model;
        CHECK(engine.config(cfg));
        engine.initMixer(false);

        const int size = engine.getBufSize(20000);
        std::vector<short> buffer(size);
        for (int i = 0; i < 100; i++)
        {
            const int samples = engine.play(20000);
            CHECK(samples > 0);
            CHECK(samples <= size);
            engine.mix(buffer.data(), samples);
        }
    }
}

/*
 * A call that fails on a jammed CPU must not leave samples behind.
 */
TEST_FIXTURE(Fixture, TestPlayAfterJam)
{
    const std::vector<uint8_t> data = makeTune(jam);
    SidTune tune(data.data(), data.size());
    CHECK(load(tune));

    const int size = engine.getBufSize(20000);
    int failures = 0;
    for (int i = 0; i < 100; i++)
    {
        const int samples = engine.play(20000);
        CHECK(samples <= size);
        if (samples < 0)
            failures++;
    }
    CHECK_EQUAL(1, failures);
}

}
