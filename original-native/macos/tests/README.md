# Intel macOS translation probe

From `original-native`, run `bash macos/tests/test_intel_translation.sh`. The script uses Xcode, verifies the same pinned ScarletNX archive as `build-probe.sh`, and extracts three headers. You can pass the path to an existing checkout of that revision to use its headers offline.

The probe builds an x86_64 Mach-O executable and dylib, then loads the dylib and calls the translated AArch64 guest function at `0x1000` through ScarletNX's ABI 18 descriptor. It checks guest results `47`, `2099` and `15` and return address `0x2040` for every call. `build_host.py` runs the probe on native Intel macOS before compiling the x86_64 host, using the pinned ScarletNX headers from the build directory.

The sole guest function performs integer multiply-add and returns. The test covers ahead-of-time code for this function and its descriptor on Darwin x86_64. The game host, Android imports, guest callbacks and lazy recompilation lie outside this probe's scope.

## Regenerate the LLVM IR fixtures

The two `.ll` files are ScarletNX's saved LLVM IR from the synthetic AArch64 ELF assembled from `intel_translation_guest.s`. They were generated on Windows x64 with LLVM 23.1.5 and ScarletNX commit `f5c2fa84d52f75744739c3ad8edef79217f5a42c`, using Reflourished-Darwin's Windows patch as applied by `build-probe.sh`. The Darwin script supplies its own target triple and drops Windows-only annotations and the `nuw` GEP flag for compatibility with Xcode's IR reader.

From `original-native` in MSYS2 CLANG64, run `bash build-probe.sh` to build the pinned recompiler, then run the commands below. The emitter expects relative input and output filenames when its working directory's path uses characters outside the Windows active code page.

```bash
tests="$PWD/macos/tests"
build="$(cd "${SHUTTLE_BUILD_DIR:-build}" && pwd)"
snx="$build/ScarletNX-f5c2fa84d52f75744739c3ad8edef79217f5a42c"
llvm="$(llvm-config --prefix)"
out="$(mktemp -d)"
mkdir "$out/ir"
clang -target aarch64-linux-gnu -c "$tests/intel_translation_guest.s" -o "$out/guest.o"
llvm-objcopy --only-section=.text -O binary "$out/guest.o" "$out/guest.text"
clang -O2 -Wall -Wextra -Werror -I "$snx/src" "$tests/emit_intel_translation_ir.c" \
    "$snx/build/lib/recompiler-library/libscarletnx-recompiler.a" "$llvm/lib/libLLVM-23.dll.a" \
    -ladvapi32 -o "$out/emit.exe"
(cd "$out" && ./emit.exe guest.text ir)
for name in code_000.ll module.ll; do
    diff --strip-trailing-cr -u "$tests/fixtures/intel-translation/$name" "$out/ir/$name"
done
```
