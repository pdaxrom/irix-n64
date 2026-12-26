#ifndef IP64_CART_H
#define IP64_CART_H
#define CART_ID 0x4e363443u
#define CART_BOARD_MASK 0x000fu
#define CAP_LED 0x0100u
#define CAP_RGB_LED 0x0200u
#define CAP_UART 0x0400u
#define CAP_USB 0x0800u
#define CAP_ADDR32 0x1000u
#define CAP_SI_EEPROM_RTC 0x2000u
#define CAP_SRAM_256K 0x4000u
#define CAP_CIC_AUTO 0x8000u
#define CAP_QUIET 0x10000u
#define CAP_IRQ 0x20000u
#define CAP_TXBUF 0x40000u
#define UART_CTRL 0x00
#define UART_RXTX 0x04
#define USB_CTRL 0x20
#define CART_SIGNATURE 0x30
#define CART_CAPS 0x34
#define RX_AVAIL 1u
#define TX_FREE 2u
#define QUIET 0x100u
#define RX_IRQ 0x200u
#define RX_PENDING 0x8000u
#define USB_ACTIVE 0x8010u
extern unsigned n64_caps, n64_irq_mask;
extern void n64_uart_control(unsigned value);
extern void n64_uart_drain(void);
extern void n64_cart_init(void), n64_cart_arm(void);
extern unsigned n64_write(const char *, unsigned);
extern void ipcu_rx_ready(void);
extern int n64_readable(void);
extern unsigned n64_try_write(const unsigned char *, unsigned);
extern int n64_getc(void), n64_cart_irq(void);
extern unsigned n64_pi_lock(void);
extern void n64_pi_unlock(unsigned), n64_pi_sync(void);
extern void ip64_io_report(const char *, unsigned, unsigned, unsigned);
extern void ip64_ssi_report(unsigned, unsigned, unsigned, unsigned);
extern int n64pi_bus_enter(char *);
extern void n64pi_bus_leave(char *);
extern void n64_usb_start(void);
extern unsigned n64usb_read_phys(unsigned);
extern void n64usb_write_phys(unsigned, unsigned);
extern int ip64_usb_host;
extern const char *ip64_usb_root;
extern void ip64_usbh_attach(void);
extern void ipum_queue_init(void);
extern void ipum_service(int), ipum_wake(void);
extern void usbn_host_attach(const unsigned char *), usbn_host_detach(void);
extern int usbn_host_running(void), usbn_host_work(void), usbn_host_pending(void);
extern int ipnet_send(unsigned char *, unsigned);
extern void usbn_input(int, const unsigned char *, unsigned);
extern int usbn_rx_full(void), usbn_hw_rx_resume(void);
extern void usbn_input_error(int), usbn_link_reset(int), usbn_tx_done(int, int);
extern int usbn_hw_init(int, unsigned char *);
extern int usbn_hw_send(int, const unsigned char *, unsigned);
extern void usbn_hw_poll(void), usbn_poll(void);
extern void usbnattach(int);
extern int n64_usb_active;
extern void n64cart_usb_shutdown(void);
extern int ip64_flash_idle(void);
extern int ip64_sector_begin(void);
extern void ip64_sector_end(void);
extern unsigned ip64_flash_info(unsigned *);
extern int ip64_flash_read(unsigned, unsigned char *, unsigned);
extern int ip64_flash_replace(unsigned, const unsigned char *);
extern int ip64_flash_writable(void);
extern unsigned ip64_root_slot, ip64_root_first, ip64_rom_size, ip64_fw_size;
extern const unsigned char *ip64_rom_map;
extern int ip64_root_probe_path(const char *);
extern unsigned ip64_root_bytes;
extern int ip64_root_probe(void);
extern int ip64_root_read(unsigned, unsigned char *, unsigned);
#endif
