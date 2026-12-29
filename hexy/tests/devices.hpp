// Open-collector PS/2 devices. Drive only the external pins, in SYS cycles.
#include <cstdio>
#include "phy.hpp"
struct PS2 {
    std::ofstream log;
    explicit PS2(const char *path) : log(path) {}
    std::deque<unsigned> pending;
    int phase = -1;
    unsigned word = 0, sent = 0, received = 0;
    bool request = false, from_host = false, retried = false;
    uint64_t next = 0;
    void queue(unsigned b) { pending.push_back(b); }
    void press(unsigned b)
    {
        queue(b);
        queue(0xf0);
        queue(b);
    }
    void type(char c)
    {
        static constexpr char codes[] = "abcdefghijklmnopqrstuvwxyz0123456789 -./=\r";
        static const unsigned char scans[] = {
            28, 50, 33, 35, 36, 43, 52, 51, 67, 59, 66, 75, 58, 49, 68, 77, 21, 45, 27, 44, 60,
            42, 29, 34, 53, 26, 69, 22, 30, 38, 37, 46, 54, 61, 62, 70, 41, 78, 73, 74, 85, 90};
        bool shift = (c >= 'A' && c <= 'Z') || c == '"' || c == '>' || c == '|' || c == '^' ||
                     c == '$' || c == '?';
        bool ctrl = c == 3 || c == 4;
        if (ctrl) {
            queue(0x14);
            c += 'a' - 1;
        }
        if (shift)
            queue(0x12);
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        const char *p = std::strchr(codes, c);
        if (p)
            press(scans[p - codes]);
        else if (c == '"' || c == '\'')
            press(0x52);
        else if (c == '>')
            press(0x49);
        else if (c == '|')
            press(0x5d);
        else if (c == '^')
            press(0x36);
        else if (c == '$')
            press(0x25);
        else if (c == '?')
            press(0x4a);
        else
            throw std::runtime_error("unmapped fixture key");
        if (ctrl) {
            queue(0xf0);
            queue(0x14);
        }
        if (shift) {
            queue(0xf0);
            queue(0x12);
        }
    }
    void tick(Vtang_dock_sim &d, unsigned mask, uint64_t now)
    {
        constexpr unsigned half = 3200;
        bool clock = d.clock_low & mask, data = d.data_low & mask;
        if (phase < 0) {
            if (clock) {
                if (data)
                    request = true;
                return;
            }
            if (request && data) {
                request = false;
                from_host = true;
                phase = 0;
                next = now + half;
                word = 0;
            } else if (!data && now >= next && !pending.empty()) {
                from_host = false;
                phase = 0;
                next = now + half;
                unsigned b = pending.front();
                pending.pop_front();
                word = ((b & 255) << 1) | ((1 ^ __builtin_parity(b & 255)) << 9) | 1024;
                if (b & 256)
                    word ^= 512;
                d.ps2_data &= ~mask;
            }
            return;
        }
        if (now < next)
            return;
        unsigned bit = phase >> 1;
        next += half;
        if (!(phase & 1)) {
            d.ps2_clk &= ~mask;
        } else {
            d.ps2_clk |= mask;
            if (from_host) {
                if (!data)
                    word |= 1u << bit;
                if (bit == 9)
                    d.ps2_data &= ~mask; // ACK clock
            } else if (word & (2u << bit))
                d.ps2_data |= mask;
            else
                d.ps2_data &= ~mask;
            if (bit == 10) {
                phase = -1;
                next = now + half * 3;
                d.ps2_data |= mask;
                // Wire word includes parity, stop and the host acknowledge bit.
                log << now << ' ' << (from_host ? "host " : "device ") << word << '\n';
                if (from_host) {
                    if (!(word & 512) || !__builtin_parity(word & 511))
                        throw std::runtime_error("Bad PS/2 host frame");
                    unsigned b = word & 255;
                    ++received;
                    std::cerr << "[PS2 " << mask << " host " << std::hex << b << std::dec << "]\n";
                    if (b == 0xf5 && !retried) {
                        retried = true;
                        next = now + 96000;
                        queue(0xfe);
                        return;
                    }
                    queue(0xfa);
                    if (b == 255) {
                        queue(0xaa);
                        if (mask == 2)
                            queue(0);
                    }
                    if (b == 0xf2) {
                        if (mask == 1) {
                            queue(0xab);
                            queue(0x83);
                        } else
                            queue(0);
                    }
                } else
                    ++sent;
                return;
            }
        }
        ++phase;
    }
};
struct Devices {
    Phy phy;
#ifdef HX_RX_LATENCY
    unsigned rxStage[5] = {};
    void stage(unsigned i, unsigned value, uint64_t t)
    {
        if (value != rxStage[i]) {
            if (value != ++rxStage[i])
                throw std::runtime_error("RX stage skipped");
            std::cerr << "[rxstage " << std::dec << i << " " << value << " " << t << "]\n";
        }
    }
#endif
    const bool keyboard = std::getenv("KEYBOARD") != nullptr;
    bool mixing = false;
    uint64_t nextInput = 0, mixStart = 0;
    unsigned capture = 0, eventCount = 0, biosFrame = 0, textFrame = 0;
    std::vector<unsigned char> low, high;
    bool hinv = false;
    struct Region {
        unsigned lo, hi;
    };
    std::vector<Region> regions;
    uint64_t outside = 0, bytes[4] = {};
    uint64_t rxWrites=0;
    void rx_dma(Vtang_dock_sim &d)
    {
        if (!d.rx_dma_req) return;
        if (!d.cmd_en || d.cmd!=0) throw std::runtime_error("RX grant without write");
        const unsigned app=d.ddr_address;
        const unsigned pa=((app>>10 & 0x1fff)<<14)|((app>>24 & 7)<<11)|((app&1023)<<1);
        if (pa!=d.rx_dma_pa || (pa&15) || (pa&2047)>1504)
            throw std::runtime_error("RX BL8 address");
        for (const auto &r:regions)
            if (r.hi-r.lo==131072 && pa>=r.lo && pa+16<=r.hi) {
                ++rxWrites;
                return;
            }
        throw std::runtime_error("RX wrote outside its own allocation");
    }
    void memory(unsigned addr, unsigned len)
    {
        if (regions.empty())
            return;
        for (unsigned i = 0; i < regions.size(); i++) {
            if (addr >= regions[i].lo && addr + len <= regions[i].hi) {
                if (i < 4)
                    bytes[i] += len;
                return;
            }
        }
        if (!outside++)
            std::cerr << "[DMA out of range " << addr << " length " << len << "]\n";
    }
    std::ofstream samples{"pcm.log"};
    unsigned frameMode = 0, matched = 0, audio8 = 0, audio16 = 0, serialized = 0, sampleCount = 0;
    unsigned lastL = 0, lastR = 0, left = 0, right = 0, serial = 0, nbits = 0;
    uint64_t lastSample = 0;
    bool bck = false, ws = false, active = false;
    void audio(Vtang_dock_sim &d, uint64_t t)
    {
        if (d.pcm_valid) {
            unsigned l = d.pcm_left, r = d.pcm_right;
            if (l == 0x2000 && r == 0xe000)
                ++audio8;
            if (l == 0x1234 && r == 0xdcbb)
                ++audio16;
            if (++sampleCount <= 1024)
                samples << t << ' ' << l << ' ' << r << '\n';
            if (lastSample && lastL == l && lastR == r && t - lastSample < 16000 &&
                ((l == 0x2000 && t - lastSample != 12000) ||
                 (l == 0x1234 && t - lastSample != 2000)))
                throw std::runtime_error("PCM period");
            lastSample = t;
            lastL = l;
            lastR = r;
        }
        // PT8211 latches both channels on the falling BCK edge at the
        // high-to-low WS transition, then sends right followed by left.
        if (ws && !d.ws) {
            active = true;
            left = prevL;
            right = prevR;
        }
        if (!bck && d.bck) {
            serial = serial * 2 + d.dac;
            if (++nbits == 16) {
                if (active && (serial & 65535) != (d.ws ? left : right))
                    throw std::runtime_error("PT8211 serializer");
                if (active && d.ws && (left || right))
                    ++serialized;
                nbits = 0;
            }
        }
        if (ws != d.ws)
            nbits = 0;
        prevL = d.pcm_left;
        prevR = d.pcm_right;
        ws = d.ws;
        bck = d.bck;
    }
    unsigned prevL = 0, prevR = 0;
    void compare_frame()
    {
        if (!frameMode || pixels != 640 * 480)
            return;
        int cx = frameMode >= 64 ? -1 : frameMode == 32 ? 307 : 637;
        int cy = frameMode >= 64 ? 0 : frameMode == 32 ? 203 : 478;
        for (int i = 0; i < 640 * 480; i++) {
            int x = i % 640 - cx, y = i / 640 - cy;
            unsigned ref = (x == 0 && (y == 0 || y == 1)) ? 0xff00
                           : (x == 1 && y == 0)           ? 0xffffff
                                                          : 0xff0000;
            unsigned got = image[i * 3] * 65536 + image[i * 3 + 1] * 256 + image[i * 3 + 2];
            if (ref != got)
                return;
        }
        save(frameMode == 64    ? "clip8.ppm"
             : frameMode == 128 ? "clip16.ppm"
             : frameMode == 32  ? "mouse.ppm"
             : frameMode == 8   ? "indexed.ppm"
                                : "rgb565.ppm");
        std::cerr << "[RGB exact " << frameMode << " frame " << frames << "]\n";
        matched |= frameMode;
        frameMode = 0;
    }
    static bool ends(const std::string &s, const std::string &key)
    {
        return s.size() >= key.size() && s.compare(s.size() - key.size(), key.size(), key) == 0;
    }
    void console(const std::string &s, uint64_t t, const std::vector<uint8_t> &ram)
    {
        if (ends(s, "Q Return to ROM"))
            biosFrame = frames + 2;
        if (ends(s, "HX VIDEO PASS") || ends(s, "HX MIX PASS"))
            textFrame = frames + 2;
        if (ends(s, "HX IRQ mask ")) {
            low.assign(ram.begin() + 0x1fc00, ram.begin() + 0x20000);
            high.assign(ram.end() - 524288, ram.end());
        }
        if (ends(s, "\n")) {
            size_t off = s.rfind("HX DMA ");
            if (off != s.npos && s.size() - off < 30 && s.find('\n', off) == s.size() - 1) {
                unsigned addr, len;
                if (std::sscanf(s.c_str() + off, "HX DMA %x %x", &addr, &len) == 2)
                    regions.push_back({addr, addr + len});
            }
        }
        if (ends(s, "# hinv -v\r") || ends(s, "# hinv -v\n"))
            hinv = true;
        if (hinv && ends(s, "# ")) {
            capture = frames + 2;
            hinv = false;
        }
        if (ends(s, "HX MIX START")) {
            mixing = true;
            nextInput = mixStart = t;
        }
        if (ends(s, "HX MIX END")) {
            mixing = false;
            std::cerr << "[mixed cycles " << t - mixStart << "]\n";
            std::cerr << "[mixed events " << eventCount << "]\n";
        }
        if (ends(s, "HX LED ON") || ends(s, "HX LED OFF"))
            key.press(0x58);
        if (ends(s, "HX EDIT READY")) {
            key.type('a');
            key.type('b');
            key.press(0x66);
            key.press(0x66);
        }
#ifdef HX_NET_TEST
        if (ends(s, "HX NO MBUF")) {
            Phy::Bytes packet(91);
            std::fill_n(packet.begin(),6,0xff);
            packet[6]=2;
            Phy::set(packet,12,0x88b5);
            phy.send(packet);
        }
        if (ends(s, "HX RATE 10"))
            phy.speed=10;
        if (ends(s, "HX RATE 100"))
            phy.speed=100;
        if (ends(s, "HX GROUP INJECT")) {
            Phy::Bytes b(60);
            const unsigned char da[6] = {1, 0, 0x5e, 0x11, 0x22, 0x33};
            std::copy_n(da, 6, b.begin());
            b[6] = 2;
            Phy::set(b, 12, 0x88b5);
            phy.send(b);
        }
        if (ends(s, "HX TX HOLD"))
            phy.hold_clock = true;
        if (ends(s, "HX TX RELEASE"))
            phy.hold_clock = false;
        if (ends(s, "HX RING SATURATE") || ends(s, "HX DMA SATURATE")) {
            const int count = ends(s, "HX DMA SATURATE") ? 106 : 40;
            phy.block_irq = true;
            phy.resume_at = phy.sent + count;
            Phy::Bytes b(60);
            std::fill_n(b.begin(), 6, 0xff);
            b[6] = 2;
            Phy::set(b, 12, 0x88b5);
            for (int i = 0; i < count; ++i) {
                b[14] = i;
                phy.send(b);
            }
        }
        if (ends(s, "HX RX PACE"))
            phy.foreign(16);
        if (ends(s, "HX RX POLL")) {
            phy.block_irq = true;
            Phy::Bytes local(60);
            std::fill_n(local.begin(), 6, 0xff);
            local[6] = 2;
            Phy::set(local, 12, 0x88b5);
            phy.send(local);
        }
        if (ends(s, "HX RX RESUME"))
            phy.block_irq = false;
        if (ends(s, "HX PHY SILENT"))
            phy.silent = true;
#endif
        if (ends(s, "HX FCS TEST"))
            phy.inject_errors();
        if (ends(s, "HX LINK OFF"))
            phy.link = false;
        if (ends(s, "HX LINK ON"))
            phy.link = true;
        if (ends(s, "HX IRQ TEST")) {
            key.queue(0x11c);
            mouse.queue(9);
            mouse.queue(0x104);
        }
        if (ends(s, "HX FRAME 8"))
            frameMode = 8;
        if (ends(s, "HX FRAME 16"))
            frameMode = 16;
        if (ends(s, "HX CLIP 8"))
            frameMode = 64;
        if (ends(s, "HX CLIP 16"))
            frameMode = 128;
        if (ends(s, "HX INPUT READY")) {
            frameMode = 32;
            for (unsigned b : {0x1c, 0xf0, 0x1c, 0xe1, 0x14, 0x77, 0xe1, 0xf0, 0x14, 0xf0, 0x77,
                               0xe0, 0x75, 0xe0, 0xf0, 0x75})
                key.queue(b);
            for (unsigned b : {0x2d, 7, 253})
                mouse.queue(b);
        }
        if (ends(s, "HX MOUSE SYNC")) {
            for (unsigned b : {0xc8, 1, 1, 0x1a, 247, 4})
                mouse.queue(b);
        }
    }
    PS2 key{"keyboard.log"}, mouse{"mouse.log"};
    bool present = std::getenv("LOCAL") != nullptr, oldpix = false;
    bool noMouse = std::getenv("NO_MOUSE") != nullptr;
    unsigned frames = 0, colored = 0, colors = 0, pixels = 0;
    uint64_t irqs[6] = {}, dma = 0, blits = 0;
    unsigned last_irq = 0;
    std::vector<unsigned char> image = std::vector<unsigned char>(640 * 480 * 3);
    void save(const char *name)
    {
        std::ofstream out(name, std::ios::binary);
        out << "P6\n640 480\n255\n";
        out.write((char *)image.data(), image.size());
    }
    void init(Vtang_dock_sim &d)
    {
        d.ps2_clk = d.ps2_data = 3;
        d.rmii_clk = 0;
        d.mdio_in = 1;
        d.rxd = 0;
        d.rx_valid = 0;
    }
    void tick(Vtang_dock_sim &d, uint64_t t, Uart &uart)
    {
#ifdef HX_RX_LATENCY
        // tick follows SYS. sent increments on the last RMII dibit, including FCS.
        stage(0, phy.sent, t);
        stage(1, d.rootp->tang_dock_sim__DOT__packets, t);
        stage(2, d.rootp->tang_dock_sim__DOT__acks, t);
        stage(3, d.rootp->tang_dock_sim__DOT__visible, t);
        stage(4, d.rootp->tang_dock_sim__DOT__returned, t);
#endif
#ifdef HX_NET_TEST
        d.block_eth_irq = phy.block_irq;
#endif
        if (mixing && t >= nextInput) {
            ++eventCount;
            nextInput = t + 24000000;
            key.press(0x1c);
            mouse.queue(8);
            mouse.queue(1);
            mouse.queue(2);
            // The enabled IXON discipline consumes START without editing the line.
            uart.input.push_back(17);
        }
        phy.mdio(d);
        audio(d, t);
        if (present) {
            key.tick(d, 1, t);
            if (!noMouse)
                mouse.tick(d, 2, t);
        }
        if (d.interrupts != last_irq) {
            for (unsigned i = 0; i < 6; i++)
                if ((d.interrupts & ~last_irq) & (1u << i))
                    ++irqs[i];
            last_irq = d.interrupts;
        }
        if (d.dma_req) {
            ++dma;
            memory(d.dma_pa, 64);
        }
        if (d.blit_req) {
            ++blits;
            memory(d.blit_pa, 16);
        }
        if (!oldpix && d.pixel_clk && d.de && d.x < 640 && d.y < 480) {
            unsigned j = (d.y * 640 + d.x) * 3;
            image[j] = d.rgb >> 16;
            image[j + 1] = d.rgb >> 8;
            image[j + 2] = d.rgb;
            colors += d.rgb != 0;
            ++pixels;
            if (d.x == 639 && d.y == 479) {
                ++frames;
                if (frames == capture)
                    save("hinv.ppm");
                if (frames == biosFrame)
                    save("bios.ppm");
                if (frames == textFrame)
                    save("restored.ppm");
                compare_frame();
                if (colors && pixels == 640 * 480 && !colored++) {
                    save("first.ppm");
                    std::cerr << "[RGB frame " << frames << " lit " << colors << "]\n";
                }
                colors = pixels = 0;
            }
        }
        oldpix = d.pixel_clk;
    }
    void report(const std::vector<uint8_t> &ram)
    {
        if (!low.empty()) {
            bool ok = std::equal(low.begin(), low.end(), ram.begin() + 0x1fc00) &&
                      std::equal(high.begin(), high.end(), ram.end() - 524288);
            std::cerr << "[reserved unchanged " << ok << "]\n";
        }
        save("last.ppm");
        std::cerr << "[DMA bytes " << bytes[0] << " " << bytes[1] << " " << bytes[2] << " "
                  << bytes[3] << " outside " << outside << "]\n";
        std::cerr << "[CHECK pixels " << matched << " U8 " << audio8 << " S16 " << audio16
                  << " DAC " << serialized << "]\n";
        std::cerr << "[PHY mdio " << phy.mdios << " arp " << phy.arp << " icmp " << phy.icmp
                  << " udp " << phy.udp << "]\n";
        std::cerr << "[RTL frames " << frames << " nonblack " << colored << " PS2 " << key.received
                  << "/" << mouse.received << " DMA " << dma << " blit " << blits << " IRQ";
        std::cerr << " RX_BL8=" << rxWrites;
        for (auto n : irqs)
            std::cerr << " " << n;
        std::cerr << "]\n";
    }
};
