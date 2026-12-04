/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef CROWN_SD_POLICY_H
#define CROWN_SD_POLICY_H
/* Apply before any request reaches the controller, including raw MMC ioctls. */
static inline bool crown_sd_request_denied(bool read_only, unsigned int opcode,
                                         bool data_write)
{
    if (!read_only) return false;
    if (data_write) return true;
    switch (opcode) {
    case 24: case 25: case 26: case 27:
    case 32: case 33: case 35: case 36: case 38:
        return true;
    default:
        return false;
    }
}
#endif
