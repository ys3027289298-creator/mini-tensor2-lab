# mini-tensor2-lab

张量算子，缺陷表现为数值与形状不对齐。

```
make run
```

## gather（按行索引）验收

`include/gather.h` 中两个入口：

- `void t2_gather(const float *x, const int *idx, float *out, size_t n, size_t d)`
  ：实验室原始签名。行优先表 `x` 每行 `d` 个 float，`idx[i]` 选择第 `i` 个输出行，
  输出 `out[i*d+j] = x[idx[i]*d+j]`；本库约定源表行数与下标批外层维同为 `n`。
  下标越界（`idx[i] < 0` 或 `>= n`）时向 stderr 打印诊断并以退出码 1 报错，
  不会静默改成 0 取第一行；`n == 0` 时输出为空、直接返回。
- `int t2_gather_check(..., size_t rows)`：显式给出源表行数的进程内版本，
  成功返回 0，参数非法或越界返回 -1，且校验先于拷贝、失败不写 `out`。

一键门禁（ASan/UBSan 正确性 + 越界独立进程 + `-O2` 性能硬门禁
1000 万行 ≤ 18 ms、2000 万行 ≤ 36 ms，报告写入
`artifacts/gather_acceptance_report.txt`）：

```
./verify.sh
```

也可单独运行：

```
make MODE=asan && ./build/asan/test_gather
./build/asan/test_gather_oob ; echo $?   # 期望 1（越界必须报错）
make MODE=plain && ./build/plain/test_gather
gcc -O2 -pthread -Iinclude bench/gather_bench.c src/gather.c -o /tmp/gb && /tmp/gb all
```
