/* Cheater OS base types for freestanding Mach-O userspace. */
#ifndef CHEATER_TYPES_H
#define CHEATER_TYPES_H

typedef unsigned long      cheater_size_t;
typedef long               cheater_ssize_t;
typedef long               cheater_off_t;
typedef int                cheater_pid_t;
typedef unsigned int       cheater_uid_t;
typedef unsigned int       cheater_gid_t;
typedef unsigned short     cheater_mode_t;
typedef unsigned long      cheater_uintptr_t;
typedef unsigned char      cheater_uint8_t;
typedef unsigned short     cheater_uint16_t;
typedef unsigned int       cheater_uint32_t;
typedef int                cheater_int32_t;
typedef unsigned long long cheater_uint64_t;
typedef long               cheater_int64_t;

#define CHEATER_NULL ((void *)0)

#endif
