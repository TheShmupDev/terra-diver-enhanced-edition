// SCSP voice generation. One clock is one 44.1 kHz output sample.
// A programmed zero freezes that phase even when the pitch adds key scaling.
void compute_eg(Slot& s) {
    const int scale = s.krs() == 15 ? 0 : std::clamp(s.krs() + s.oct(), 0, 15);
    auto rate = [scale](int value) { return value ? value + scale : 0; };
    s.ar = rate(s.ar_r());
    s.d1r = rate(s.d1r_r());
    s.d2r = rate(s.d2r_r());
    s.rr = rate(s.rr_r());
    s.dl = s.dl_r();
}

void key_on(Slot& s) {
    sat_trace("SCSP key on %2d: SA %05X LSA %04X LEA %04X LP %d %s OCT %d FNS %03X TL %02X DISDL %d DIPAN %02X "
              "IMXL %d ISEL %d EFSDL %d EFPAN %02X AR %d D1R %d D2R %d RR %d DL %d MDL %d", (int)(&s - g_slot),
              s.sa(), s.lsa(), s.lea(), s.lpctl(), s.pcm8() ? "8" : "16", s.oct(), s.fns(), s.tl(), s.disdl(),
              s.dipan(), s.imxl(), s.isel(), s.efsdl(), s.efpan(), s.ar_r(), s.d1r_r(), s.d2r_r(), s.rr_r(),
              s.dl_r(), s.mdl());
    s.active = true;
    s.pos = 0;
    s.backwards = false;
    s.in_loop = false;
    compute_eg(s);
    s.eg_state = EG_ATTACK;
    s.eg_vol = (s.ar >= 32 ? 0x3FF : 0x17F) << kEgShift;
}

void key_off(Slot& s) {
    s.eg_state = EG_RELEASE;
}

// A return value of -1 means that this sample does not clock the envelope.
int envelope_shift(int rate, uint32_t sample) {
    if (!rate) return -1;
    const int divider = std::max(24 - rate, 0) / 2;
    if (rate < 24 && (rate & 1)) {
        const uint32_t period = 2u << divider;
        if ((sample & (period - 1)) || !(sample & (3 * period))) return -1;
    } else if (divider) {
        if ((sample & ((2u << divider) - 1)) != (1u << divider)) return -1;
    }
    const int speed = std::clamp(rate, 24, 30);
    return (32 - speed) / 2 + (speed & 1 & (sample >> (divider + 1)));
}

void clock_envelope(Slot& s) {
    const int previous = 1023 - (s.eg_vol >> kEgShift);
    const bool attack = s.eg_state == EG_ATTACK;
    const uint32_t sample = g_samples - 1;
    // All envelope rates advance on even sample clocks. Transitions below
    // still observe every sample, including a loop link or an inactive voice.
    if (!(sample & 1)) {
        const int rates[] = {s.ar, s.d1r, s.d2r, s.rr};
        const int rate = rates[s.eg_state];
        const int shift = envelope_shift(rate, sample);
        if (shift >= 0 && !(attack && rate >= 32)) {
            const int increment = attack ? -(previous >> shift) - 1 : 16 >> shift;
            const int level = std::clamp(previous + increment, 0, 1023);
            s.eg_vol = (1023 - level) << kEgShift;
        }
    }
    if (attack && (s.lpslnk() ? s.in_loop : previous == 0)) s.eg_state = EG_DECAY1;
    else if (s.eg_state == EG_DECAY1 && (previous >> 5) == s.dl) s.eg_state = EG_DECAY2;
    if (previous >= 0x3C0 && !(s.r[5] & 0x8000)) s.active = false;
}

void clock_lfo(Slot& s) {
    if (--s.lfo_remaining == 0) {
        ++s.lfo_phase;
        const unsigned freq = s.lfof();
        s.lfo_remaining = (((8 - (freq & 3)) * 128) >> (freq / 4)) - 4;
    }
    if (s.lfore()) s.lfo_phase = 0;
}

int pitch_step(const Slot& s) {
    int frequency = s.fns() ^ 1024;
    if (s.plfos()) {
        const unsigned phase = s.lfo_phase;
        int wave;
        switch (s.plfows()) {
        case 0: wave = int8_t(phase & 0xFE); break;
        case 1: wave = phase < 128 ? 126 : -128; break;
        case 2: {
            int triangle = (phase & 63) * 2;
            if (phase & 64) triangle = 126 - triangle;
            wave = phase & 128 ? -2 - triangle : triangle;
            break;
        }
        default: wave = int8_t(g_noise & 0xFE); break;
        }
        frequency += ((frequency >> 4) * (wave >> (7 - s.plfos()))) >> 6;
    }
    return (frequency << (s.oct() + 8)) >> 4;
}

