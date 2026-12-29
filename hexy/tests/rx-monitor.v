// Simulation only. Sample the synchronized publish pulse and SYS-side
// ownership changes, independently of the host's IRQ and socket counters.
    reg [63:0] ticks=0,first_rx=0,cpu_wait=0,ext_ticks=0;
    reg [63:0] arrival[0:127],worst_ack=0,worst_ddr=0,worst_return=0;
    reg [31:0] packets=0,acks=0,visible=0,returned=0,breaks=0,stores=0;
    reg previous_busy=0;
    wire [6:0] prod=ethernet.dma_status[6:0],cons=ethernet.dma_status[14:8];
    wire reserved=machine.system.classic_core.cpu.reservation;
    wire sc=machine.system.classic_core.cpu.m_sc;
    wire grant=machine.system.classic_core.cpu.d_bus_start;
    always @(posedge clk)begin
        ticks<=ticks+1;
        previous_busy<=rx_dma_store;
        if(initialized && previous_busy && reserved)$fatal(1,"LL reservation survived DMA");
        if(initialized && rx_dma_store && reserved)breaks<=breaks+1;
        if(initialized && sc && grant && rx_dma_store)$fatal(1,"SC granted during DMA");
        if(first_rx!=0)begin
            if(sc && grant)stores<=stores+1;
            if(cpu_valid && !cpu_ready)cpu_wait<=cpu_wait+1;
            if(rx_dma_store)ext_ticks<=ext_ticks+1;
        end
        if(initialized && ethernet.ring)begin
            if(ethernet.pulse[0])begin
                if(!first_rx)first_rx<=ticks;
                arrival[packets[6:0]]<=ticks;
                packets<=packets+1;
            end
            if(ethernet.ring_ready && ethernet.pop)begin
                if(acks>=packets)$fatal(1,"unowned HXR1 ACK");
                if(ticks-arrival[acks[6:0]]>worst_ack)worst_ack<=ticks-arrival[acks[6:0]];
                acks<=acks+1;
            end
            if(ethernet.dma_enabled && prod!=visible[6:0])begin
                if(prod!=visible[6:0]+7'd1 || visible>=acks)$fatal(1,"early DDR producer");
                if(ticks-arrival[visible[6:0]]>worst_ddr)worst_ddr<=ticks-arrival[visible[6:0]];
                visible<=visible+1;
            end
            if(ethernet.dma_enabled && cons!=returned[6:0])begin
                if(cons!=returned[6:0]+7'd1 || returned>=visible)$fatal(1,"early return");
                if(ticks-arrival[returned[6:0]]>worst_return)worst_return<=ticks-arrival[returned[6:0]];
                returned<=returned+1;
            end
        end
    end
    final begin
        $display("SYS rx=%0d ack=%0d ddr=%0d returned=%0d max=%0d/%0d/%0d",packets,acks,visible,returned,worst_ack,worst_ddr,worst_return);
        $display("SYS elapsed=%0d cpu_wait=%0d external=%0d ll_breaks=%0d sc=%0d",ticks-first_rx,cpu_wait,ext_ticks,breaks,stores);
    end
