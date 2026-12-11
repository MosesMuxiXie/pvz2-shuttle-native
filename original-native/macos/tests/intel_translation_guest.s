/* SPDX-License-Identifier: GPL-3.0-or-later */
.text
.globl arithmetic
.type arithmetic,@function
arithmetic:
    madd x0, x0, x1, x2
    ret
.size arithmetic, .-arithmetic
