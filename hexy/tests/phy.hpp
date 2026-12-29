// Standalone Clause 22 PHY plus an isolated Ethernet peer. No host sockets.
struct Phy {
    using Bytes = std::vector<unsigned char>;
    unsigned reg[32] = {}, number = 0, bits = 0, serial = 0, reply = 0, phase = 0;
    unsigned mmd_addr = 0, eee_adv = 2;
    bool mdc = false, ack = false, reading = false;
    unsigned speed = std::getenv("SLOW") ? 10 : 100;
    bool link = std::getenv("LOCAL") != nullptr;
    unsigned tx_count = 0, tx_word = 0, tx_repeat = 0, rx_repeat = 0, rx_index = 0, gap = 0;
    unsigned sent = 0, recv = 0, arp = 0, icmp = 0, udp = 0, mdios = 0;
    Bytes tx, rx;
#ifdef HX_NET_TEST
    bool block_irq = false, silent = false, hold_clock = false;
    unsigned resume_at = 0, idle_ticks = 0, check_gap = 0;
    unsigned paced = 0, tight = 0;
    void foreign(unsigned count)
    {
        Bytes b(60);
        b[0] = 2;
        b[5] = 88;
        set(b, 12, 0x88b5);
        paced = count;
        while (count--)
            send(b);
    }
#endif
    std::deque<Bytes> responses;
    std::ofstream trace{"rmii.log"};
    std::ofstream frames{"packets.log"};
    void record(const char *dir, const Bytes &packet)
    {
        static const char hex[] = "0123456789abcdef";
        frames << dir << " ";
        for (unsigned b : packet)
            frames << hex[b >> 4] << hex[b & 15];
        frames << "\n";
    }
    unsigned char mac[6] = {2, 0, 0, 0, 0, 2};

