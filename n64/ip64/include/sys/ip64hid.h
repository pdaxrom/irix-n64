/* IP64 /hw/ukbdN, /hw/umouseN and /hw/ugamepadN read ABI.
 * One complete, native-endian state per read. No USB wire structures. */
#ifndef IP64_HID_STATE_H
#define IP64_HID_STATE_H
#define IP64_HID_UNITS 4
#define IP64_HID_KEYBOARD 1
#define IP64_HID_MOUSE    2
#define IP64_HID_GAMEPAD  3
#define IP64_HID_TYPES    3
#define IP64_HID_NAMES { "ukbd", "umouse", "ugamepad" }

struct ip64_hid_state {
    unsigned kind, address, interface_number, sequence;
    unsigned char keys[32];  /* usage page 7 bitmap, byte 28 = modifiers */
    unsigned buttons;        /* button 1 in bit 0 */
    int dx, dy, wheel;        /* mouse motion since last read */
    int axis[8];              /* gamepad X,Y,Z,Rx,Ry,Rz,slider,dial, raw */
    int hat;                  /* direction starting at 0, -1 at rest */
};
#define IP64_KEY_DOWN(s,k) ((s)->keys[(k) >> 3] & (1u << ((k) & 7)))
#endif
