/* IRIX getty and the default VERASE use Ctrl-H. Both the PMAX Set 2
 * decoder and the N64 USB keymap return DEL for the Backspace key.
 * Apply only to decoded keyboard text, never to raw events or UART. */
#ifndef IRIX_TTY_KEY_H
#define IRIX_TTY_KEY_H
static int ipcu_keyboard_char(int ch)
{
    return ch == 127 ? '\b' : ch;
}
#endif
