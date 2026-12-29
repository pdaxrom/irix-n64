    /* Move data towards lower LBAs only. The source must remain intact
     * during this command, so an interrupted request is safe to repeat. */
    if (op == P20_COPY && length == 12) {
        static uint32_t staged[HG_SD_MAX_CLEAR * (SECTOR / 4)];
        uint32_t src = SWAP(input[0]), expected = SWAP(input[2]);
        count = SWAP(input[1]);
        if (!count || count > HG_SD_MAX_CLEAR ||
            lba < ROOT_START || lba >= ROOT_END || count > ROOT_END - lba ||
            src < lba + count || src >= ROOT_END || count > ROOT_END - src) {
            reply(op,seq,HG_BOOT_RANGE,0);
            return;
        }
        for (i = 0; i < count; ++i) {
            int e = sd_read_sector(card,src+i,(uint8_t *)(staged+i*(SECTOR/4)));
            if (e) {
                reply(op,seq,0x100u+e,0);
                return;
            }
        }
        /* PMAX boot_crc consumes bytes in image order on either CPU. */
        if (boot_crc((const uint8_t *)staged,count*SECTOR) != expected) {
            reply(op,seq,HG_BOOT_CRC,0);
            return;
        }
        int e = install(card,lba,staged,count,0);
        reply(op,seq,e ? 0x100u+e : 0,e ? 0 : count);
        return;
    }
