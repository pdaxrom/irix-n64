    wire eth_en,eth_wr,eth_err,eth_raw;
    reg eth_irq;
    wire [15:0] eth_a;
    wire [31:0] eth_d,eth_q;
    wire [3:0] eth_be;
    wire [4:0] eth_sel;
`ifdef HX_NET_TEST
    always @(posedge clk) eth_irq<=initialized && eth_raw && !block_eth_irq;
`else
    always @(posedge clk) eth_irq<=initialized && eth_raw;
`endif
    tang_ethernet #(.EARLY_DECODE(1)) ethernet(.clk(clk),.reset(!initialized),
        .rmii_clk(rmii_clk),.rx_valid(rx_valid),.rxd(rxd),.phy_reset_n(phy_reset_n),
        .tx_enable(tx_enable),.txd(txd),.mdc(mdc),.mdio_low(mdio_low),.mdio_in(mdio_in & ~mdio_low),
        .accept(eth_en),.writing(eth_wr),.address(eth_a),.data(eth_d),.strobe(eth_be),
        .decode(eth_sel),.result(eth_q),.error(eth_err),.irq(eth_raw));
    tang_pt8211 audio_out(.clk(clk),.reset(!initialized),.left(pcm_left),.right(pcm_right),
        .bit_clock(bck),.word_select(ws),.serial_data(dac));
    assign pcm_valid=machine.scanout.pcm.frame_event;
    assign interrupts=machine.system.cpu_irq;
    assign dma_pa={dma_address,1'b0};
    assign dma_req=dma_valid && dma_ready;
    assign blit_req=blit_valid && blit_ready;
    assign blit_pa={blit_address,4'd0};
