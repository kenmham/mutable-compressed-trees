# Mutable Compressed Trees via Construction Chains

Reference implementation for "Mutable Compressed Tree Representations via Construction Chains" (M'hamdi, 2026).

## Build

```
make
```

Requires a C compiler with C99 support.

## Run

```
./experiments
```

Prints compression ratios (N, D, K) and mutation timing for uniform trees, unique-value trees, self-similar trees, tic-tac-toe game trees, and N-queens search trees.

## Overview

A chain is a flat array of 12-byte entries that represents a tree. Three entry types: node (address + value), reference (address + pointer to another entry), uniform (address + value + depth). Later entries override earlier ones at the same address.

The two-pass builder constructs the DAG in O(N), then identifies similarity improvements in O(D). Mutation is O(1) by append.

## Paper

[arXiv link forthcoming]