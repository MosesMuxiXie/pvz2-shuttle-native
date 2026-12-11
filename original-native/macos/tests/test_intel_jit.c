/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common/cpu/recompiler/llvm/code_loader.h"
#include "common/cpu/recompiler/llvm/ir.h"
#include "common/cpu/recompiler/llvm/rtlib_object.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#if !defined(__APPLE__) || !defined(__x86_64__)
#error This test executes ScarletNX's ELF JIT on x86_64 Darwin.
#endif

static int emit_update(unsigned char **bytes, size_t *size, char *error, size_t error_size)
{
    SnxIr *ir = snx_ir_new_jit("intel-jit-smoke", '0', error, error_size);
    if (!ir) return -1;

    LLVMTypeRef word = LLVMInt64TypeInContext(ir->ctx);
    LLVMValueRef bias = LLVMAddGlobal(ir->mod, word, "jit_bias");
    LLVMSetInitializer(bias, LLVMConstInt(word, 7, 0));
    LLVMSetGlobalConstant(bias, 1);
    LLVMValueRef total = LLVMAddGlobal(ir->mod, word, "jit_total");
    LLVMSetInitializer(total, LLVMConstInt(word, 3, 0));

    LLVMTypeRef real = LLVMFloatTypeInContext(ir->ctx);
    LLVMTypeRef round_signature = LLVMFunctionType(real, &real, 1, 0);
    LLVMValueRef round_value = LLVMAddFunction(ir->mod, "roundf", round_signature);
    LLVMTypeRef signature = LLVMFunctionType(word, &word, 1, 0);
    LLVMValueRef entry = LLVMAddFunction(ir->mod, "jit_update", signature);
    LLVMPositionBuilderAtEnd(ir->b, LLVMAppendBasicBlockInContext(ir->ctx, entry, "entry"));

    LLVMValueRef argument = LLVMBuildSIToFP(ir->b, LLVMGetParam(entry, 0), real, "as_float");
    LLVMValueRef fractional = LLVMBuildFSub(ir->b, argument, LLVMConstReal(real, 0.5), "fractional");
    LLVMValueRef rounded = LLVMBuildCall2(ir->b, round_signature, round_value, &fractional, 1, "rounded");
    LLVMValueRef offset = LLVMBuildLoad2(ir->b, word, bias, "bias");
    LLVMSetVolatile(offset, 1);
    LLVMValueRef current = LLVMBuildLoad2(ir->b, word, total, "total");
    LLVMValueRef rounded_integer = LLVMBuildFPToSI(ir->b, rounded, word, "as_integer");
    LLVMValueRef increment = LLVMBuildAdd(ir->b, rounded_integer, offset, "increment");
    LLVMValueRef updated = LLVMBuildAdd(ir->b, current, increment, "updated");
    LLVMBuildStore(ir->b, updated, total);
    LLVMBuildRet(ir->b, updated);

    int result = snx_ir_object(ir, '0', bytes, size, error, error_size);
    snx_ir_free(ir);
    return result;
}

int main(void)
{
    char error[1024] = {0};
    if (snx_ir_init(error, sizeof(error))) {
        fprintf(stderr, "LLVM init: %s\n", error);
        return EXIT_FAILURE;
    }
    SnxCodeLoader *loader = snx_code_loader_new(1u << 20, error, sizeof(error));
    if (!loader) {
        fprintf(stderr, "Native JIT arena: %s\n", error);
        return EXIT_FAILURE;
    }

    int result = EXIT_FAILURE;
    unsigned char *bytes = NULL;
    size_t size = 0;
    const SnxLinkInput runtime = {snx_rtlib_object, snx_rtlib_object_size, "rtlib"};
    if (snx_code_load(loader, &runtime, 1, NULL, 0, NULL, error, sizeof(error))) {
        fprintf(stderr, "Load embedded JIT runtime: %s\n", error);
        goto done;
    }
    if (emit_update(&bytes, &size, error, sizeof(error))) {
        fprintf(stderr, "Emit JIT object: %s\n", error);
        goto done;
    }
    const SnxLinkInput input = {bytes, size, "synthetic JIT unit"};
    const char *names[] = {"jit_update", "jit_bias", "jit_total"};
    SnxU64 addresses[3] = {0};
    if (snx_code_load(loader, &input, 1, names, 3, addresses, error, sizeof(error))) {
        fprintf(stderr, "Load synthetic ELF: %s\n", error);
        goto done;
    }
    if (!addresses[0] || !addresses[1] || !addresses[2]) {
        fputs("The JIT did not publish the function and data symbols\n", stderr);
        goto done;
    }

    int64_t (*update)(int64_t) = (int64_t (*)(int64_t))(uintptr_t)addresses[0];
    const int64_t *bias = (const int64_t *)(uintptr_t)addresses[1];
    const int64_t *total = (const int64_t *)(uintptr_t)addresses[2];
    if (*bias != 7 || *total != 3 || update(5) != 15 || update(20) != 42 ||
        update(-3) != 45 || *total != 45) {
        fputs("Unexpected result from relocated ELF code or data\n", stderr);
        goto done;
    }

    puts("Darwin x86_64: executed the embedded ScarletNX JIT runtime and relocated ELF code and data");
    result = EXIT_SUCCESS;
done:
    free(bytes);
    snx_code_loader_free(loader);
    return result;
}
