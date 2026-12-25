#ifndef IP64_KDSP_H
#define IP64_KDSP_H

/* The device owns its DMA memory. The port counts interleaved frames
 * until the device retires them, including those already submitted. */
struct kdsp_output {
    const char *name, *label, *connector;
    unsigned channels;
    const unsigned *rates;     /* increasing, zero terminated */
    unsigned default_rate, block_frames;
    unsigned (*clock)(void);
    int (*start)(unsigned rate);
    unsigned (*queued)(void);
    /* Reserve a DMA slot for packed stereo s16 frames, left in bits 31..16. */
    unsigned *(*buffer)(void);
    void (*submit)(unsigned frames);
    void (*stop)(void);
};
extern const struct kdsp_output ip64_ai;
extern void kdsp_register(const struct kdsp_output *);
extern void ip64_ai_intr(void);
extern void ip64_ai_shutdown(void);
#endif
