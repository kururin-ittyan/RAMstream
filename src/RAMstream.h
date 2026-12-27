// RAMstream.h - Ver.0.1.0 (Stream シリーズ、Phase 1 プロトタイプから taskwith 化)
// 固定長リングバッファをストリーム風 (<< / >>) に扱う C++11 ヘッダオンリー。
// Arduino 非依存。動的確保なし・仮想関数なし・例外なし。
// 6原則: Low RAM / Low CPU / High Speed / High Quality / Low Storage / Very Useful
#ifndef RAMSTREAM_H
#define RAMSTREAM_H

// AVR の avr-gcc には C++ 標準ヘッダ (<cstddef> 等) が無いため
// C ヘッダを使う (Arduino 実コンパイルで確認、Phase 2)
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define RAMSTREAM_VERSION "0.1.0"

namespace ramstream {

// 状態ビット (std::ios の good/fail/eof と同じ語彙に寄せる)
enum StateBits {
    goodbit = 0,
    eofbit  = 1 << 0,  // 空からの読み出し (アンダーフロー)
    failbit = 1 << 1   // 満杯への書き込み / 空からの読み出し (操作失敗)
};

namespace detail {
// 容量に収まる最小のインデックス型を選び、制御用 RAM を削る。
// count は Capacity そのものを保持する必要があるため、
// Capacity <= 255 なら uint8_t、<= 65535 なら uint16_t、それ以外は size_t。
template <size_t Capacity, bool Small, bool Medium>
struct IndexSelect;
template <size_t Capacity>
struct IndexSelect<Capacity, true, true>  { typedef uint8_t  type; };
template <size_t Capacity>
struct IndexSelect<Capacity, false, true> { typedef uint16_t type; };
template <size_t Capacity>
struct IndexSelect<Capacity, false, false>{ typedef size_t type; };
} // namespace detail

// 固定長リングバッファ。
// - Capacity はコンパイル時定数。容量 0 は static_assert で拒否する。
// - 上書きはしない。満杯への push は失敗し failbit が立つ (黙殺しない)。
// - 空からの pop は失敗し eofbit|failbit が立つ。出力引数は変更しない。
// - 状態は sticky: fail/eof が立っている間 << / >> は何もしない。
//   回復は clear() (状態のみリセット) で明示的に行う。
// - スレッド / 割り込み安全性は保証しない (README 参照)。
template <size_t Capacity>
class RingBuffer {
    static_assert(Capacity > 0,
                  "RAMstream: Capacity must be at least 1");

    typedef typename detail::IndexSelect<
        Capacity, (Capacity <= 255), (Capacity <= 65535)>::type Index;

public:
    RingBuffer() : head_(0), tail_(0), count_(0), state_(goodbit) {}

    // ---- 容量・状態の問い合わせ (状態を変更しない) ----
    static size_t capacity() { return Capacity; }
    size_t size() const { return static_cast<size_t>(count_); }
    size_t available() const { return size(); }              // 読めるバイト数
    size_t available_to_write() const { return Capacity - size(); }
    bool empty() const { return count_ == 0; }
    bool full() const { return size() == Capacity; }

    uint8_t state() const { return state_; }
    bool good() const { return state_ == goodbit; }
    bool eof() const { return (state_ & eofbit) != 0; }
    bool fail() const { return (state_ & failbit) != 0; }
    explicit operator bool() const { return good(); }
    bool operator!() const { return !good(); }

    // ---- 状態・内容のリセット ----
    // clear(): 状態ビットだけを good に戻す。溜まっているデータは残る。
    //          (std::ios::clear と同じ意味)
    void clear() { state_ = goodbit; }
    // discard(): データを全て捨て、状態も good に戻す。
    void discard() {
        head_ = 0;
        tail_ = 0;
        count_ = 0;
        state_ = goodbit;
    }

