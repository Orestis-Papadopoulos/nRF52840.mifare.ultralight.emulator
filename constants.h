
// avoid macros ('#define') as per the c++ reference
// implement 'constexpr' instead; meaning roughly 'to be evaluated at compile time'

#pragma once

constexpr uint8_t MIFARE_ULTRALIGHT_EV1_128_BYTES_VERSION[8] = { 0x00, 0x04, 0x03, 0x01, 0x01, 0x00, 0x0E, 0x03 };

// command codes
constexpr int GET_VERSION = 0x60;
constexpr int READ = 0x30;
constexpr int FAST_READ = 0x3A;
constexpr int WRITE = 0xA2;
constexpr int READ_CNT = 0x39;
constexpr int INCR_CNT = 0xA5;
constexpr int PWD_AUTH = 0x1B;
constexpr int READ_SIG = 0x3C;

constexpr int TOTAL_PAGES = 41;
constexpr int ACK = 0x0A;
constexpr int ATQA = 0x0044;
constexpr int SAK = 0x00;
