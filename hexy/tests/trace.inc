#define CORE(field) dut.rootp->tang_dock_sim__DOT__machine__DOT__system__DOT__classic_core__DOT__cpu__DOT__##field
        if(CORE(gpr_write) && CORE(gpr_dest))gpr[CORE(gpr_dest)]=CORE(gpr_data);
        if((dut.profile_flags&64) && dut.profile_pc!=last_pc){
            last_pc=dut.profile_pc;
            auto h=trace.find(last_pc);
#ifdef HX_RX_LATENCY
            if(h!=trace.end() && h->second=="ether_input"){
                std::cerr<<"[rxstack "<<std::dec<<cycles<<"]\n";
                h=trace.end();
            }
#endif
            if(h!=trace.end() && h->second=="siglvl" && seen_bad++<12)
                std::cerr<<"[init siglvl "<<gpr[4]<<" epc "<<std::hex<<dut.debug_epc<<" va "<<dut.debug_badvaddr<<std::dec<<"]\n";
            if(h!=trace.end() && seen_bad>12 && (h->second=="siglvl" || h->second=="sigreturn" || h->second=="sigtouthread" || h->second=="post_sig"))h=trace.end();
            if(h!=trace.end()){
                std::cerr<<"[kernel "<<cycles<<" "<<h->second<<std::hex<<" ra "<<gpr[31]<<" sp "<<gpr[29];
                for(unsigned r=4;r<8;r++){
                    unsigned a=gpr[r];
                    std::cerr<<" "<<a;
                    if(a>=0x80020000 && a<0x80800000){
                        for(unsigned j=0;j<120;j++){
                            unsigned c=memory.bytes[a-0x80000000+j];
                            if(c==10 || c==13) c=' ';
                            if(c<32 || c>126)break;
                            std::cerr<<char(c);
                        }
                    }
                }
                std::cerr<<std::dec<<"]\n";
            }
        }
#undef CORE