    // ---- 1バイト操作 ----
    // 成功で true。満杯なら何も書かず failbit を立てて false。
    bool push(uint8_t value) {
        if (full()) {
            state_ = static_cast<uint8_t>(state_ | failbit);
            return false;
        }
        buffer_[tail_] = value;
        tail_ = next(tail_);
        ++count_;
        return true;
    }
    // 成功で true。空なら out を変更せず eofbit|failbit を立てて false。
    bool pop(uint8_t &out) {
        if (empty()) {
            state_ = static_cast<uint8_t>(state_ | eofbit | failbit);
            return false;
        }
        out = buffer_[head_];
        head_ = next(head_);
        --count_;
        return true;
    }
    // 先頭を覗く。消費しない。空なら false (状態は変更しない:
    // ポーリング用途で状態を汚さないため)。
    bool peek(uint8_t &out) const {
        if (empty()) return false;
        out = buffer_[head_];
        return true;
    }

    // ---- ストリーム演算子 ----
    // 状態が good でない間は何もしない (sticky)。push/pop と違い
    // 戻り値は自分自身なので、成否は good()/fail()/eof() で確認する。
    RingBuffer &operator<<(uint8_t value) {
        if (good()) push(value);
        return *this;
    }
    RingBuffer &operator>>(uint8_t &out) {
        if (good()) pop(out);
        return *this;
    }

    // ---- バルク転送 ----
    // 書けたバイト数を返す。要求より少なければ failbit が立つ
    // (書けた分はバッファに残る。部分転送を黙殺しない)。
    // src が NULL で n>0 の場合は書かずに failbit。
    size_t write(const uint8_t *src, size_t n) {
        if (n == 0) return 0;
        if (src == NULL) {
            state_ = static_cast<uint8_t>(state_ | failbit);
            return 0;
        }
        size_t room = available_to_write();
        size_t done = (n < room) ? n : room;
        copy_in(src, done);
        if (done < n) state_ = static_cast<uint8_t>(state_ | failbit);
        return done;
    }
    // 読めたバイト数を返す。要求より少なければ eofbit|failbit が立つ
    // (読めた分は dst に入る)。dst が NULL で n>0 の場合は読まずに failbit。
    size_t read(uint8_t *dst, size_t n) {
        if (n == 0) return 0;
        if (dst == NULL) {
            state_ = static_cast<uint8_t>(state_ | failbit);
            return 0;
        }
        size_t have = size();
        size_t done = (n < have) ? n : have;
        copy_out(dst, done);
        if (done < n)
            state_ = static_cast<uint8_t>(state_ | eofbit | failbit);
        return done;
    }

private:
    static Index next(Index i) {
        // Capacity が型の最大値ちょうどでも溢れないよう、比較で回す
        return (static_cast<size_t>(i) + 1 >= Capacity)
                   ? static_cast<Index>(0)
                   : static_cast<Index>(i + 1);
    }
    void copy_in(const uint8_t *src, size_t n) {
        if (n == 0) return;
        size_t first = Capacity - static_cast<size_t>(tail_);
        if (first > n) first = n;
        memcpy(buffer_ + tail_, src, first);
        if (n > first) memcpy(buffer_, src + first, n - first);
        size_t t = static_cast<size_t>(tail_) + n;
        if (t >= Capacity) t -= Capacity;
        tail_ = static_cast<Index>(t);
        count_ = static_cast<Index>(static_cast<size_t>(count_) + n);
    }
    void copy_out(uint8_t *dst, size_t n) {
        if (n == 0) return;
        size_t first = Capacity - static_cast<size_t>(head_);
        if (first > n) first = n;
        memcpy(dst, buffer_ + head_, first);
        if (n > first) memcpy(dst + first, buffer_, n - first);
        size_t h = static_cast<size_t>(head_) + n;
        if (h >= Capacity) h -= Capacity;
        head_ = static_cast<Index>(h);
        count_ = static_cast<Index>(static_cast<size_t>(count_) - n);
    }

    uint8_t buffer_[Capacity];
    Index head_;   // 次に読む位置
    Index tail_;   // 次に書く位置
    Index count_;  // 現在の要素数 (満杯と空を区別するため保持)
    uint8_t state_;
};

} // namespace ramstream

#endif // RAMSTREAM_H
