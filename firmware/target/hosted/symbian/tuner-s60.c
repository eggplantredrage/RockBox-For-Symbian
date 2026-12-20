/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 Kevin LeBlanc (eggplant48)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

/*
 * FM tuner of Symbian S60 phones. The tuning itself happens in the phone's
 * radio server (packaging/symbian/src/s60radio.cpp); the radio's audio
 * goes straight to the headset, whose cable is the antenna.
 */
#include <stdbool.h>

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "tuner.h"
#include "s60glue.h"

/* How strong a station must be, in percent of the tuner's maximum, to
 * count as found while scanning. */
#define S60_TUNED_PERCENT   35

/* How long to wait for one tune while scanning */
#define S60_TUNE_TIMEOUT    (HZ / 2)

static bool present;
static bool powered;
static bool last_tune_ok;

void s60_tuner_init(void)
{
    present = s60_radio_init();
}

static bool signal_is_station(void)
{
    int max;
    int sig = s60_radio_signal(&max);

    if (max <= 0)
        return false;
    return sig * 100 >= max * S60_TUNED_PERCENT;
}

/* tune and wait until the tuner has settled (or given up) */
static bool tune_and_wait(int freq)
{
    s60_radio_tune(freq);

    if (s60_radio_state() != S60_RADIO_READY)
        return false;

    int seq = s60_radio_tune_seq();
    long timeout = current_tick + S60_TUNE_TIMEOUT;
    int ok = 0;

    while (!s60_radio_tune_done(seq, &ok))
    {
        if (TIME_AFTER(current_tick, timeout))
            return false;
        sleep(1);
    }

    last_tune_ok = ok;
    return ok && signal_is_station();
}

int s60_tuner_set(int setting, int value)
{
    switch (setting)
    {
    case RADIO_SLEEP:
        powered = !value;
        s60_radio_power(powered);
        break;

    case RADIO_FREQUENCY:
        last_tune_ok = true;
        s60_radio_tune(value);
        break;

    case RADIO_SCAN_FREQUENCY:
        return tune_and_wait(value);

    case RADIO_MUTE:
        s60_radio_mute(value);
        break;

    case RADIO_FORCE_MONO:
        s60_radio_mono(value);
        break;

    case RADIO_REGION:
        s60_radio_japan(value == REGION_JAPAN);
        break;

    default:
        return -1;
    }
    return 1;
}

int s60_tuner_get(int setting)
{
    int max;

    switch (setting)
    {
    case RADIO_PRESENT:
        return present;

    case RADIO_TUNED:
        return powered && s60_radio_state() == S60_RADIO_READY &&
               last_tune_ok && signal_is_station();

    case RADIO_STEREO:
        return powered && s60_radio_stereo();

    case RADIO_RSSI:
        return s60_radio_signal(&max);

    case RADIO_RSSI_MIN:
        return 0;

    case RADIO_RSSI_MAX:
        s60_radio_signal(&max);
        return max;

    default:
        return -1;
    }
}
