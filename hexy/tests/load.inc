    if(const char *path=std::getenv("IP63_PRELOAD")){
        std::ifstream f(path,std::ios::binary);
        std::vector<unsigned char> raw{std::istreambuf_iterator<char>(f),{}};
        if(raw.empty() || raw.size()>0x2ee0000) throw std::runtime_error("bad preload");
        std::fill(memory.bytes.begin(),memory.bytes.end(),0);
        std::copy(raw.begin(),raw.end(),memory.bytes.begin()+0x20000);
        auto word=[&](unsigned offset,unsigned val) {
            for(unsigned i=0;i<4;i++)memory.bytes[offset+i]=val>>(24-i*8);
        };
        const unsigned info[]={0x504d4158,1,32,0x08000000,96000000,48000000,0x10000000,115200};
        for(int i=0;i<8;i++)word(0x1fc00+i*4,info[i]);
        word(0x1fd00,0x8001fe00);word(0x1fd10,0x8001fe20);word(0x1fd14,0x8001fe40);
        std::strcpy((char*)memory.bytes.data()+0x1fe00,"sd0p2:/unix");
        std::strcpy((char*)memory.bytes.data()+0x1fe20,"kernname=/unix");
        std::strcpy((char*)memory.bytes.data()+0x1fe40,"initstate=s");
        if(std::getenv("IP63_EBR")){
            word(0x1fd18,0x8001fe60);
            std::strcpy((char*)memory.bytes.data()+0x1fe60,"root=sd0p5");
        }
        std::cerr<<"DEBUG preload without ROM/BIOS\n";
    }
    unsigned counts[32]={};
    const char *commands=std::getenv("IP63_COMMANDS");
    size_t prompt=0;
    unsigned gpr[32]={},last_pc=0;
    std::unordered_map<unsigned,std::string> trace;
    std::ifstream symbols("out/ip63/trace.txt");
    unsigned addr;std::string name;
    while(symbols>>std::hex>>addr>>name)trace[addr]=name;
    unsigned seen_bad=0;
    std::ofstream transcript("uart.log");
    uint64_t control_at=0;
    uint8_t control_byte=0;
    unsigned previous_count=0;
    bool asids[256]={};
    bool single_enter=false;
