    Devices hw;
    hw.init(dut);
    std::ifstream kernel("root.bin",std::ios::binary);
    std::vector<unsigned char> img{std::istreambuf_iterator<char>(kernel),{}};
    if (img.empty() || img.size() > 8*1024*1024) throw std::runtime_error("RAM root");
    std::fill(memory.bytes.begin(),memory.bytes.end(),0);
    std::copy(img.begin(),img.end(),memory.bytes.begin()+0x30000);
    const unsigned bi[]={0x504d4158,1,32,0x01000000,96000000,48000000,0x10000000,115200};
    for (unsigned i=0;i<8;i++) for(unsigned j=0;j<4;j++)
        memory.bytes[0x1fc00+4*i+j]=bi[i]>>(8*j);
    uart.tx_gap=125000;
    unsigned step=0;
    uint64_t dropUntil=0;
