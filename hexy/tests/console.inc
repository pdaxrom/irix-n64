                transcript.put(char(byte)).flush();
#ifdef HX_NET_TEST
                if (byte == '\n' && (console.find("HX FAIL ") != std::string::npos ||
                                    console.find("PANIC:") != std::string::npos))
                    return 1;
#endif
#ifdef HX_DOCK
                hw.console(console,cycles,memory.bytes);
#endif
                if(commands && *commands && console.size()>=prompt+2 &&
                   console.compare(console.size()-2,2,"# ")==0 &&
                   console.find("SINGLE USER MODE")!=std::string::npos){
                    if(control_at)throw std::runtime_error("command ended before control byte");
                    const char *begin=commands;
                    while(*commands && *commands!='\n')++commands;
                    const std::string line(begin,commands);
                    if(*commands)++commands;
#ifdef HX_DOCK
                    if(hw.keyboard){
                        if(hw.capture>hw.frames)hw.key.next=cycles+HEXY_CPU_HZ/12;
                        for(char c:line)hw.key.type(c);
                        hw.key.type('\r');
                    }else
#endif
                    {
#ifdef HX_DOCK
                        // Keep a full scanout of hinv before the next line scrolls it.
                        if(hw.capture>hw.frames)uart.tx_idle=HEXY_CPU_HZ/12;
#endif
                        uart.input.insert(uart.input.end(),line.begin(),line.end());
                        uart.input.push_back('\r');
                    }
                    prompt=console.size();
                    if(line=="sleep 60" || line=="cat"){
                        control_at=cycles+3ULL*HEXY_CPU_HZ;
                        control_byte=line=="cat"?4:3;
                    }
                }
                // Isolated, passwordless fixture. Wait for the new termio mode.
                if(!single_enter && console.find("root password for Single User Mode): ")!=std::string::npos){
                    single_enter=true;
#ifdef HX_DOCK
                    if(hw.keyboard){
                        hw.key.next=cycles+HEXY_CPU_HZ/8;
                        hw.key.type('\r');
                    }else
#endif
                    {
                    uart.tx_idle=HEXY_CPU_HZ/8;
                    uart.input.push_back('\r');
                    }
                }
