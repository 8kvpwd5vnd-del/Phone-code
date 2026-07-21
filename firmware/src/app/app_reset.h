#ifndef APP_RESET_H
#define APP_RESET_H

/* Software reset via SYSKEY unlock + RSWRST. Does not return. */
void APP_Reset_Now(void) __attribute__((noreturn));

#endif /* APP_RESET_H */
