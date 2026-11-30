/* SPDX-License-Identifier: GPL-3.0-only */
/* The handhelds in the tree, in config/handhelds' order: written from it
 * by tools/handhelds.py (make device-files). Do not edit; change
 * config/handhelds and write it again (make check-devicegen holds it).
 *
 * ZY_HANDHELDS(X) calls X(id) once a handheld, so a list of every one is
 * made from the one list: src/profile.c's linked profiles, profile.h's
 * and build.h's externs, tools/devicegen.c's builds. A device build
 * still links its own profile alone (src/profile.c). */
#ifndef ZYPEROS_DEVICE_HANDHELDS_H
#define ZYPEROS_DEVICE_HANDHELDS_H

#define ZY_HANDHELDS(X) X(pixel2) X(brick) X(smartpro) X(r36s) X(rg35xxsp)

#endif
