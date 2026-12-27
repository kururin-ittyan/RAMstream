// RAMstream ホストテスト (Arduino 非依存)
// ビルド: g++ -std=c++11 -Wall -Wextra -Werror -I../src host_test.cpp -o host_test
#include "RAMstream.h"

#include <cstdio>
#include <cstring>

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                     \
    do {                                                                \
        ++checks;                                                       \
        if (!(cond)) {                                                  \
            ++failures;                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

using ramstream::RingBuffer;

static void test_basic_push_pop() {
    RingBuffer<4> rb;
    CHECK(rb.empty());
    CHECK(!rb.full());
    CHECK(rb.size() == 0);
    CHECK(rb.capacity() == 4);
    CHECK(rb.available() == 0);
    CHECK(rb.available_to_write() == 4);
    CHECK(rb.good());
    CHECK(static_cast<bool>(rb));

    CHECK(rb.push(10));
    CHECK(rb.push(20));
    CHECK(rb.size() == 2);
    CHECK(rb.available() == 2);
    CHECK(rb.available_to_write() == 2);

    uint8_t v = 0;
    CHECK(rb.peek(v) && v == 10);
    CHECK(rb.size() == 2);  // peek は消費しない
    CHECK(rb.pop(v) && v == 10);
    CHECK(rb.pop(v) && v == 20);
    CHECK(rb.empty());
    CHECK(rb.good());
}

static void test_stream_operators() {
    RingBuffer<8> rb;
    rb << static_cast<uint8_t>(1) << static_cast<uint8_t>(2)
       << static_cast<uint8_t>(3);
    CHECK(rb.size() == 3);
    uint8_t a = 0, b = 0, c = 0;
    rb >> a >> b >> c;
    CHECK(a == 1 && b == 2 && c == 3);
    CHECK(rb.good());
    CHECK(rb.empty());
}

static void test_full_overflow_not_silent() {
    RingBuffer<3> rb;
    CHECK(rb.push(1));
    CHECK(rb.push(2));
    CHECK(rb.push(3));
    CHECK(rb.full());
    CHECK(rb.available_to_write() == 0);
    // 満杯への push: 上書きせず失敗し、fail が立つ
    CHECK(!rb.push(99));
    CHECK(rb.fail());
    CHECK(!rb.eof());
    CHECK(!rb.good());
    CHECK(!rb);
    CHECK(rb.size() == 3);
    // 中身は壊れていない
    uint8_t v = 0;
    CHECK(rb.pop(v) && v == 1);
    CHECK(rb.pop(v) && v == 2);
    CHECK(rb.pop(v) && v == 3);
    // clear() は状態のみリセット
    rb.clear();
    CHECK(rb.good());
    CHECK(rb.push(7));
}

static void test_empty_underflow_not_silent() {
    RingBuffer<2> rb;
    uint8_t v = 0xAB;
    CHECK(!rb.pop(v));
    CHECK(v == 0xAB);  // 出力引数は変更しない
    CHECK(rb.eof());
    CHECK(rb.fail());
    CHECK(!rb.good());
    // peek は空でも状態を汚さない
    RingBuffer<2> rb2;
    uint8_t w = 0xCD;
    CHECK(!rb2.peek(w));
    CHECK(w == 0xCD);
    CHECK(rb2.good());
}

static void test_sticky_state_and_clear() {
    RingBuffer<2> rb;
    rb << static_cast<uint8_t>(1) << static_cast<uint8_t>(2)
       << static_cast<uint8_t>(3);  // 3つ目で溢れる
    CHECK(rb.fail());
    CHECK(rb.size() == 2);
    // fail 中の << / >> は何もしない (sticky)
    rb << static_cast<uint8_t>(4);
    CHECK(rb.size() == 2);
    uint8_t v = 0xEE;
    rb >> v;
    CHECK(v == 0xEE);
    CHECK(rb.size() == 2);
    // clear() でデータは残ったまま復帰できる
    rb.clear();
    CHECK(rb.good());
    rb >> v;
    CHECK(v == 1);
    rb << static_cast<uint8_t>(9);
    CHECK(rb.size() == 2);
    uint8_t x = 0, y = 0;
    rb >> x >> y;
    CHECK(x == 2 && y == 9);
    // discard(): データも状態も消える
    rb << static_cast<uint8_t>(5);
    rb.discard();
    CHECK(rb.empty());
    CHECK(rb.good());
    CHECK(rb.size() == 0);
}

static void test_wrap_around() {
    RingBuffer<4> rb;
    for (int round = 0; round < 100; ++round) {
        CHECK(rb.push(static_cast<uint8_t>(round)));
        CHECK(rb.push(static_cast<uint8_t>(round + 1)));
        uint8_t a = 0, b = 0;
        CHECK(rb.pop(a) && a == static_cast<uint8_t>(round));
        CHECK(rb.pop(b) && b == static_cast<uint8_t>(round + 1));
    }
    CHECK(rb.empty());
    CHECK(rb.good());
    // 満杯のまま回す
    RingBuffer<4> rb2;
    for (int i = 0; i < 4; ++i) CHECK(rb2.push(static_cast<uint8_t>(i)));
    for (int i = 0; i < 50; ++i) {
        uint8_t v = 0;
        CHECK(rb2.pop(v) && v == static_cast<uint8_t>(i));
        CHECK(rb2.push(static_cast<uint8_t>(i + 4)));
        CHECK(rb2.full());
    }
}

static void test_bulk_partial() {
    RingBuffer<6> rb;
    const uint8_t in1[] = {1, 2, 3, 4};
    CHECK(rb.write(in1, 4) == 4);
    CHECK(rb.good());
    // 残り2しか入らない要求4: 部分転送 + fail
    const uint8_t in2[] = {5, 6, 7, 8};
    CHECK(rb.write(in2, 4) == 2);
    CHECK(rb.fail());
    CHECK(rb.full());
    rb.clear();
    uint8_t out[6] = {0};
    CHECK(rb.read(out, 6) == 6);
    const uint8_t expect[] = {1, 2, 3, 4, 5, 6};
    CHECK(std::memcmp(out, expect, 6) == 0);
    CHECK(rb.good());
    // 空から要求3: 0読めて eof|fail
    uint8_t out2[3] = {9, 9, 9};
    CHECK(rb.read(out2, 3) == 0);
    CHECK(rb.eof() && rb.fail());
    CHECK(out2[0] == 9);
    rb.clear();
    // 部分読み: 2入れて5要求
    const uint8_t in3[] = {42, 43};
    CHECK(rb.write(in3, 2) == 2);
    uint8_t out3[5] = {0};
    CHECK(rb.read(out3, 5) == 2);
    CHECK(out3[0] == 42 && out3[1] == 43);
    CHECK(rb.eof() && rb.fail());
    // n=0 は状態を変えない / NULL は fail
    RingBuffer<4> rb2;
    CHECK(rb2.write(in3, 0) == 0);
    CHECK(rb2.good());
    CHECK(rb2.read(out3, 0) == 0);
    CHECK(rb2.good());
    CHECK(rb2.write(NULL, 1) == 0);
    CHECK(rb2.fail());
    rb2.clear();
    CHECK(rb2.read(NULL, 1) == 0);
    CHECK(rb2.fail());
}

static void test_bulk_wrap() {
    RingBuffer<8> rb;
    const uint8_t a[] = {0, 1, 2, 3, 4, 5};
    CHECK(rb.write(a, 6) == 6);
    uint8_t tmp[4] = {0};
    CHECK(rb.read(tmp, 4) == 4);  // head が進む
    const uint8_t b[] = {6, 7, 8, 9, 10, 11};
    CHECK(rb.write(b, 6) == 6);   // tail が wrap する
    CHECK(rb.full());
    uint8_t out[8] = {0};
    CHECK(rb.read(out, 8) == 8);  // head が wrap する
    const uint8_t expect[] = {4, 5, 6, 7, 8, 9, 10, 11};
    CHECK(std::memcmp(out, expect, 8) == 0);
    CHECK(rb.good());
}

static void test_capacity_boundaries() {
    // 容量1
    RingBuffer<1> one;
    CHECK(one.push(77));
    CHECK(one.full());
    CHECK(!one.push(78));
    uint8_t v = 0;
    CHECK(one.pop(v) && v == 77);
    CHECK(one.empty());
    // 容量255 (uint8_t インデックス上限) と 256 (uint16_t へ切替)
    RingBuffer<255> r255;
    for (int i = 0; i < 255; ++i)
        CHECK(r255.push(static_cast<uint8_t>(i)));
    CHECK(r255.full());
    CHECK(r255.size() == 255);
    for (int i = 0; i < 255; ++i) {
        uint8_t x = 0;
        CHECK(r255.pop(x) && x == static_cast<uint8_t>(i));
    }
    RingBuffer<256> r256;
    for (int i = 0; i < 256; ++i)
        CHECK(r256.push(static_cast<uint8_t>(i)));
    CHECK(r256.full());
    CHECK(r256.size() == 256);
    uint8_t x = 0;
    CHECK(r256.pop(x) && x == 0);
    CHECK(r256.push(0xFF));
    CHECK(r256.full());
    // 容量300 でのバルク wrap
    RingBuffer<300> r300;
    uint8_t buf[300];
    for (int i = 0; i < 300; ++i) buf[i] = static_cast<uint8_t>(i * 7);
    CHECK(r300.write(buf, 300) == 300);
    uint8_t out[300];
    CHECK(r300.read(out, 300) == 300);
    CHECK(std::memcmp(buf, out, 300) == 0);
}

static void test_fifo_order_long_run() {
    RingBuffer<16> rb;
    uint32_t produced = 0, consumed = 0;
    for (int step = 0; step < 100000; ++step) {
        if ((step % 3) != 0) {
            if (rb.push(static_cast<uint8_t>(produced & 0xFF)))
                ++produced;
            else
                rb.clear();
        } else {
            uint8_t v = 0;
            if (rb.pop(v)) {
                CHECK(v == static_cast<uint8_t>(consumed & 0xFF));
                ++consumed;
            } else {
                rb.clear();
            }
        }
    }
    CHECK(produced > consumed);
}

static void test_version() {
    CHECK(std::strcmp(RAMSTREAM_VERSION, "0.1.0") == 0);
}

int main() {
    test_version();
    test_basic_push_pop();
    test_stream_operators();
    test_full_overflow_not_silent();
    test_empty_underflow_not_silent();
    test_sticky_state_and_clear();
    test_wrap_around();
    test_bulk_partial();
    test_bulk_wrap();
    test_capacity_boundaries();
    test_fifo_order_long_run();
    std::printf("%d checks, %d failures\n", checks, failures);
    if (failures == 0) std::printf("ALL PASS\n");
    return failures == 0 ? 0 : 1;
}
