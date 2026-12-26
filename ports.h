#ifndef PORTS_H
#define PORTS_H

static inline unsigned char port_byte_in(unsigned short port) {
    unsigned char result;
    __asm__ volatile ("in %%dx, %%al" : "=a" (result) : "d" (port) : "memory");
    return result;
}

static inline void port_byte_out(unsigned short port, unsigned char data) {
    __asm__ volatile ("out %%al, %%dx" : : "a" (data), "d" (port) : "memory");
}

static inline unsigned short port_word_in(unsigned short port) {
    unsigned short result;
    __asm__ volatile ("in %%dx, %%ax" : "=a" (result) : "d" (port) : "memory");
    return result;
}

static inline void port_word_out(unsigned short port, unsigned short data) {
    __asm__ volatile ("out %%ax, %%dx" : : "a" (data), "d" (port) : "memory");
}

#endif
