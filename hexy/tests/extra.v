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
`ifdef HX_RX_DMA
    wire rx_dma_valid,rx_dma_write,rx_dma_ready,rx_dma_store;
    wire [26:4] rx_dma_address;
    wire [127:0] rx_dma_data;
    wire [15:0] rx_dma_mask;
    assign rx_dma_pa={rx_dma_address,4'b0};
    assign rx_dma_req=rx_dma_ready && rx_dma_write;
    tang_ethernet #(.EARLY_DECODE(1),.RX_BANKS(`HX_RX_DMA)) ethernet(
        .ddr_clk(ddr_clk),.dma_ready(rx_dma_ready),.dma_fault(fault),
        .dma_valid(rx_dma_valid),.dma_write(rx_dma_write),.dma_address(rx_dma_address),
        .dma_data(rx_dma_data),.dma_mask(rx_dma_mask),
`else
    assign rx_dma_req=0;
    assign rx_dma_pa=0;
    tang_ethernet #(.EARLY_DECODE(1)) ethernet(
`endif
        .clk(clk),.reset(!initialized),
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