int amplitude_lfo(const Slot& s) {
    const unsigned phase = s.lfo_phase;
    unsigned wave;
    switch (s.alfows()) {
    case 0: wave = phase & 0xFE; break;
    case 1: wave = phase < 128 ? 0 : 254; break;
    case 2: wave = 2 * std::min(phase, 255 - phase); break;
    default: wave = g_noise & 0xFE; break;
    }
    return wave >> (7 - s.alfos());
}

int32_t read_sample(const Slot& s, uint16_t idx) {
    const unsigned short_length = s.lea() & 0x780;
    if ((s.r[8] & 0x8000) && short_length) idx &= (short_length & -short_length) - 1;
    int32_t v;
    if (s.pcm8()) v = (int8_t)g_sound_ram[(s.sa() + (uint32_t)idx) & 0x7FFFF] << 8;
    else {
        uint32_t a = (s.sa() + 2 * (uint32_t)idx) & 0x7FFFE;
        v = (int16_t)(g_sound_ram[a] << 8 | g_sound_ram[a + 1]);
    }
    if (s.sbctl() & 1) v ^= 0x7FFF;
    if (s.sbctl() & 2) v = (int16_t)(v ^ 0x8000);
    return v;
}

// Resolve the loop boundary before fetching either interpolation tap. During
// reverse playback the physical address and fraction are both complemented.
void loop_position(Slot& s) {
    const int64_t start = int64_t(s.lsa()) << kShift;
    const int64_t end = int64_t(s.lea()) << kShift;
    const uint16_t next = uint16_t((s.pos >> kShift) + 1);
    if (!s.in_loop) {
        if (next <= s.lsa()) return;
        s.in_loop = true;
        if (s.lpctl() == 2) {
            s.pos = start + end - 1 - s.pos;
            s.backwards = true;
        }
        return;
    }
    if (s.backwards) {
        if (next > s.lsa()) return;
        if (s.lpctl() == 3) {
            s.pos = 2 * start - 1 - s.pos;
            s.backwards = false;
        } else s.pos += end - start;
    } else if (next > s.lea()) {
        if (s.lpctl() == 0) s.active = false;
        if (s.lpctl() == 3) {
            s.pos = 2 * end - 1 - s.pos;
            s.backwards = true;
        } else s.pos -= end - start;
    }
}

int32_t slot_pcm(Slot& s) {
    // Noise and constant sources are independent of sample RAM access.
    const int xor_mask = ((s.sbctl() & 1) ? 0x7FFF : 0) | ((s.sbctl() & 2) ? 0x8000 : 0);
    int pcm = int16_t((s.ssctl() == 1 ? (g_noise << 8) : 0) ^ xor_mask);
    if (s.active) loop_position(s);
    if (!s.active) return pcm;
    if (s.ssctl() == 0) {
        int64_t idx = s.pos >> kShift;
        if (s.mdl() >= 5) {
            const int sum = g_stack[(g_stack_pos + s.mdxsl()) & 63] + g_stack[(g_stack_pos + s.mdysl()) & 63];
            idx += (sum * 512) >> (26 - s.mdl());
        }
        const int frac = (s.pos >> (kShift - 6)) & 63;
        pcm = read_sample(s, uint16_t(idx));
        if (frac) {
            const int next = read_sample(s, uint16_t(idx + 1));
            pcm += ((next - pcm) * frac) >> 6;
        }
    }
    const int step = pitch_step(s);
    s.pos = (s.pos + (s.backwards ? -step : step)) & ((int64_t(65536) << kShift) - 1);
    return pcm;
}

int32_t slot_level(const Slot& s, int pcm) {
    if (s.sdir()) return pcm;
    int level = (s.r[5] & 0x8000) || (s.eghold() && s.eg_state == EG_ATTACK)
              ? 0 : 1023 - (s.eg_vol >> kEgShift);
    level += s.tl() * 4;
    if (s.alfos()) level += amplitude_lfo(s);
    level = std::min(level, 1023);
    return (pcm * (127 - (level & 63))) >> (7 + (level >> 6));
}
