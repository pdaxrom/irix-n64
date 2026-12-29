                if(console.size()>=2 && console.compare(console.size()-2,2,"# ")==0 && step<5){
                    static const char *cmds[]={"ifconfig te0 10.0.0.1 netmask 255.255.255.0 up\r",
                        "ping 10.0.0.2 56 1\r","udpcheck\r","udpcheck\r","echo ULTRIX NETWORK  VERIFIED\r"};
                    if(step==3){
                        if(console.find("ULTRIX UDP 8/8 PASS")==std::string::npos)
                            throw std::runtime_error("guest UDP");
                        hw.phy.link=false;
                        dropUntil=cycles+130000000;
                        uart.tx_idle=260000000;
                    }else uart.tx_idle=1000000;
                    std::string line(cmds[step++]);
                    uart.input.insert(uart.input.end(),line.begin(),line.end());
                }
