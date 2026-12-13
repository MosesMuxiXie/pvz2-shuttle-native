/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../obb-upgrade.h"
#ifdef _WIN32
#include <wchar.h>
#define READ(p) _wfopen(p, L"rb")
#define CREATE(p) _wfopen(p, L"wbx")
#define REMOVE(p) _wremove(p)
int wmain(int argc, wchar_t **argv)
#else
#define READ(p) fopen(p, "rb")
#define CREATE(p) fopen(p, "wbx")
#define REMOVE(p) remove(p)
int main(int argc, char **argv)
#endif
{
    if (argc != 4) return 1;
    FILE *base = READ(argv[1]);
    FILE *delta = READ(argv[2]);
    FILE *dest = base && delta ? CREATE(argv[3]) : NULL;
    int ok = dest && upgrade_obb(base, delta, dest);
    if (base) fclose(base);
    if (delta) fclose(delta);
    if (dest && fclose(dest) != 0) ok = 0;
    if (dest && !ok) REMOVE(argv[3]);
    return ok ? 0 : 1;
}
