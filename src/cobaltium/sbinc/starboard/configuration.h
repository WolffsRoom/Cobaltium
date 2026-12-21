/* shim for the reference Starboard 18 headers (C, ARM EABI) */
#ifndef VB_SB_CONFIGURATION_H
#define VB_SB_CONFIGURATION_H
#define SB_C_FORCE_INLINE static inline __attribute__((always_inline))
#define SB_PRINTF_FORMAT(a,b) __attribute__((format(printf,a,b)))
#define SB_NORETURN __attribute__((noreturn))
#endif
