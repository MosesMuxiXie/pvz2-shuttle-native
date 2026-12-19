/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SHUTTLE_SESSION_H
#define SHUTTLE_SESSION_H
#include <stddef.h>
#include <stdint.h>
void shuttle_session_start(const char *folder);
void shuttle_session_end(int failed);
void shuttle_memory_profile(int enabled);
size_t shuttle_texture_budget(void);
int shuttle_watch(const char *pid);
void shuttle_frame(int success);
void shuttle_texture(unsigned id, uint64_t bytes);
void shuttle_allocated(int64_t delta, int failed);
int shuttle_diagnostic_line(const char *line);
void shuttle_network(uint64_t token, const char *resource, const char *status, const char *type,
                     const unsigned char *body, size_t length, int code);
#endif
