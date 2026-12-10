/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SHUTTLE_SAVE_PROFILE_H
#define SHUTTLE_SAVE_PROFILE_H

#include <stdbool.h>
#include <stddef.h>

#define SHUTTLE_MAX_SAVE_SIZE (16 * 1024 * 1024)

bool shuttle_player_save(const unsigned char *bytes, size_t length);

#endif