    void mdio(Vtang_dock_sim &d)
    {
        if (mdc == d.mdc)
            return;
        mdc = d.mdc;
        if (!mdc) {
            d.mdio_in = 1;
            if (reading && ack && bits == 15)
                d.mdio_in = 0;
            if (reading && ack && bits >= 16 && bits < 32)
                d.mdio_in = (reply >> (31 - bits)) & 1;
            return;
        }
        unsigned b = !d.mdio_low;
        if (!bits && b)
            return;
        serial = serial * 2 + b;
        if (++bits == 14) {
            reading = (serial >> 10 & 3) == 2;
            ack = (serial >> 5 & 31) == 1 && d.phy_reset_n;
            number = serial & 31;
            reply = number == 14 && reg[13] == 0x4007 && mmd_addr == 60 ? eee_adv
                    : number == 2   ? 0x001c
                    : number == 3 ? 0xc816
                    : number == 1 ? (link ? 0x782d : 0x7809)
                    : number == 0 ? (speed == 100 ? 0x3100 : 0x1100)
                                  : reg[number];
        }
        if (bits == 32) {
            if (ack) {
                if (!reading)
                    reg[number] = serial & 65535;
                if (!reading && number == 14 && reg[13] == 7)
                    mmd_addr = reg[14];
                if (!reading && number == 14 && reg[13] == 0x4007 && mmd_addr == 60)
                    eee_adv = reg[14];
#ifdef HX_NET_TEST
                if (!reading && number == 0 && (serial & 0x200) && silent) {
                    trace << "PHY renegotiation" << std::endl;
                    silent = false;
                }
#endif
                trace << "MDIO " << (reading ? "R " : "W ") << number << " "
                      << (reading ? reply : reg[number]) << std::endl;
                ++mdios;
            }
            bits = serial = 0;
            reading = ack = false;
        }
    }
    static unsigned fcs(const Bytes &b, size_t start)
    {
        unsigned x = ~0u;
        for (size_t i = start; i < b.size(); i++) {
            x ^= b[i];
            for (int j = 0; j < 8; j++)
                x = (x >> 1) ^ ((x & 1) ? 0xedb88320u : 0);
        }
        return ~x;
    }
    static unsigned sum(const unsigned char *p, size_t n)
    {
        unsigned x = 0;
        for (size_t i = 0; i < n; i += 2)
            x += (p[i] << 8) + (i + 1 < n ? p[i + 1] : 0);
        while (x >> 16)
            x = (x & 65535) + (x >> 16);
        return (~x) & 65535;
    }
    static void set(Bytes &b, unsigned i, unsigned x)
    {
        b[i] = x >> 8;
        b[i + 1] = x;
    }
    static unsigned get(const Bytes &b, unsigned i) { return b[i] * 256 + b[i + 1]; }
    void send(Bytes b, bool bad = false)
    {
        b.resize(std::max<size_t>(60, b.size()));
        unsigned x = fcs(b, 0) ^ unsigned(bad);
        for (int i = 0; i < 4; i++)
            b.push_back(x >> (8 * i));
        b.insert(b.begin(), 8, 0x55);
        b[7] = 0xd5;
        responses.push_back(std::move(b));
    }
    void packet()
    {
        record("TX", tx);
        if (tx.size() < 72 || tx[7] != 0xd5 || fcs(tx, 8) != 0x2144df1c)
            throw std::runtime_error("RMII transmit FCS or length");
        ++recv;
        Bytes p(tx.begin() + 8, tx.end() - 4);
        unsigned type = get(p, 12);
        trace << "TX " << recv << " " << speed << " " << type << " " << p.size() << std::endl;
        if (!link)
            return;
#ifdef HX_NET_TEST
        if (silent) {
            trace << "PHY silent RX" << std::endl;
            return;
        }
#endif
        Bytes q = p;
        std::copy_n(&p[6], 6, &q[0]);
        std::copy_n(mac, 6, &q[6]);
        if (type == 0x806 && get(p, 20) == 1 && p[41] == 2) {
            ++arp;
            set(q, 20, 2);
            std::copy_n(&p[22], 10, &q[32]);
            std::copy_n(mac, 6, &q[22]);
            std::copy_n(&p[38], 4, &q[28]);
        } else if (type == 0x800 && p[14] == 0x45 && p[33] == 2) {
            unsigned n = get(p, 16);
            if (n < 28 || n + 14 > p.size() || sum(&p[14], 20))
                throw std::runtime_error("IPv4 header");
            std::copy_n(&p[26], 4, &q[30]);
            std::copy_n(&p[30], 4, &q[26]);
            if (p[23] == 1 && p[34] == 8) {
                if (sum(&p[34], n - 20))
                    throw std::runtime_error("ICMP checksum");
                ++icmp;
                q[34] = 0;
                set(q, 36, 0);
                set(q, 36, sum(&q[34], n - 20));
            } else if (p[23] == 17 && get(p, 36) == 7000) {
                ++udp;
                set(q, 34, 7000);
                set(q, 36, get(p, 34));
            } else if (p[23] == 17 && (get(p, 36) >= 7001 && get(p, 36) <= 7003) && n > 28) {
                unsigned count = 4;
#ifdef HX_NET_TEST
                if (get(p, 36) == 7002)
                    paced = count = 16;
                if (get(p, 36) == 7003)
                    tight = count = 16;
#endif
                set(q, 34, get(p, 36));
                set(q, 36, get(p, 34));
                for (unsigned i = 0; i < count; i++) {
                    q[42] = i;
                    set(q, 40, 0);
                    Bytes data(q.begin() + 26, q.begin() + 34);
                    data.insert(data.end(), {0, 17, 0, 0});
                    set(data, 10, n - 20);
                    data.insert(data.end(), q.begin() + 34, q.begin() + 14 + n);
                    unsigned checksum = sum(data.data(), data.size());
                    set(q, 40, checksum ? checksum : 65535);
                    send(q);
                }
                return;
            } else
                return;
        } else
            return;
        send(q);
    }
    void inject_errors()
    {
        Bytes b(60);
        b[0] = 2;
        b[5] = 88;
        set(b, 12, 0x88b5);
        send(b, true);
        for (int i = 0; i < 8; i++)
            send(b);
    }
    void edge(Vtang_dock_sim &d)
    {
        if (d.tx_enable) {
            if (!tx_repeat) {
                tx_word |= d.txd << (2 * tx_count);
                if (++tx_count == 4) {
                    tx.push_back(tx_word);
                    tx_count = tx_word = 0;
                }
                tx_repeat = speed == 10 ? 9 : 0;
            } else
                --tx_repeat;
        } else if (!tx.empty()) {
            packet();
            tx.clear();
            tx_repeat = 0;
        }
        if (rx.empty() && !responses.empty() && !gap) {
#ifdef HX_NET_TEST
            if (check_gap) {
                if (idle_ticks != check_gap)
                    throw std::runtime_error("RX interpacket gap");
                trace << "GAP " << idle_ticks << std::endl;
                check_gap = 0;
            }
            idle_ticks = 0;
#endif
            rx = std::move(responses.front());
            responses.pop_front();
        }
        d.rx_valid = !rx.empty();
        if (!rx.empty()) {
            d.rxd = (rx[rx_index / 4] >> (2 * (rx_index % 4))) & 3;
            if (++rx_repeat == (speed == 10 ? 10 : 1)) {
                rx_repeat = 0;
                if (++rx_index == rx.size() * 4) {
                    record("RX", rx);
                    trace << "RX " << ++sent << " " << rx.size() << std::endl;
                    rx.clear();
                    rx_index = 0;
                    gap = 64 * (speed == 10 ? 10 : 1);
#ifdef HX_NET_TEST
                    if (resume_at && sent == resume_at) {
                        resume_at = 0;
                        block_irq = false;
                    }
                    if (tight && --tight)
                        check_gap = gap = 48 * (speed == 10 ? 10 : 1);
                    if (paced && --paced)
                        gap = 25000; // 500 us between frames on the 50 MHz RMII clock
#endif
                }
            }
        } else {
#ifdef HX_NET_TEST
            ++idle_ticks;
#endif
            if (gap)
                --gap;
        }
    }
    // Two calls per SYS period. 100 MHz edge rate relative to 192 MHz.
    void step(Vtang_dock_sim &d)
    {
#ifdef HX_NET_TEST
        if (hold_clock)
            return;
#endif
        phase += 25;
        if (phase >= 48) {
            phase -= 48;
            d.rmii_clk = !d.rmii_clk;
            if (d.rmii_clk)
                edge(d);
        }
    }
};
