/**
 * @file        cell_version.h
 * @brief       The version of cell, written by libNIMA from libnima.yml.
 *
 * Change version: in libnima.yml, not this file. libNIMA writes it again on every
 * install, and its editor whenever it saves libnima.yml.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef CELL_VERSION_H
#define CELL_VERSION_H

#define CELL_VERSION_MAJOR      6
#define CELL_VERSION_MINOR      0
#define CELL_VERSION_PATCH      0

/** The version as one number, for #if CELL_VERSION >= CELL_VERSION_OF(1, 2, 0). */
#define CELL_VERSION_OF(major, minor, patch)  ((major) * 65536UL + (minor) * 256UL + (patch))
#define CELL_VERSION            CELL_VERSION_OF(CELL_VERSION_MAJOR, CELL_VERSION_MINOR, CELL_VERSION_PATCH)

/** The version as text, such as "1.2.0", made from the three numbers. */
#define CELL_VERSION_STRING     CELL_VERSION_TEXT(CELL_VERSION_MAJOR) "." \
                                CELL_VERSION_TEXT(CELL_VERSION_MINOR) "." \
                                CELL_VERSION_TEXT(CELL_VERSION_PATCH)
#define CELL_VERSION_TEXT(x)    CELL_VERSION_TEXT_(x)
#define CELL_VERSION_TEXT_(x)   #x

#endif /* CELL_VERSION_H */
