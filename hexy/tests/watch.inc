#define CPU(field) dut.rootp->tang_dock_sim__DOT__machine__DOT__system__DOT__classic_core__DOT__cpu__DOT__##field
#define TLB(field) CPU(paired__DOT__tlb__DOT__##field)
        const unsigned count_now=CPU(count);
        if(count_now<previous_count && previous_count>=0xfffffff0u)
            std::cout<<"[Count wrap cycle "<<cycles<<"]\n"<<std::flush;
        previous_count=count_now;
        if((dut.debug_status & 0x1e)==0x10 && !asids[TLB(entry_hi)&255]){
            asids[TLB(entry_hi)&255]=true;
            std::cerr<<"[user ASID "<<(TLB(entry_hi)&255)<<" cycle "<<cycles<<"]\n";
        }
        if(dut.cpu_trap){
            unsigned c=(dut.debug_cause>>2)&31, n=++counts[c];
            if(n<=4 || !(n&(n-1)) || ((c>=4 && c!=8 && c!=11) && n<24))
                std::cerr<<"[trap "<<c<<" #"<<n<<" cycle "<<cycles<<std::hex<<" epc "<<dut.debug_epc
                  <<" cause "<<dut.debug_cause<<" sr "<<dut.debug_status<<" va "<<dut.debug_badvaddr
                  <<" hi "<<TLB(entry_hi)<<" lo0 "<<TLB(lo0)<<" lo1 "<<TLB(lo1)<<" ctx "<<TLB(ctx)
                  <<" sp "<<gpr[29]<<" ra "<<gpr[31]<<std::dec<<"]\n";
        }
        if(cycles && cycles%10000000==0)
            std::cerr<<"[pc "<<std::hex<<dut.debug_pc<<" sr "<<dut.debug_status<<std::dec
                     <<" cycle "<<cycles<<" reads "<<card.reads<<"]\n";
        if(control_at && cycles>=control_at){
#ifdef HX_DOCK
            if(hw.keyboard)hw.key.type(control_byte);else
#endif
            uart.input.push_back(control_byte);
            std::cerr<<"[UART control "<<unsigned(control_byte)<<" at "<<cycles<<"]\n";
            control_at=0;
        }
#undef TLB
#undef CPU
