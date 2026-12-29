        .ps2_clock_in(ps2_clk & ~clock_low),.ps2_data_in(ps2_data & ~data_low),
        .ps2_clock_low(clock_low),.ps2_data_low(data_low),
        .pixel_rgb(rgb),.pixel_x(x),.pixel_y(y),.pixel_de(de),.vga_hsync(hs),.vga_vsync(vs),
        .video_underrun(underrun),.pcm_left(pcm_left),.pcm_right(pcm_right),
`ifdef HX_RX_DMA
        .ethernet_store(rx_dma_store),
`endif
        .ethernet_accept(eth_en),.ethernet_write(eth_wr),.ethernet_address(eth_a),
        .ethernet_data(eth_d),.ethernet_strobe(eth_be),.ethernet_decode(eth_sel),
        .ethernet_result(eth_q),.ethernet_error(eth_err),.ethernet_irq(eth_irq),
