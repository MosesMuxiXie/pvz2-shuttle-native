/* SPDX-License-Identifier: GPL-2.0-or-later
 * Startup diagnostic derived from Reflourished-Darwin's x64-starttest.
 * All paths are supplied by the caller. No Reflourished driver offsets are used.
 */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include "husk-tl-jni.h"
#include "husk-tl-ld.h"
#include "husk-tl-xmem.h"
#include "husk-tl-x64.h"

void tl_set_data_dir(const char *);
void tl_win_install_crash_handler(void);

/* The headless diagnostic has no render loop. The runtime sampler queries it. */
unsigned long tl_pvz2_frames(void) { return 0; }

int main(int argc, char **argv)
{
    if (argc != 4) {
        fprintf(stderr, "usage: shuttle-probe <verified APK> <data dir> <cache dir>\n");
        return 2;
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    tl_set_data_dir(argv[2]);
    tl_win_install_crash_handler();
    char err[320] = "";
    if (!tl_xmem_open((size_t)1536 << 20, err, sizeof err) ||
        !tl_x64_open(err, sizeof err) || !tl_ld_add_apk(argv[1])) {
        fprintf(stderr, "could not initialize the ELF loader: %s\n", err);
        return 1;
    }
    tl_jni_init();
    const char *names[] = {"libc++_shared.so", "libNimble.so", "libPVZ2.so", "libczProject.so"};
    tl_lib *libs[4];
    for (size_t i = 0; i < 4; i++) {
        libs[i] = tl_ld_load(names[i]);
        if (!libs[i]) {
            fprintf(stderr, "ELF load failed for %s\n", names[i]);
            return 1;
        }
        printf("Loaded %s\n", names[i]);
    }
    printf("Unresolved imports: %zu\n", tl_ld_unresolved_count());
    if (!tl_x64_translate(argv[3], err, sizeof err)) {
        fprintf(stderr, "Translation failed: %s\n", err);
        return 1;
    }
    void *version = tl_ld_sym(libs[2], "sqlite3_libversion_number");
    if (!version) return 1;
    int result = (int)tl_guest_call0((uintptr_t)version, "i");
    printf("libPVZ2 sqlite3_libversion_number: %d\n", result);
    if (result != 3016002) return 1;
    for (size_t i = 0; i < 4; i++) {
        printf("Initializing %s\n", names[i]);
        if (!tl_ld_init(libs[i])) return 1;
        void *onload = tl_ld_sym(libs[i], "JNI_OnLoad");
        if (!onload) continue;
        int jni = (int)tl_guest_call((uintptr_t)onload, "ill", (uintptr_t)tl_jni_vm(), 0);
        printf("%s JNI_OnLoad: %#x\n", names[i], jni);
        if (jni < 0x10001 || jni > 0x10008) return 1;
    }
    return 0;
}
