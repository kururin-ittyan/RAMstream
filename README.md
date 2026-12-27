# RAMstream

> **実機未検証**: Ver.0.1.0 は開発中の版です。ホストテストと Arduino Nano 向け実コンパイルまでは確認済みですが、実機での動作確認は未実施です（下記「検証状況」）。

固定長リングバッファをストリーム風（`<<` / `>>`）に扱う、C++11 ヘッダオンリー・Arduino 非依存のライブラリ。Stream シリーズの一つで、統括リポジトリの Phase 1 最小プロトタイプを個別ライブラリとして切り出したもの。

ハードウェア依存がないため、シリアル・IMU・ログ・WiFi/BLE 等の中継バッファとして使える。6原則（Low RAM / Low CPU / High Speed / High Quality / Low Storage / Very Useful）のもと、ストリーム状態の語彙（good / fail / eof）を小さく実証する台でもある。

- バージョン: **0.1.0**（`RAMSTREAM_VERSION`）
- 英語版: [README.en.md](README.en.md)
- 変更履歴: [CHANGELOG.md](CHANGELOG.md)
- ライセンス: [LICENSE](LICENSE)（Low Copyright Custom License v2.4）

## 設計判断

- **容量はテンプレート引数**（コンパイル時定数）。動的確保・仮想関数・例外なし。容量 0 は `static_assert` でコンパイル時に拒否する。
- **上書きしない。** 満杯への書き込みは失敗して `fail` 状態が立つ。古いデータを黙って捨てるリングバッファにはしない（データ欠落を黙殺しないため）。
- **状態は sticky。** `fail` / `eof` が立っている間 `<<` / `>>` は何もしない。回復は `clear()` の明示呼び出しのみ。失敗に気付かず処理が進むことを防ぐ。
- **`clear()` と `discard()` を区別する。** `clear()` は状態だけをリセットしデータは残す（`std::ios::clear` と同じ意味）。`discard()` はデータも状態も消す。
- **`peek()` は状態を汚さない。** 空でも `false` を返すだけで状態は変えない（ポーリング用途のため）。一方 `pop()` の空読みはアンダーフローとして `eof|fail` を立てる。
- **インデックス型は容量で最小化する。** 容量 255 以下は `uint8_t`、65535 以下は `uint16_t`。制御用 RAM は容量 64 で 4 バイト（バッファ 64 + 制御 4 = `sizeof` 68、ホスト確認済み）。
- **名前空間は `ramstream`、型は `RingBuffer<Capacity>`。** 既存シリーズの名前空間と衝突しない形にした。

## API

```cpp
#include "RAMstream.h"

ramstream::RingBuffer<64> rb;

rb << static_cast<uint8_t>(0x41);   // 書き込み（満杯なら fail）
uint8_t v;
rb >> v;                            // 読み出し（空なら eof|fail、v は不変）
if (!rb) { /* 失敗を検出 */ rb.clear(); }

rb.push(0x42);                      // 成否を bool で返す版
rb.pop(v);
rb.peek(v);                         // 消費せず先頭を見る（状態不変）

uint8_t buf[16];
size_t n = rb.write(buf, 16);  // バルク書き込み。部分転送時は fail
size_t m = rb.read(buf, 16);   // バルク読み出し。不足時は eof|fail

rb.size(); rb.capacity(); rb.available();        // 読めるバイト数
rb.available_to_write(); rb.empty(); rb.full();
rb.good(); rb.fail(); rb.eof(); rb.state();
rb.clear();    // 状態のみリセット
rb.discard();  // データも状態も消去
```

状態の意味:

| 状態 | 立つ条件 | 回復 |
| :--- | :--- | :--- |
| `fail` | 満杯への書き込み、バルク部分転送、NULL ポインタ | `clear()` または `discard()` |
| `eof` | 空からの読み出し（`pop` / `>>` / バルク不足） | 同上 |
| `good` | 上記いずれも立っていない | — |

例: [`examples/RamRingBuffer/`](examples/RamRingBuffer/)

## 未対応（正直に）

- **スレッド / 割り込み安全性は保証しない。** 割り込みハンドラとメインループで同じバッファを共有する場合は、利用者側で排他（割り込み禁止区間等）が必要。単一生産者・単一消費者向けのロックフリー化は将来検討（容量を2の冪に限る等の制約と引き換えになるため、最初から入れていない）。
- `uint8_t` 以外の型の `<<` / `>>`（数値・文字列の整形）は未対応。必要性が実証されてから追加する。
- 上書きモード（古いデータを捨てて最新を保つ）は未対応。ログ用途で必要になったら明示的な別ポリシーとして検討する。
- 実機確認は未実施（下記検証状況）。

## 対応アーキテクチャ

`library.properties` の `architectures=*`。ヘッダは Arduino / ハードウェア非依存（C ヘッダのみ）で、特定アーキテクチャ向けの分岐を持たないため。ただし実コンパイルで確認済みなのは Arduino Nano（AVR）のみで、他アーキテクチャでのコンパイル・実機動作は未確認。

## 検証状況（3層で分けて記録）

| 層 | 内容 | 結果 |
| :--- | :--- | :--- |
| ① ホスト | [`tests/host_test.cpp`](tests/host_test.cpp)（wrap-around、満杯、空、バルク部分転送、状態遷移とリセット、peek、容量境界 1 / 255 / 256 / 300、FIFO 長時間運転、バージョン定数） | **全通過**（34,761 checks、`g++ -std=c++11 -Wall -Wextra -Werror`） |
| ① ホスト | ASan + UBSan 版（`RAMSTREAM_SANITIZE=1 bash tests/run_host_tests.sh`） | **全通過**（34,761 checks） |
| ① ホスト | 容量 0 のコンパイル失敗確認（[`tests/compile_fail/capacity_zero.cpp`](tests/compile_fail/capacity_zero.cpp)） | **確認済み**（`static_assert` で拒否） |
| ② 実コンパイル | Arduino Nano（`arduino:avr:nano`、AVR コア 1.8.8）向け [`examples/RamRingBuffer/`](examples/RamRingBuffer/) | **成功**（Flash 1,722 B / 30,720 B、RAM 266 B / 2,048 B。Serial 出力込みのスケッチ全体） |
| ③ 実機 | — | **未実施** |

## 開発内部資料について

