; ModuleID = 'module'
source_filename = "module"
target datalayout = "e-m:w-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-w64-windows-gnu"

@snx_lib_addresses = internal constant [1 x i64] [i64 4096]
@snx_lib_functions = internal constant [1 x ptr] [ptr @F_1000]
@snx_lib_descriptor = internal global [48 x i8] zeroinitializer, align 8

; Function Attrs: nounwind uwtable
declare hidden void @F_1000(ptr noalias, i64) #0

define dllexport ptr @snx_lib_module() {
entry:
  store i32 18, ptr @snx_lib_descriptor, align 4
  store i64 1, ptr getelementptr inbounds (i8, ptr @snx_lib_descriptor, i64 8), align 8
  store ptr @snx_lib_addresses, ptr getelementptr inbounds (i8, ptr @snx_lib_descriptor, i64 16), align 8
  store ptr @snx_lib_functions, ptr getelementptr inbounds (i8, ptr @snx_lib_descriptor, i64 24), align 8
  store ptr null, ptr getelementptr inbounds (i8, ptr @snx_lib_descriptor, i64 32), align 8
  store ptr null, ptr getelementptr inbounds (i8, ptr @snx_lib_descriptor, i64 40), align 8
  ret ptr @snx_lib_descriptor
}

attributes #0 = { nounwind uwtable "probe-stack"="snx_stack_probe" }
