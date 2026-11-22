# bustub-lab（数据库实验 · Project 1）

我们组的 BusTub Project 1 代码仓库。

老师如果打开这个链接，可以直接看：
1. 我们改了哪些文件  
2. 本地测试有没有过（下面有截图）

## 我们实现的三个部分

| 模块 | 对应文件 |
|------|----------|
| 可扩展哈希表 | `src/include/container/hash/extendible_hash_table.h`<br>`src/container/hash/extendible_hash_table.cpp` |
| LRU-K 替换器 | `src/include/buffer/lru_k_replacer.h`<br>`src/buffer/lru_k_replacer.cpp` |
| Buffer Pool Manager | `src/include/buffer/buffer_pool_manager_instance.h`<br>`src/buffer/buffer_pool_manager_instance.cpp` |

更多测试日志和原图在：[`docs/p1_evidence`](docs/p1_evidence/)

## 本地测试截图

### 1）可扩展哈希表：12/12 通过

![hash_test](docs/p1_evidence/hash_test.png)

### 2）LRU-K：4/4 通过

![lruk_test](docs/p1_evidence/lruk_test.png)

### 3）Buffer Pool Manager：13/13 通过

![bpm_test](docs/p1_evidence/bpm_test.png)

## 怎么自己再跑一遍

```bash
cd build
cmake ..
make format
make check-lint
make check-clang-tidy-p1
make extendible_hash_table_test lru_k_replacer_test buffer_pool_manager_instance_test
./test/extendible_hash_table_test
./test/lru_k_replacer_test
./test/buffer_pool_manager_instance_test
```
