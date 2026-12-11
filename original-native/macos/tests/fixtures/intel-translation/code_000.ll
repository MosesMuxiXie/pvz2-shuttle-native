; ModuleID = 'code_000'
source_filename = "code_000"
target datalayout = "e-m:w-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-w64-windows-gnu"

; Function Attrs: nounwind uwtable
define hidden void @F_1000(ptr noalias %0, i64 %1) #0 {
  %3 = load i64, ptr %0, align 8, !alias.scope !0, !noalias !3
  %4 = getelementptr inbounds nuw i8, ptr %0, i64 8
  %5 = load i64, ptr %4, align 8, !alias.scope !0, !noalias !3
  %6 = getelementptr inbounds nuw i8, ptr %0, i64 16
  %7 = load i64, ptr %6, align 8, !alias.scope !0, !noalias !3
  %8 = getelementptr inbounds nuw i8, ptr %0, i64 240
  %9 = load i64, ptr %8, align 8, !alias.scope !0, !noalias !3
  %10 = icmp eq i64 %1, 4096
  br i1 %10, label %13, label %11, !prof !5

11:                                               ; preds = %2
  %12 = call ptr @snx_lookup(ptr nonnull %0, i64 %1)
  musttail call void %12(ptr nonnull %0, i64 %1) #2
  ret void

13:                                               ; preds = %2
  %14 = mul i64 %3, %5
  %15 = add i64 %7, %14
  %16 = getelementptr inbounds nuw i8, ptr %0, i64 256
  store i64 %9, ptr %16, align 8, !alias.scope !0, !noalias !3
  store i64 %15, ptr %0, align 8, !alias.scope !0, !noalias !3
  ret void
}

; Function Attrs: alwaysinline nounwind
define internal ptr @snx_lookup(ptr %0, i64 %1) #1 {
entry:
  %2 = getelementptr inbounds i8, ptr %0, i64 864
  %3 = load i64, ptr %2, align 8, !alias.scope !0, !noalias !3
  %4 = getelementptr inbounds i8, ptr %0, i64 872
  %5 = load i64, ptr %4, align 8, !alias.scope !0, !noalias !3
  %6 = sub i64 %1, %3
  %7 = sub i64 %5, %3
  %8 = icmp ult i64 %6, %7
  %9 = and i64 %1, 3
  %10 = icmp eq i64 %9, 0
  %11 = and i1 %8, %10
  br i1 %11, label %table, label %none, !prof !5

table:                                            ; preds = %entry
  %12 = lshr i64 %6, 2
  %13 = getelementptr inbounds i8, ptr %0, i64 856
  %14 = load ptr, ptr %13, align 8, !alias.scope !0, !noalias !3
  %15 = getelementptr ptr, ptr %14, i64 %12
  %16 = load atomic ptr, ptr %15 monotonic, align 8
  %17 = icmp ne ptr %16, null
  br i1 %17, label %found, label %none, !prof !5

found:                                            ; preds = %table
  ret ptr %16

none:                                             ; preds = %table, %entry
  %18 = getelementptr inbounds i8, ptr %0, i64 880
  %19 = load ptr, ptr %18, align 8, !alias.scope !0, !noalias !3
  %20 = getelementptr inbounds i8, ptr %19, i64 80
  %21 = load ptr, ptr %20, align 8
  ret ptr %21
}

attributes #0 = { nounwind uwtable "probe-stack"="snx_stack_probe" }
attributes #1 = { alwaysinline nounwind }
attributes #2 = { nounwind }

!0 = !{!1}
!1 = !{!"snx.cpu", !2}
!2 = !{!"snx.domain"}
!3 = !{!4}
!4 = !{!"snx.guest", !2}
!5 = !{!"branch_weights", i32 2000, i32 1}
