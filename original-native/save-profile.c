/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "save-profile.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct rton_string {
    const unsigned char *bytes;
    size_t size;
};

struct rton_strings {
    struct rton_string *entries;
    size_t count;
    size_t capacity;
};

struct rton_reader {
    const unsigned char *cursor;
    const unsigned char *end;
    struct rton_strings strings[2];
    bool player_info;
};

enum object_kind { OBJECT_VALUE, ROOT_OBJECT, PROFILE_OBJECT };

static int rton_byte(struct rton_reader *reader)
{
    if (reader->cursor == reader->end) return -1;
    return *reader->cursor++;
}

static bool rton_skip(struct rton_reader *reader, uint64_t bytes)
{
    if (bytes > (size_t)(reader->end - reader->cursor)) return false;
    reader->cursor += (size_t)bytes;
    return true;
}

static bool rton_varint(struct rton_reader *reader, uint64_t *value)
{
    *value = 0;
    for (unsigned shift = 0; shift < 64; shift += 7) {
        int byte = rton_byte(reader);
        if (byte < 0 || (shift == 63 && byte > 1)) return false;
        *value |= (uint64_t)(byte & 127) << shift;
        if (byte < 128) return true;
    }
    return false;
}

static bool rton_literal(struct rton_reader *reader, bool unicode, struct rton_string *result)
{
    uint64_t length;
    if (unicode && !rton_varint(reader, &length)) return false;
    if (!rton_varint(reader, &length)) return false;
    const unsigned char *start = reader->cursor;
    if (!rton_skip(reader, length)) return false;
    *result = (struct rton_string){start, (size_t)length};
    return true;
}

static bool rton_string(struct rton_reader *reader, int type, struct rton_string *result)
{
    if (type == 0x81 || type == 0x82) return rton_literal(reader, type == 0x82, result);
    if (type < 0x90 || type > 0x93) return false;
    struct rton_strings *table = &reader->strings[(type - 0x90) / 2];
    if (type & 1) {
        uint64_t index;
        if (!rton_varint(reader, &index) || index >= table->count) return false;
        *result = table->entries[index];
        return true;
    }
    if (!rton_literal(reader, type == 0x92, result)) return false;
    if (table->count == table->capacity) {
        size_t capacity = table->capacity ? 2 * table->capacity : 32;
        struct rton_string *entries = realloc(table->entries, capacity * sizeof *entries);
        if (!entries) return false;
        table->capacity = capacity;
        table->entries = entries;
    }
    table->entries[table->count++] = *result;
    return true;
}

static bool string_is(struct rton_string value, const char *expected)
{
    return value.size == strlen(expected) && !memcmp(value.bytes, expected, value.size);
}

static bool rton_value(struct rton_reader *reader, int type, unsigned depth);
static bool rton_object(struct rton_reader *reader, unsigned depth, enum object_kind kind);

static bool rton_array(struct rton_reader *reader, unsigned depth, bool profiles)
{
    uint64_t count;
    if (rton_byte(reader) != 0xfd || !rton_varint(reader, &count) ||
        count > (size_t)(reader->end - reader->cursor)) return false;
    for (uint64_t index = 0; index < count; ++index) {
        int type = rton_byte(reader);
        if (profiles) {
            if (type != 0x85 || !rton_object(reader, depth + 1, PROFILE_OBJECT)) return false;
        } else if (!rton_value(reader, type, depth + 1)) {
            return false;
        }
    }
    return rton_byte(reader) == 0xfe;
}

static bool rton_object(struct rton_reader *reader, unsigned depth, enum object_kind kind)
{
    bool player = false;
    bool has_data = false;
    for (int type = rton_byte(reader); type != 0xff; type = rton_byte(reader)) {
        struct rton_string key;
        if (!rton_string(reader, type, &key)) return false;
        type = rton_byte(reader);
        if (kind == ROOT_OBJECT && string_is(key, "objects")) {
            if (type != 0x86 || !rton_array(reader, depth + 1, true)) return false;
        } else if (kind == PROFILE_OBJECT && string_is(key, "objclass")) {
            struct rton_string value;
            if (!rton_string(reader, type, &value)) return false;
            player = string_is(value, "PlayerInfo");
        } else {
            if (kind == PROFILE_OBJECT && string_is(key, "objdata")) has_data = type == 0x85;
            if (!rton_value(reader, type, depth + 1)) return false;
        }
    }
    if (player && has_data) reader->player_info = true;
    return true;
}

static bool rton_value(struct rton_reader *reader, int type, unsigned depth)
{
    if (depth > 64) return false;
    uint64_t number;
    struct rton_string ignored;
    switch (type) {
    case 0x00: case 0x01: case 0x09: case 0x0b: case 0x11: case 0x13:
    case 0x21: case 0x23: case 0x27: case 0x41: case 0x43: case 0x47: case 0x84:
        return true;
    case 0x08: case 0x0a:
        return rton_skip(reader, 1);
    case 0x10: case 0x12:
        return rton_skip(reader, 2);
    case 0x20: case 0x22: case 0x26:
        return rton_skip(reader, 4);
    case 0x40: case 0x42: case 0x46:
        return rton_skip(reader, 8);
    case 0x24: case 0x25: case 0x28: case 0x29:
    case 0x44: case 0x45: case 0x48: case 0x49:
        return rton_varint(reader, &number);
    case 0x83:
        /* RTID is either empty, a numeric id, or a pair of strings. */
        switch (rton_byte(reader)) {
        case 0: return true;
        case 2: return rton_literal(reader, true, &ignored) && rton_varint(reader, &number) &&
                       rton_varint(reader, &number) && rton_skip(reader, 4);
        case 3: return rton_literal(reader, true, &ignored) && rton_literal(reader, true, &ignored);
        default: return false;
        }
    case 0x85:
        return rton_object(reader, depth, OBJECT_VALUE);
    case 0x86:
        return rton_array(reader, depth, false);
    default:
        return rton_string(reader, type, &ignored);
    }
}

bool shuttle_player_save(const unsigned char *bytes, size_t length)
{
    if (length < 13 || memcmp(bytes, "RTON\1\0\0\0", 8) ||
        memcmp(bytes + length - 4, "DONE", 4)) return false;
    struct rton_reader reader = {.cursor = bytes + 8, .end = bytes + length - 4};
    bool valid = rton_object(&reader, 0, ROOT_OBJECT) && reader.cursor == reader.end &&
                 reader.player_info;
    free(reader.strings[0].entries);
    free(reader.strings[1].entries);
    return valid;
}
