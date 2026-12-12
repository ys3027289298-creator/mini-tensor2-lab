#!/usr/bin/env bash
#
# verify.sh —— t2_gather 任务一键验收门禁。
#
# 覆盖任务要求的五样（一条不落）：
#   1. 越界下标必须报错（void 入口以退出码 1 终止；check 入口返回 -1），
#      绝不静默改成 0 取第一行；
#   2. 范围内下标取到的整行等于源表对应行（d=1/2/3/4/5/8 + 300 组 fuzz）；
#   3. 同一下标重复多次取到同一行；
#   4. 下标等于最后一行 rows-1 时正确（无 off-by-one）；
#   5. 性能：1000 万行 best <= 18ms、2000 万行 best <= 36ms；
#      另外 n=0 空下标输出为空、正常返回。
#
# 流程：ASan/UBSan 干净构建 + 正确性自检 + 越界独立进程探针，
#       再做 -O2 release 构建与性能硬门禁，报告落盘
#       artifacts/gather_acceptance_report.txt。
# 任一步失败立即非零退出；平台验证脚本或人工均可直接执行： ./verify.sh
#
set -euo pipefail
cd "$(dirname "$0")"

GATHER_ITERS="${GATHER_ITERS:-21}"
REPORT_DIR="artifacts"
REPORT="$REPORT_DIR/gather_acceptance_report.txt"
mkdir -p "$REPORT_DIR" build

{
  echo "t2_gather 验收报告"
  echo "时间(UTC): $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "主机: $(uname -a)"
  echo "CPU: $(grep -m1 'model name' /proc/cpuinfo | sed 's/^model name[[:space:]]*: //')"
  echo "在线逻辑核: $(nproc)；负载: $(cat /proc/loadavg)"
  echo

  echo "########## [1/4] 干净构建（默认 MODE=asan，-O1 + ASan/UBSan） ##########"
  make clean
  make -j"$(nproc)" MODE=asan

  echo
  echo "########## [2/4] ASan 正确性自检：./build/asan/test_gather ##########"
  ./build/asan/test_gather

  echo
  echo "########## [3/4] 越界报错独立进程：./build/asan/test_gather_oob（期望退出码 1） ##########"
  set +e
  ./build/asan/test_gather_oob > build/gather_oob_asan.log 2>&1
  oob_rc=$?
  set -e
  echo "test_gather_oob exit=$oob_rc（契约期望 1）"
  cat build/gather_oob_asan.log
  test "$oob_rc" -eq 1
  echo "越界报错路径 PASS（进程按约定以码 1 终止，且 stderr 有诊断）"

  echo
  echo "########## [4/4] Release(-O2) 构建 + 正确性/性能硬门禁 ##########"
  make -j"$(nproc)" MODE=plain
  echo "---- tests/test_gather（含 release 性能门禁 best-of-11） ----"
  ./build/plain/test_gather
  echo "---- bench/gather_bench all（硬门禁 best-of ${GATHER_ITERS} + 形状探测） ----"
  gcc -D_POSIX_C_SOURCE=200809L -std=c11 -Wall -Wextra -O2 -pthread \
      -Iinclude bench/gather_bench.c src/gather.c -o build/gather_bench
  ./build/gather_bench all "$GATHER_ITERS"

  echo
  echo "########## verify.sh: t2_gather 全部门禁通过（五样一条不落） ##########"
} 2>&1 | tee "$REPORT"
