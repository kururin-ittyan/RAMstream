// RAMstream 最小スケッチ (Arduino 実コンパイル確認用)
// ビルド例 (リポジトリルートから):
//   arduino-cli compile --fqbn arduino:avr:nano --library . examples/RamRingBuffer
#include "RAMstream.h"

static ramstream::RingBuffer<64> buffer;

void setup() {
    Serial.begin(115200);
    buffer << static_cast<uint8_t>('H') << static_cast<uint8_t>('i');
    uint8_t value = 0;
    while (buffer.available() > 0) {
        buffer >> value;
        Serial.write(value);
    }
    Serial.println();
    Serial.println(buffer.good() ? "good" : "fail");
}

void loop() {}
